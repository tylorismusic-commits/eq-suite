// EQ Suite — LV2 UI host test (X11 + Xvfb)
// SPDX-License-Identifier: GPL-3.0-or-later
#include <dlfcn.h>
#include <lv2/ui/ui.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

struct HostResize {
  LV2UI_Resize api{};
  int w = 0, h = 0, calls = 0;
};
int onResize(void* handle, int w, int h) {
  auto* host = static_cast<HostResize*>(handle);
  host->w = w;
  host->h = h;
  ++host->calls;
  return 0;
}
void onWrite(LV2UI_Controller, uint32_t, uint32_t, uint32_t, const void*) {}
using DescriptorFn = const LV2UI_Descriptor* (*)(uint32_t);
} // namespace

int main(int argc, char** argv) {
  const std::string bundle = argc > 1 ? argv[1] : "build/lv2/eq-suite.lv2";
  const std::string library = bundle + "/eq_suite_ui.so";
  void* module = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!module) {
    std::printf("FAIL  cannot load %s: %s\n", library.c_str(), dlerror());
    return 1;
  }
  auto descriptor = reinterpret_cast<DescriptorFn>(dlsym(module, "lv2ui_descriptor"));
  check(descriptor != nullptr, "lv2ui_descriptor exported");
  if (!descriptor) return 1;
  const LV2UI_Descriptor* ui = descriptor(0);
  check(ui != nullptr, "UI descriptor exists");
  if (!ui) return 1;
  Display* dpy = XOpenDisplay(nullptr);
  if (!dpy) {
    std::printf("FAIL  cannot open X display (run under xvfb-run)\n");
    return 1;
  }
  const int screen = DefaultScreen(dpy);
  Window parent = XCreateSimpleWindow(dpy, RootWindow(dpy, screen), 0, 0,
                                      1200, 800, 0, 0, 0);
  XMapWindow(dpy, parent);
  XFlush(dpy);
  HostResize host;
  host.api.handle = &host;
  host.api.ui_resize = &onResize;
  float scale = 1.0f;
  LV2_Feature parentFeature{LV2_UI__parent,
                            reinterpret_cast<void*>(
                                static_cast<uintptr_t>(parent))};
  LV2_Feature resizeFeature{LV2_UI__resize, &host.api};
  LV2_Feature scaleFeature{LV2_UI__scaleFactor, &scale};
  const LV2_Feature* features[] = {&parentFeature, &resizeFeature,
                                   &scaleFeature, nullptr};
  LV2UI_Widget widget = nullptr;
  LV2UI_Handle handle = ui->instantiate(
      ui, "https://github.com/tylorismusic-commits/eq-suite",
      (bundle + "/").c_str(), &onWrite, nullptr, &widget, features);
  check(handle != nullptr && widget != nullptr, "UI instantiates inside X11 parent");
  if (!handle) return 1;
  check(host.calls > 0 && host.w == 1120 && host.h == 720,
        "UI asks for the 1120x720 logical size");
  const Window window =
      static_cast<Window>(reinterpret_cast<uintptr_t>(widget));
  XSizeHints hints{};
  long supplied = 0;
  const bool hintOk = XGetWMNormalHints(dpy, window, &hints, &supplied) != 0;
  check(hintOk && (hints.flags & PMinSize) != 0 && hints.min_width == 560 &&
            hints.min_height == 360,
        "UI advertises the 0.5x minimum size");
  check(hintOk && (hints.flags & PMaxSize) != 0 && hints.max_width == 2800 &&
            hints.max_height == 1800,
        "UI advertises the 2.5x maximum size");
  const auto* idle = static_cast<const LV2UI_Idle_Interface*>(
      ui->extension_data(LV2_UI__idleInterface));
  check(idle != nullptr, "idle interface available");
  bool ok = true;
  if (idle) {
    for (int i = 0; i < 5; ++i) ok = ok && idle->idle(handle) == 0;
  }
  check(ok, "UI idles and draws without crashing");
  ui->cleanup(handle);
  XDestroyWindow(dpy, parent);
  XCloseDisplay(dpy);
  dlclose(module);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
