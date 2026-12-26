// EQ Suite — CLAP plugin
// SPDX-License-Identifier: GPL-3.0-or-later

#include <clap/all.h>
#include <clap/ext/configurable-audio-ports.h>

#ifndef SUITE_MACOS_COCOA
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo-xlib.h>
#endif
#include <dlfcn.h>
#include <sys/time.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "clap/embedded_ui.hpp"
#include "dsp/engine.hpp"
#include "dsp/response.hpp"
#include "insert_peer.hpp"
#include "host_track.hpp"
#include "params.hpp"
#include "value_text.hpp"
#include "version.hpp"
#include "ui/geometry.hpp"
#include "ui/panel.hpp"
#ifndef SUITE_MACOS_COCOA
#include "ui/xdnd.hpp"
#else
#include "ui/cocoa_view.hpp"
#endif

namespace eqs {
namespace {

bool debugOn() {
  static const bool on = std::getenv("EQ_DEBUG") != nullptr;
  return on;
}

void dbg(const char* fmt, ...) {
  if (!debugOn()) return;
  FILE* f = std::fopen("/tmp/eqsuite-ui.log", "a");
  if (!f) return;
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(f, fmt, ap);
  va_end(ap);
  std::fputc('\n', f);
  std::fclose(f);
}

constexpr const char* kPluginId = "com.tylorismusic.eqsuite";
constexpr const char* kPluginName = "EQ Suite";
constexpr const char* kVendor = "tylorismusic";

std::string bundleResourceDir() {
  Dl_info info{};
  if (dladdr(reinterpret_cast<void*>(&bundleResourceDir), &info) &&
      info.dli_fname) {
    std::string path = info.dli_fname;
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos) path = path.substr(0, slash);
#ifdef SUITE_MACOS_COCOA
    return path + "/../Resources/EqSuite.resources";
#else
    return path + "/EqSuite.resources";
#endif
  }
  return "EqSuite.resources";
}

#ifdef SUITE_MACOS_COCOA
class Editor {
public:
  explicit Editor(Shared& shared) : shared_(shared) {}
  std::function<void()> requestFlush;
  double scale() const { return scale_.load(std::memory_order_relaxed); }
  UiSize size() const { return sizeForScale(scale()); }
  bool open(void* parent) {
    if (!cocoa_) {
      panel_.loadFont(bundleResourceDir());
      cocoa_ = std::make_unique<CocoaView>();
      cocoa_->setContent(&panel_, &shared_, &state_);
    }
    if (parent) cocoa_->attach(parent);
    return true;
  }
  void close() { cocoa_.reset(); }
  void resize(double scale) {
    scale_.store(scale, std::memory_order_relaxed);
    if (cocoa_) {
      const UiSize s = size();
      cocoa_->resize(static_cast<int>(s.width), static_cast<int>(s.height));
    }
  }
  ~Editor() { close(); }
private:
  Shared& shared_;
  PanelState state_;
  Panel panel_;
  std::atomic<double> scale_{1.0};
  std::unique_ptr<CocoaView> cocoa_;
};
#else
class Editor {
public:
  explicit Editor(Shared& shared) : shared_(shared) {}
  std::function<void()> requestFlush;
  double scale() const { return scale_.load(std::memory_order_relaxed); }
  UiSize size() const { return sizeForScale(scale()); }
  void resize(double scale) {
    scale_.store(clampScale(scale), std::memory_order_relaxed);
    resizePending_.store(true, std::memory_order_relaxed);
  }
  bool isOpen() const { return windowOpen_.load(std::memory_order_relaxed); }

  bool open(void* parent) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (thread_.joinable()) {
      if (windowOpen_.load(std::memory_order_relaxed)) return true;
      lock.unlock();
      thread_.join();
      lock.lock();
    }
    parentWindow_ =
        parent ? static_cast<Window>(reinterpret_cast<uintptr_t>(parent)) : 0;
    opened_ = false;
    openFailed_ = false;
    quitting_ = false;
    windowOpen_.store(false, std::memory_order_relaxed);
    thread_ = std::thread([this] { run(); });
    cv_.wait_for(lock, std::chrono::seconds(3),
                 [this] { return opened_ || openFailed_; });
    return opened_;
  }

  void close() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      quitting_ = true;
    }
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    opened_ = false;
  }
  ~Editor() { close(); }

private:
  void run() {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
      std::lock_guard<std::mutex> lock(mutex_);
      openFailed_ = true;
      cv_.notify_all();
      return;
    }
    const int screen = DefaultScreen(dpy);
    const Window parent = parentWindow_ ? parentWindow_ : RootWindow(dpy, screen);
    UiSize current = size();
    XSetWindowAttributes attrs{};
    attrs.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                       PointerMotionMask | Button1MotionMask | ButtonMotionMask |
                       KeyPressMask;
    const Window win = XCreateWindow(
        dpy, parent, 0, 0, current.width, current.height, 0, CopyFromParent,
        InputOutput, CopyFromParent, CWEventMask, &attrs);
    xdnd_.init(dpy, win, [this](const std::string& path) {
      panel_.importDroppedFile(shared_, state_, path);
    });
    const UiSize minSize = sizeForScale(kMinUiScale);
    const UiSize maxSize = sizeForScale(kMaxUiScale);
    XSizeHints hints{};
    hints.flags = PAspect | PMinSize | PMaxSize;
    hints.min_aspect.x = hints.max_aspect.x = kPanelWidth;
    hints.min_aspect.y = hints.max_aspect.y = kPanelHeight;
    hints.min_width = static_cast<int>(minSize.width);
    hints.min_height = static_cast<int>(minSize.height);
    hints.max_width = static_cast<int>(maxSize.width);
    hints.max_height = static_cast<int>(maxSize.height);
    XSetWMNormalHints(dpy, win, &hints);
    XStoreName(dpy, win, kPluginName);
    Atom wmDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wmDelete, 1);
    XMapRaised(dpy, win);
    XFlush(dpy);

    panel_.loadFont(bundleResourceDir());
    {
      std::lock_guard<std::mutex> lock(mutex_);
      display_ = dpy;
      window_ = win;
      opened_ = true;
      windowOpen_.store(true, std::memory_order_relaxed);
      cv_.notify_all();
    }
    XWindowAttributes wa{};
    XGetWindowAttributes(dpy, win, &wa);
    cairo_surface_t* windowSurface = cairo_xlib_surface_create(
        dpy, win, wa.visual, current.width, current.height);
    const cairo_format_t imageFormat =
        wa.depth == 32 ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_RGB24;
    cairo_surface_t* backing = nullptr;
    cairo_t* cr = nullptr;
    auto rebuildBacking = [&]() {
      if (cr) {
        cairo_destroy(cr);
        cr = nullptr;
      }
      if (backing) {
        cairo_surface_destroy(backing);
        backing = nullptr;
      }
      backing = cairo_image_surface_create(imageFormat, current.width,
                                           current.height);
      cr = cairo_create(backing);
    };
    rebuildBacking();

    while (true) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (quitting_) break;
      }
      const UiSize want = size();
      if (want.width != current.width || want.height != current.height) {
        current = want;
        XResizeWindow(dpy, win, current.width, current.height);
        cairo_xlib_surface_set_size(windowSurface, current.width, current.height);
        rebuildBacking();
      }
      while (XPending(dpy) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == ClientMessage &&
            static_cast<Atom>(ev.xclient.data.l[0]) == wmDelete) {
          std::lock_guard<std::mutex> lock(mutex_);
          quitting_ = true;
          break;
        }
        handleEvent(ev);
      }
      panel_.tick(shared_, state_);
      cairo_save(cr);
      cairo_scale(cr, scale(), scale());
      panel_.draw(cr, shared_, state_);
      cairo_restore(cr);
      cairo_surface_flush(backing);
      cairo_t* xcr = cairo_create(windowSurface);
      cairo_set_source_surface(xcr, backing, 0, 0);
      cairo_paint(xcr);
      cairo_destroy(xcr);
      cairo_surface_flush(windowSurface);
      XFlush(dpy);
      if (requestFlush && shared_.anyDirty()) requestFlush();
      std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
    if (cr) cairo_destroy(cr);
    if (backing) cairo_surface_destroy(backing);
    if (windowSurface) cairo_surface_destroy(windowSurface);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      display_ = nullptr;
      window_ = 0;
      opened_ = false;
      windowOpen_.store(false, std::memory_order_relaxed);
    }
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
  }

  void handleEvent(const XEvent& ev) {
    if (xdnd_.handle(ev)) return;
    const double s = scale();
    switch (ev.type) {
      case ButtonPress: {
        if (display_ && window_) {
          XSetInputFocus(display_, window_, RevertToParent, CurrentTime);
          XFlush(display_);
        }
        const bool fine = (ev.xbutton.state & ShiftMask) != 0;
        const double x = ev.xbutton.x / s;
        const double y = ev.xbutton.y / s;
        if (ev.xbutton.button == Button4) {
          panel_.wheel(shared_, state_, x, y, 1.0);
        } else if (ev.xbutton.button == Button5) {
          panel_.wheel(shared_, state_, x, y, -1.0);
        } else if (ev.xbutton.button == Button1) {
          panel_.pointerDown(shared_, state_, x, y, fine);
        } else if (ev.xbutton.button == Button3) {
          panel_.beginTextEntry(shared_, state_, x, y);
        }
        break;
      }
      case ButtonRelease:
        panel_.pointerUp();
        break;
      case KeyPress: {
        char buf[8] = {};
        KeySym sym = 0;
        XKeyEvent key = ev.xkey;
        const int n = XLookupString(&key, buf, sizeof(buf), &sym, nullptr);
        if (sym == XK_Return || sym == XK_KP_Enter) {
          panel_.textKey(shared_, state_, Panel::kTextEnter, 0);
        } else if (sym == XK_Escape) {
          panel_.textKey(shared_, state_, Panel::kTextEscape, 0);
        } else if (sym == XK_BackSpace) {
          panel_.textKey(shared_, state_, Panel::kTextBackspace, 0);
        } else if (n > 0) {
          panel_.textKey(shared_, state_, 0, buf[0]);
        }
        break;
      }
      case MotionNotify: {
        const bool fine = (ev.xmotion.state & ShiftMask) != 0;
        panel_.pointerMove(shared_, state_, ev.xmotion.x / s,
                           ev.xmotion.y / s, fine);
        break;
      }
      default:
        break;
    }
  }

  Shared& shared_;
  PanelState state_;
  Panel panel_;
  XdndDropTarget xdnd_;
  std::atomic<double> scale_{1.0};
  std::atomic<bool> resizePending_{false};
  std::mutex mutex_;
  std::condition_variable cv_;
  Display* display_ = nullptr;
  Window window_ = 0;
  Window parentWindow_ = 0;
  std::atomic<bool> windowOpen_{false};
  bool opened_ = false;
  bool openFailed_ = false;
  bool quitting_ = false;
  std::thread thread_;
};
#endif

constexpr uint32_t kMaxPorts = 1;

struct Plugin {
  clap_plugin_t plugin{};
  const clap_host_t* host = nullptr;
  suite::HostTrackIdentity hostTrack;
  Shared shared;
  Engine engine;
  Editor editor{shared};
  double sampleRate = 48000.0;
  Meters meters;
  std::atomic<bool> active{false};
  std::atomic<int> reportedOversample{-1};
  std::atomic<int> reportedLatency{-1};
  std::atomic<bool> rescanQueued{false};
  std::atomic<uint32_t> inChannels[kMaxPorts] = {2};
  std::atomic<uint32_t> outChannels[kMaxPorts] = {2};
  std::vector<float> monoRight;

  suite::peer::Client peer;
  bool peerRegistered = false;
  std::thread peerThread;
  std::atomic<bool> peerRun{false};
  std::atomic<uint32_t> linkBus{0};
  std::atomic<uint32_t> linkChannel{0};
  std::atomic<uint32_t> linkSlot{0};
  EmbeddedPanel embedded;
  std::unique_ptr<Editor> popup;
};

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
                                 CLAP_PLUGIN_FEATURE_EQUALIZER,
                                 CLAP_PLUGIN_FEATURE_STEREO, nullptr};

void writeName(char* dst, size_t size, const char* src) {
  std::strncpy(dst, src, size - 1);
  dst[size - 1] = '\0';
}

Plugin* self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

int currentModel(const Plugin* s) {
  return std::clamp(static_cast<int>(s->shared.get(P_MODEL) + 0.5), 0, 7);
}

uint32_t paramsCount(const clap_plugin_t*) { return P_COUNT; }

bool paramsInfo(const clap_plugin_t*, uint32_t index, clap_param_info_t* info) {
  if (index >= P_COUNT) return false;
  const ParamSpec& s = kParamSpecs[index];
  std::memset(info, 0, sizeof(*info));
  info->id = index;
  info->flags = CLAP_PARAM_IS_AUTOMATABLE;
  if (s.stepped) info->flags |= CLAP_PARAM_IS_STEPPED;
  writeName(info->name, sizeof(info->name), s.name);
  writeName(info->module, sizeof(info->module), s.module);
  info->min_value = s.min;
  info->max_value = s.max;
  info->default_value = s.def;
  return true;
}

bool paramsValue(const clap_plugin_t* p, clap_id id, double* value) {
  if (id >= P_COUNT) return false;
  *value = self(p)->shared.get(id);
  return true;
}

bool paramsValueToText(const clap_plugin_t* p, clap_id id, double value,
                       char* out, uint32_t size) {
  if (id >= P_COUNT) return false;
  const std::string text = formatParamValue(self(p)->shared, id, value);
  std::snprintf(out, size, "%s", text.c_str());
  return true;
}

bool paramsTextToValue(const clap_plugin_t* p, clap_id id, const char* text,
                       double* value) {
  if (!text || id >= P_COUNT) return false;
  return parseParamValue(self(p)->shared, id, text, value);
}

void applyEvents(Plugin* s, const clap_input_events_t* in) {
  const uint32_t count = in->size(in);
  for (uint32_t i = 0; i < count; ++i) {
    const clap_event_header_t* hdr = in->get(in, i);
    if (hdr->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
    if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
      const auto* pv = reinterpret_cast<const clap_event_param_value_t*>(hdr);
      if (pv->param_id < P_COUNT && !s->shared.isDirty(pv->param_id)) {
        s->shared.setFromHost(pv->param_id, pv->value);
      }
    }
  }
}

void emitDirty(Plugin* s, const clap_output_events_t* out) {
  if (!out) return;
  for (uint32_t p = 0; p < P_COUNT; ++p) {
    if (!s->shared.takeDirty(p)) continue;
    clap_event_param_value_t ev{};
    ev.header.size = sizeof(ev);
    ev.header.time = 0;
    ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    ev.header.type = CLAP_EVENT_PARAM_VALUE;
    ev.header.flags = 0;
    ev.param_id = p;
    ev.note_id = -1;
    ev.port_index = -1;
    ev.channel = -1;
    ev.key = -1;
    ev.value = s->shared.get(p);
    out->try_push(out, &ev.header);
  }
}

void noteHostChanges(Plugin* s) {
  const int os = static_cast<int>(std::lround(s->shared.get(P_OVERSAMPLE)));
  if (os != s->reportedOversample.load(std::memory_order_relaxed)) {
    if (!s->rescanQueued.exchange(true, std::memory_order_relaxed)) {
      if (s->host && s->host->request_callback) {
        s->host->request_callback(s->host);
      }
    }
  }
}

void paramsFlush(const clap_plugin_t* p, const clap_input_events_t* in,
                 const clap_output_events_t* out) {
  Plugin* s = self(p);
  if (in) applyEvents(s, in);
  emitDirty(s, out);
  noteHostChanges(s);
}

const clap_plugin_params_t kParamsExt = {
    paramsCount, paramsInfo, paramsValue, paramsValueToText, paramsTextToValue,
    paramsFlush};

const clap_plugin_descriptor_t kDescriptor = {
    CLAP_VERSION,
    kPluginId,
    kPluginName,
    kVendor,
    "https://github.com/tylorismusic-commits/eq-suite",
    "",
    "",
    kVersion,
    "Eight classic equaliser models in one plugin: 10-band graphic, passive "
    "program, console G, 3-band classic, AIR band, 4-band console, stepped "
    "3-band and parallel passive.",
    kFeatures,
};

bool stateSave(const clap_plugin_t* p, const clap_ostream_t* stream) {
  Plugin* s = self(p);
  double values[P_COUNT];
  for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = s->shared.get(i);
  const double scale = s->editor.scale();
  const int64_t written = stream->write(stream, values, sizeof(values));
  const int64_t writtenScale = stream->write(stream, &scale, sizeof(scale));
  constexpr uint32_t kLinkMagic = 0x4b504c43; // CPLK
  constexpr uint32_t kLinkVersion = 1;
  const uint32_t link[5] = {kLinkMagic, kLinkVersion,
                            s->linkBus.load(std::memory_order_relaxed),
                            s->linkChannel.load(std::memory_order_relaxed),
                            s->linkSlot.load(std::memory_order_relaxed)};
  const int64_t writtenLink = stream->write(stream, link, sizeof(link));
  return written == static_cast<int64_t>(sizeof(values)) &&
         writtenScale == static_cast<int64_t>(sizeof(scale)) &&
         writtenLink == static_cast<int64_t>(sizeof(link));
}

bool stateLoad(const clap_plugin_t* p, const clap_istream_t* stream) {
  Plugin* s = self(p);
  double values[P_COUNT];
  const int64_t got = stream->read(stream, values, sizeof(values));
  if (got != static_cast<int64_t>(sizeof(values))) return false;
  for (uint32_t i = 0; i < P_COUNT; ++i) {
    s->shared.setFromHost(i, values[i]);
  }
  double scale = 0.0;
  if (stream->read(stream, &scale, sizeof(scale)) ==
          static_cast<int64_t>(sizeof(scale)) &&
      scale > 0.0) {
    s->editor.resize(scale);
  }
  uint32_t link[5] = {};
  if (stream->read(stream, link, sizeof(link)) ==
          static_cast<int64_t>(sizeof(link)) &&
      link[0] == 0x4b504c43 && link[1] == 1) {
    s->linkBus.store(link[2], std::memory_order_relaxed);
    s->linkChannel.store(link[3], std::memory_order_relaxed);
    s->linkSlot.store(link[4], std::memory_order_relaxed);
  }
  return true;
}

const clap_plugin_state_t kStateExt = {stateSave, stateLoad};

uint32_t audioPortsCount(const clap_plugin_t*, bool) { return 1; }

bool audioPortsInfo(const clap_plugin_t* p, uint32_t index, bool isInput,
                    clap_audio_port_info_t* info) {
  if (index != 0) return false;
  const Plugin* s = self(p);
  const uint32_t channels =
      s ? (isInput ? s->inChannels[0] : s->outChannels[0])
              .load(std::memory_order_relaxed)
        : 2u;
  std::memset(info, 0, sizeof(*info));
  info->id = isInput ? 0 : 1;
  info->channel_count = channels;
  info->port_type = channels == 1 ? CLAP_PORT_MONO : CLAP_PORT_STEREO;
  info->in_place_pair = CLAP_INVALID_ID;
  writeName(info->name, sizeof(info->name), isInput ? "Input" : "Output");
  info->flags = CLAP_AUDIO_PORT_IS_MAIN;
  return true;
}

const clap_plugin_audio_ports_t kAudioPortsExt = {audioPortsCount,
                                                  audioPortsInfo};

bool configurableCanApply(const clap_plugin_t*,
                          const clap_audio_port_configuration_request_t* requests,
                          uint32_t count) {
  if (!requests || count == 0) return false;
  bool sawIn = false, sawOut = false;
  uint32_t mainIn = 0, mainOut = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const auto& r = requests[i];
    if (r.port_index >= kMaxPorts || r.channel_count == 0 ||
        r.channel_count > 8) {
      return false;
    }
    if (r.port_index != 0) continue;
    (r.is_input ? mainIn : mainOut) = r.channel_count;
    (r.is_input ? sawIn : sawOut) = true;
  }
  return !(sawIn && sawOut) || mainIn == mainOut;
}

bool configurableApply(const clap_plugin_t* p,
                       const clap_audio_port_configuration_request_t* requests,
                       uint32_t count) {
  if (!configurableCanApply(p, requests, count)) return false;
  Plugin* s = self(p);
  for (uint32_t i = 0; i < count; ++i) {
    const auto& r = requests[i];
    if (r.port_index == 0) {
      (r.is_input ? s->inChannels[0] : s->outChannels[0])
          .store(r.channel_count, std::memory_order_relaxed);
    }
  }
  return true;
}

const clap_plugin_configurable_audio_ports_t kConfigurablePortsExt = {
    configurableCanApply, configurableApply};

bool guiIsApiSupported(const clap_plugin_t*, const char* api, bool isFloating) {
#ifdef SUITE_MACOS_COCOA
  (void)isFloating;
  return api && std::strcmp(api, CLAP_WINDOW_API_COCOA) == 0;
#else
  return !isFloating && api && std::strcmp(api, CLAP_WINDOW_API_X11) == 0;
#endif
}

bool guiGetPreferredApi(const clap_plugin_t*, const char** api, bool* isFloating) {
#ifdef SUITE_MACOS_COCOA
  *api = CLAP_WINDOW_API_COCOA;
#else
  *api = CLAP_WINDOW_API_X11;
#endif
  *isFloating = false;
  return true;
}

bool guiCreate(const clap_plugin_t*, const char*, bool) { return true; }
void guiDestroy(const clap_plugin_t* p) { self(p)->editor.close(); }
bool guiSetScale(const clap_plugin_t*, double) { return false; }

bool guiGetSize(const clap_plugin_t* p, uint32_t* width, uint32_t* height) {
  const UiSize s = self(p)->editor.size();
  *width = s.width;
  *height = s.height;
  return true;
}

bool guiCanResize(const clap_plugin_t*) { return true; }

bool guiGetResizeHints(const clap_plugin_t*, clap_gui_resize_hints_t* hints) {
  hints->can_resize_horizontally = true;
  hints->can_resize_vertically = true;
  hints->preserve_aspect_ratio = true;
  hints->aspect_ratio_width = kPanelWidth;
  hints->aspect_ratio_height = kPanelHeight;
  return true;
}

bool guiAdjustSize(const clap_plugin_t*, uint32_t* width, uint32_t* height) {
  const UiSize s = snapSize(*width, *height);
  *width = s.width;
  *height = s.height;
  return true;
}

bool guiSetSize(const clap_plugin_t* p, uint32_t width, uint32_t height) {
  self(p)->editor.resize(scaleForRequest(width, height));
  return true;
}

bool guiSetParent(const clap_plugin_t* p, const clap_window_t* window) {
#ifdef SUITE_MACOS_COCOA
  return self(p)->editor.open(window->cocoa);
#else
  return self(p)->editor.open(
      window->x11 ? reinterpret_cast<void*>(static_cast<uintptr_t>(window->x11))
                  : nullptr);
#endif
}

bool guiSetTransient(const clap_plugin_t*, const clap_window_t*) { return false; }
void guiSuggestTitle(const clap_plugin_t*, const char*) {}
bool guiShow(const clap_plugin_t*) { return true; }
bool guiHide(const clap_plugin_t*) { return true; }

const clap_plugin_gui_t kGuiExt = {
    guiIsApiSupported, guiGetPreferredApi, guiCreate, guiDestroy, guiSetScale,
    guiGetSize, guiCanResize, guiGetResizeHints, guiAdjustSize, guiSetSize,
    guiSetParent, guiSetTransient, guiSuggestTitle, guiShow, guiHide};

uint32_t latencyGet(const clap_plugin_t* p) {
  return static_cast<uint32_t>(self(p)->engine.latencySamples());
}

const clap_plugin_latency_t kLatencyExt = {latencyGet};

void requestHostOpenUi(Plugin* s) {
  if (!s || !s->host || !s->host->get_extension) return;
  const auto* gui = static_cast<const clap_host_gui_t*>(
      s->host->get_extension(s->host, CLAP_EXT_GUI));
  if (gui && gui->request_show) gui->request_show(s->host);
}

void openFloatingEditor(Plugin* s) {
#ifdef SUITE_MACOS_COCOA
  requestHostOpenUi(s);
#else
  if (!s->popup || !s->popup->isOpen()) {
    s->popup = std::make_unique<Editor>(s->shared);
    s->popup->requestFlush = [s] {
      if (s->host && s->host->request_process) s->host->request_process(s->host);
    };
    s->popup->open(nullptr);
  }
#endif
}

reaper::INT_PTR CLAP_ABI inlineEditor(const clap_plugin_t* p, int msg,
                                      void* p1, void* p2) {
  Plugin* s = self(p);
  if (!s) return 0;
  const reaper::INT_PTR result = s->embedded.handle(s->shared, msg, p1, p2);
  if (s->embedded.consumeOpenUi()) openFloatingEditor(s);
  if (msg >= reaper::WM_MOUSEMOVE && msg <= reaper::WM_MOUSEWHEEL &&
      s->shared.anyDirty()) {
    if (s->host && s->host->request_process) s->host->request_process(s->host);
  }
  return result;
}

const reaper::EmbedUI kEmbedExt = {&inlineEditor};

bool pluginInit(const clap_plugin_t* p) {
  Plugin* s = self(p);
  if (s) s->hostTrack = suite::queryHostTrack(s->host);
  return true;
}

void stopPeer(Plugin* s) {
  if (s->peerRun.exchange(false) && s->peerThread.joinable()) {
    s->peerThread.join();
  }
  if (s->peerRegistered) {
    s->peer.unregisterSlot();
    s->peerRegistered = false;
  }
}

void pluginDestroy(const clap_plugin_t* p) {
  Plugin* s = self(p);
  stopPeer(s);
  delete s;
}

void startPeer(Plugin* s) {
  if (s->peerRegistered) return;
  s->hostTrack = suite::queryHostTrack(s->host);
  if (s->peer.registerSlot(0, "EQ Suite", P_COUNT, suite::peer::kKindInsert,
                           P_ENABLED) < 0) {
    return;
  }
  s->peerRegistered = true;
  s->peer.setTrackIdentity(s->hostTrack.name, s->hostTrack.key);
  suite::peer::ParamMeta meta[P_COUNT];
  eqs::fillParamMeta(meta, P_COUNT, currentModel(s));
  s->peer.publishMeta(meta, P_COUNT);
  s->peer.setShortName("EQ");
  s->peer.setHasGr(false);
  s->peer.publishLink(s->linkBus.load(std::memory_order_relaxed),
                      s->linkChannel.load(std::memory_order_relaxed),
                      s->linkSlot.load(std::memory_order_relaxed));
  s->peerRun.store(true, std::memory_order_relaxed);
  s->peerThread = std::thread([s] {
    float curve[suite::peer::kMaxCurve] = {};
    int metaModel = currentModel(s);
    suite::peer::ParamMeta meta[P_COUNT];
    int trackTicks = 0;
    while (s->peerRun.load(std::memory_order_relaxed)) {
      if (s->peerRegistered) {
        if (++trackTicks >= 25) {
          trackTicks = 0;
          if (s->host && s->host->request_callback) {
            s->host->request_callback(s->host);
          }
        }
        const int nowModel = currentModel(s);
        if (nowModel != metaModel) {
          metaModel = nowModel;
          eqs::fillParamMeta(meta, P_COUNT, nowModel);
          s->peer.publishMeta(meta, P_COUNT);
        }
        for (uint32_t i = 0; i < P_COUNT; ++i) {
          double v = 0.0;
          if (s->peer.takeRemote(static_cast<int>(i), &v) &&
              std::fabs(v - s->shared.get(i)) > 1e-12) {
            s->shared.set(i, v);
          }
        }
        suite::peer::LinkInfo link;
        if (s->peer.takeRemoteLink(&link)) {
          s->linkBus.store(link.bus, std::memory_order_relaxed);
          s->linkChannel.store(link.channel, std::memory_order_relaxed);
          s->linkSlot.store(link.slot, std::memory_order_relaxed);
        }
        for (uint32_t i = 0; i < P_COUNT; ++i) {
          s->peer.publish(static_cast<int>(i), s->shared.get(i));
          const std::string text =
              formatParamValue(s->shared, i, s->shared.get(i));
          s->peer.publishText(static_cast<int>(i), text.c_str());
        }
        const Controls c = controlsFrom(s->shared);
        fillPeerCurve(c, curve, suite::peer::kMaxCurve);
        s->peer.publishCurve(curve, suite::peer::kMaxCurve);
        s->peer.publishMeters(s->meters.inPeakLDb, s->meters.inPeakRDb,
                              s->meters.outPeakLDb, s->meters.outPeakRDb, 0.0f);
        s->peer.beat();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
  });
}

bool pluginActivate(const clap_plugin_t* p, double sampleRate, uint32_t,
                    uint32_t) {
  Plugin* s = self(p);
  s->sampleRate = sampleRate;
  s->engine.prepare(static_cast<float>(sampleRate),
                    static_cast<float>(s->shared.get(P_OVERSAMPLE)));
  s->active.store(true, std::memory_order_relaxed);
  startPeer(s);
  const int os = static_cast<int>(std::lround(s->shared.get(P_OVERSAMPLE)));
  s->reportedOversample.store(os, std::memory_order_relaxed);
  s->reportedLatency.store(s->engine.latencySamples(), std::memory_order_relaxed);
  if (s->host && s->host->get_extension) {
    const auto* latency = static_cast<const clap_host_latency_t*>(
        s->host->get_extension(s->host, CLAP_EXT_LATENCY));
    if (latency && latency->changed) latency->changed(s->host);
  }
  return true;
}

void pluginDeactivate(const clap_plugin_t* p) {
  Plugin* s = self(p);
  s->active.store(false, std::memory_order_relaxed);
  stopPeer(s);
}

bool pluginStartProcessing(const clap_plugin_t*) { return true; }
void pluginStopProcessing(const clap_plugin_t*) {}
void pluginReset(const clap_plugin_t* p) { self(p)->engine.reset(); }

clap_process_status pluginProcess(const clap_plugin_t* p,
                                  const clap_process_t* proc) {
  Plugin* s = self(p);
  const uint32_t frames = proc->frames_count;
  if (proc->in_events) applyEvents(s, proc->in_events);
  emitDirty(s, proc->out_events);
  if (proc->audio_inputs_count == 0 || proc->audio_outputs_count == 0) {
    return CLAP_PROCESS_CONTINUE;
  }
  const clap_audio_buffer_t& inBuf = proc->audio_inputs[0];
  const clap_audio_buffer_t& outBuf = proc->audio_outputs[0];
  if (!outBuf.data32 || !inBuf.data32 || !outBuf.data32[0] ||
      !inBuf.data32[0]) {
    return CLAP_PROCESS_CONTINUE;
  }
  float* left = outBuf.data32[0];
  float* right = nullptr;
  const bool stereoOut = outBuf.channel_count > 1 && outBuf.data32[1] != nullptr;
  if (stereoOut) {
    right = outBuf.data32[1];
  } else {
    if (s->monoRight.size() < frames) s->monoRight.resize(frames);
    right = s->monoRight.data();
  }
  const float* inL = inBuf.data32[0];
  const float* inR =
      inBuf.channel_count > 1 && inBuf.data32[1] ? inBuf.data32[1] : inL;
  if (left != inL) std::memcpy(left, inL, frames * sizeof(float));
  if (stereoOut) {
    if (right != inR) std::memcpy(right, inR, frames * sizeof(float));
  } else {
    std::memcpy(right, inR, frames * sizeof(float));
  }
  s->engine.setControls(controlsFrom(s->shared));
  s->engine.process(left, right, static_cast<int>(frames), s->meters);
  s->shared.inPeakLDb.store(s->meters.inPeakLDb, std::memory_order_relaxed);
  s->shared.inPeakRDb.store(s->meters.inPeakRDb, std::memory_order_relaxed);
  s->shared.outPeakLDb.store(s->meters.outPeakLDb, std::memory_order_relaxed);
  s->shared.outPeakRDb.store(s->meters.outPeakRDb, std::memory_order_relaxed);
  s->shared.outPeakDb.store(s->meters.outPeakDb, std::memory_order_relaxed);
  noteHostChanges(s);
  return CLAP_PROCESS_CONTINUE;
}

const void* pluginGetExtension(const clap_plugin_t*, const char* id) {
  if (std::strcmp(id, CLAP_EXT_PARAMS) == 0) return &kParamsExt;
  if (std::strcmp(id, CLAP_EXT_STATE) == 0) return &kStateExt;
  if (std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &kAudioPortsExt;
  if (std::strcmp(id, CLAP_EXT_CONFIGURABLE_AUDIO_PORTS) == 0)
    return &kConfigurablePortsExt;
  if (std::strcmp(id, CLAP_EXT_GUI) == 0) return &kGuiExt;
  if (std::strcmp(id, CLAP_EXT_LATENCY) == 0) return &kLatencyExt;
  if (std::strcmp(id, reaper::kExtensionId) == 0) return &kEmbedExt;
  return nullptr;
}

void pluginOnMainThread(const clap_plugin_t* p) {
  Plugin* s = self(p);
  s->hostTrack = suite::queryHostTrack(s->host);
  if (s->peerRegistered) {
    s->peer.setTrackIdentity(s->hostTrack.name, s->hostTrack.key);
  }
  if (!s->rescanQueued.exchange(false, std::memory_order_relaxed)) return;
  const int os = static_cast<int>(std::lround(s->shared.get(P_OVERSAMPLE)));
  const bool latencyChanged =
      s->reportedOversample.load(std::memory_order_relaxed) != os;
  if (latencyChanged && s->active.load(std::memory_order_relaxed)) {
    if (s->host && s->host->request_restart) s->host->request_restart(s->host);
  }
}

Plugin* createPlugin(const clap_host_t* host) {
  Plugin* s = new Plugin();
  s->host = host;
  s->plugin.desc = &kDescriptor;
  s->plugin.plugin_data = s;
  s->plugin.init = pluginInit;
  s->plugin.destroy = pluginDestroy;
  s->plugin.activate = pluginActivate;
  s->plugin.deactivate = pluginDeactivate;
  s->plugin.start_processing = pluginStartProcessing;
  s->plugin.stop_processing = pluginStopProcessing;
  s->plugin.reset = pluginReset;
  s->plugin.process = pluginProcess;
  s->plugin.get_extension = pluginGetExtension;
  s->plugin.on_main_thread = pluginOnMainThread;
  s->embedded.setResourceDir(bundleResourceDir());
  s->engine.prepare(48000.0f, static_cast<float>(s->shared.get(P_OVERSAMPLE)));
  s->engine.setDeferOversample(true);
  s->editor.requestFlush = [s] {
    if (s->host && s->host->request_process) s->host->request_process(s->host);
  };
  return s;
}

uint32_t factoryCount(const clap_plugin_factory_t*) { return 1; }

const clap_plugin_descriptor_t* factoryDescriptor(const clap_plugin_factory_t*,
                                                   uint32_t index) {
  return index == 0 ? &kDescriptor : nullptr;
}

const clap_plugin_t* factoryCreate(const clap_plugin_factory_t*,
                                   const clap_host_t* host, const char* id) {
  if (std::strcmp(id, kPluginId) != 0) return nullptr;
  return &createPlugin(host)->plugin;
}

const clap_plugin_factory_t kFactory = {factoryCount, factoryDescriptor,
                                        factoryCreate};

bool entryInit(const char*) { return true; }
void entryDeinit() {}
const void* entryGetFactory(const char* factoryId) {
  return std::strcmp(factoryId, CLAP_PLUGIN_FACTORY_ID) == 0 ? &kFactory
                                                               : nullptr;
}

} // namespace
} // namespace eqs

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION, eqs::entryInit, eqs::entryDeinit, eqs::entryGetFactory};
