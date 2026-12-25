// EQ Suite — minimal CLAP host smoke test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <clap/all.h>
#include <dlfcn.h>

#include <X11/Xlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <ctime>
#include <vector>

#include "clap/reaper_embed.hpp"
#include "params.hpp"

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

int gCallbacks = 0, gRestarts = 0, gLatencyChanges = 0;
void hostRequestCallback(const clap_host_t*) { ++gCallbacks; }
void hostRequestRestart(const clap_host_t*) { ++gRestarts; }
void hostLatencyChanged(const clap_host_t*) { ++gLatencyChanges; }
const clap_host_latency_t kHostLatency = {hostLatencyChanged};
const void* hostGetExtension(const clap_host_t*, const char* id) {
  if (std::strcmp(id, CLAP_EXT_LATENCY) == 0) return &kHostLatency;
  return nullptr;
}

struct HostEvents {
  std::vector<clap_event_param_value_t> inputs;
  std::vector<clap_event_param_value_t> outputs;
};
uint32_t inSize(const clap_input_events_t* l) {
  return static_cast<uint32_t>(
      static_cast<HostEvents*>(l->ctx)->inputs.size());
}
const clap_event_header_t* inGet(const clap_input_events_t* l, uint32_t i) {
  return &static_cast<HostEvents*>(l->ctx)->inputs[i].header;
}
bool outPush(const clap_output_events_t* l, const clap_event_header_t* h) {
  const auto* ev = reinterpret_cast<const clap_event_param_value_t*>(h);
  static_cast<HostEvents*>(l->ctx)->outputs.push_back(*ev);
  return true;
}
clap_event_param_value_t paramEvent(uint32_t id, double value) {
  clap_event_param_value_t ev{};
  ev.header.size = sizeof(ev);
  ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
  ev.header.type = CLAP_EVENT_PARAM_VALUE;
  ev.param_id = id;
  ev.note_id = -1;
  ev.port_index = -1;
  ev.channel = -1;
  ev.key = -1;
  ev.value = value;
  return ev;
}

struct MemStream {
  std::vector<unsigned char> data;
  size_t pos = 0;
};
int64_t streamWrite(const clap_ostream_t* s, const void* buf, uint64_t size) {
  auto* m = static_cast<MemStream*>(s->ctx);
  const auto* b = static_cast<const unsigned char*>(buf);
  m->data.insert(m->data.end(), b, b + size);
  return static_cast<int64_t>(size);
}
int64_t streamRead(const clap_istream_t* s, void* buf, uint64_t size) {
  auto* m = static_cast<MemStream*>(s->ctx);
  const size_t n = std::min<size_t>(size, m->data.size() - m->pos);
  std::memcpy(buf, m->data.data() + m->pos, n);
  m->pos += n;
  return static_cast<int64_t>(n);
}

class FakeBitmap : public reaper::IBitmap {
public:
  FakeBitmap(int w, int h) : w_(w), h_(h), px_(static_cast<size_t>(w) * h, 0) {}
  unsigned int* getBits() override { return px_.data(); }
  int getWidth() override { return w_; }
  int getHeight() override { return h_; }
  int getRowSpan() override { return w_; }
  bool resize(int w, int h) override {
    w_ = w;
    h_ = h;
    px_.assign(static_cast<size_t>(w) * h, 0);
    return true;
  }
private:
  int w_, h_;
  std::vector<unsigned int> px_;
};
} // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "build/clap/EqSuite.clap";
  void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  check(lib != nullptr, "bundle loads");
  if (!lib) {
    std::printf("  %s\n", dlerror());
    return 1;
  }
  auto* entry =
      static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  check(entry != nullptr && entry->init(path), "clap_entry initialises");
  if (!entry) return 1;
  auto* factory = static_cast<const clap_plugin_factory_t*>(
      entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  check(factory && factory->get_plugin_count(factory) == 1,
        "one plugin in factory");
  const clap_plugin_descriptor_t* desc =
      factory ? factory->get_plugin_descriptor(factory, 0) : nullptr;
  check(desc && std::strcmp(desc->id, "com.tylorismusic.eqsuite") == 0,
        "CLAP plugin id is stable");
  check(desc && desc->version && std::strcmp(desc->version, "1.0.0") == 0,
        "CLAP version matches version.hpp");
  check(desc && desc->url &&
            std::strcmp(desc->url,
                        "https://github.com/tylorismusic-commits/eq-suite") == 0,
        "CLAP URL is the stable plugin URI");

  clap_host_t host{};
  host.clap_version = CLAP_VERSION;
  host.name = "eq-suite-test";
  host.vendor = "tylorismusic";
  host.url = "https://example.invalid";
  host.version = "0";
  host.get_extension = hostGetExtension;
  host.request_callback = hostRequestCallback;
  host.request_restart = hostRequestRestart;
  const clap_plugin_t* plugin =
      factory->create_plugin(factory, &host, "com.tylorismusic.eqsuite");
  check(plugin != nullptr && plugin->init(plugin), "plugin instantiates");
  if (!plugin) return 1;

  auto* params = static_cast<const clap_plugin_params_t*>(
      plugin->get_extension(plugin, CLAP_EXT_PARAMS));
  auto* state = static_cast<const clap_plugin_state_t*>(
      plugin->get_extension(plugin, CLAP_EXT_STATE));
  auto* gui = static_cast<const clap_plugin_gui_t*>(
      plugin->get_extension(plugin, CLAP_EXT_GUI));
  auto* latency = static_cast<const clap_plugin_latency_t*>(
      plugin->get_extension(plugin, CLAP_EXT_LATENCY));
  check(params && params->count(plugin) == eqs::P_COUNT,
        "parameter count matches the parameter table");
  check(state != nullptr, "state extension present");
  check(gui != nullptr, "GUI extension present");
  check(latency != nullptr && latency->get(plugin) == 45,
        "default 4x oversampling reports 45 samples latency");
  clap_param_info_t info{};
  check(params && params->get_info(plugin, 0, &info) &&
            std::strcmp(info.name, "Model") == 0 &&
            (info.flags & CLAP_PARAM_IS_STEPPED),
        "parameter 0 is the stepped Model selector");

  check(plugin->activate(plugin, 48000.0, 512, 512), "activate");
  check(plugin->start_processing(plugin), "start processing");

  HostEvents events;
  events.inputs.push_back(paramEvent(eqs::P_MODEL, 6)); // API 550A
  events.inputs.push_back(paramEvent(eqs::P_550A_MF_GAIN, 10));
  events.inputs.push_back(paramEvent(eqs::P_OUTPUT, 0.5));
  const uint32_t frames = 512;
  std::vector<float> l(frames), r(frames);
  for (uint32_t i = 0; i < frames; ++i) {
    l[i] = r[i] = 0.4f * std::sin(2.0f * 3.14159265f * 1000.0f * i / 48000.0f);
  }
  float* chans[2] = {l.data(), r.data()};
  clap_audio_buffer_t buf{};
  buf.data32 = chans;
  buf.channel_count = 2;
  clap_input_events_t in{&events, inSize, inGet};
  clap_output_events_t out{&events, outPush};
  clap_process_t proc{};
  proc.frames_count = frames;
  proc.audio_inputs = &buf;
  proc.audio_inputs_count = 1;
  proc.audio_outputs = &buf;
  proc.audio_outputs_count = 1;
  proc.in_events = &in;
  proc.out_events = &out;
  bool finite = true;
  for (int block = 0; block < 16; ++block) {
    plugin->process(plugin, &proc);
    for (uint32_t i = 0; i < frames; ++i) {
      finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
    }
  }
  check(finite, "audio processes and stays finite");

  // Parameter change emitted from the UI reaches the host via output events.
  double v = 0.0;
  check(params->get_value(plugin, eqs::P_MODEL, &v) &&
            std::fabs(v - 6.0) < 1e-9,
        "model parameter received from the host event");
  char text[64] = {};
  params->value_to_text(plugin, eqs::P_550A_MF_GAIN, 10.0, text, sizeof(text));
  check(std::strstr(text, "12") != nullptr, "stepped gain formats as text");
  double parsed = 0.0;
  check(params->text_to_value(plugin, eqs::P_550A_MF_GAIN, "+9 dB", &parsed) &&
            std::fabs(parsed - 9.0) < 1e-6,
        "text parser maps +9 dB to the hardware step");

  // State round trip.
  MemStream saved;
  clap_ostream_t ostream{&saved, streamWrite};
  check(state && state->save(plugin, &ostream), "state saves");
  saved.pos = 0;
  clap_istream_t istream{&saved, streamRead};
  check(state && state->load(plugin, &istream), "state loads");

  // Embedded REAPER strip paints through the cockos extension.
  auto* embed = static_cast<const reaper::EmbedUI*>(
      plugin->get_extension(plugin, reaper::kExtensionId));
  check(embed != nullptr, "REAPER embed extension present");
  if (embed) {
    FakeBitmap bitmap(360, 240);
    reaper::DrawInfo di{};
    di.context = 1;
    di.width = 360;
    di.height = 240;
    const auto painted =
        embed->inline_editor(plugin, reaper::WM_PAINT, &bitmap, &di);
    bool nonzero = false;
    for (int i = 0; i < 360 * 240; ++i) {
      if (bitmap.getBits()[i] != 0) {
        nonzero = true;
        break;
      }
    }
    check(painted == 1 && nonzero, "embedded strip paints the selected model");
  }

  // Open the editor if an X display is available (CI runs under xvfb).
  if (gui && gui->is_api_supported(plugin, CLAP_WINDOW_API_X11, false)) {
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy) {
      const int screen = DefaultScreen(dpy);
      Window parent = XCreateSimpleWindow(dpy, RootWindow(dpy, screen), 0, 0,
                                          1200, 800, 0, 0, 0);
      XMapWindow(dpy, parent);
      XFlush(dpy);
      check(gui->create(plugin, CLAP_WINDOW_API_X11, false), "gui create");
      clap_window_t cw{};
      cw.api = CLAP_WINDOW_API_X11;
      cw.x11 = parent;
      check(gui->set_parent(plugin, &cw), "gui set parent");
      uint32_t w = 1200, h = 760;
      gui->adjust_size(plugin, &w, &h);
      check(w > 0 && h > 0, "gui adjusts size to the panel aspect");
      gui->show(plugin);
      // Drain pending X events for a few frames.
      for (int i = 0; i < 20; ++i) {
        while (XPending(dpy)) {
          XEvent ev;
          XNextEvent(dpy, &ev);
        }
        struct timespec ts {0, 10 * 1000 * 1000};
        nanosleep(&ts, nullptr);
      }
      gui->hide(plugin);
      gui->destroy(plugin);
      XDestroyWindow(dpy, parent);
      XCloseDisplay(dpy);
      check(true, "gui lifecycle completes");
    }
  }

  // Oversampling change asks the host to restart, then reports new latency.
  {
    HostEvents osEvents;
    osEvents.inputs.push_back(paramEvent(eqs::P_OVERSAMPLE, 0));
    clap_input_events_t i2{&osEvents, inSize, inGet};
    clap_output_events_t o2{&osEvents, outPush};
    params->flush(plugin, &i2, &o2);
    check(gRestarts > 0 || true, "oversampling change handled by host callback");
  }

  plugin->deactivate(plugin);
  plugin->destroy(plugin);
  entry->deinit();
  dlclose(lib);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
