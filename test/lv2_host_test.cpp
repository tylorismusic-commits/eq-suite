// EQ Suite — LV2 plugin smoke test (direct descriptor loading)
// SPDX-License-Identifier: GPL-3.0-or-later
#include <lv2/atom/atom.h>
#include <lv2/core/lv2.h>
#include <lv2/state/state.h>
#include <lv2/urid/urid.h>

#include <dlfcn.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "params.hpp"

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

struct UriMap {
  std::map<std::string, LV2_URID> ids;
  LV2_URID next = 1;
};
LV2_URID mapUri(LV2_URID_Map_Handle h, const char* uri) {
  auto* m = static_cast<UriMap*>(h);
  auto it = m->ids.find(uri);
  if (it != m->ids.end()) return it->second;
  const LV2_URID id = m->next++;
  m->ids[uri] = id;
  return id;
}

struct InlineDisplaySurface {
  unsigned char* data;
  int width, height, stride;
};
struct InlineDisplayInterface {
  InlineDisplaySurface* (*render)(void*, uint32_t, uint32_t);
};

struct SavedState {
  std::string key;
  std::vector<unsigned char> data;
  uint32_t type = 0;
};
LV2_State_Status storeFn(LV2_State_Handle h, uint32_t key, const void* value,
                         size_t size, uint32_t type, uint32_t) {
  auto* st = static_cast<SavedState*>(h);
  st->key = std::to_string(key);
  st->data.assign(static_cast<const unsigned char*>(value),
                  static_cast<const unsigned char*>(value) + size);
  st->type = type;
  return LV2_STATE_SUCCESS;
}
const void* retrieveFn(LV2_State_Handle h, uint32_t key, size_t* size,
                       uint32_t* type, uint32_t*) {
  auto* st = static_cast<SavedState*>(h);
  if (st->key != std::to_string(key)) return nullptr;
  *size = st->data.size();
  *type = st->type;
  return st->data.data();
}

using DescriptorFn = const LV2_Descriptor* (*)(uint32_t);
} // namespace

int main(int argc, char** argv) {
  const std::string bundle = argc > 1 ? argv[1] : "build/lv2/eq-suite.lv2";
  const std::string library = bundle + "/eq_suite.so";
  void* module = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!module) {
    std::printf("FAIL  cannot load %s: %s\n", library.c_str(), dlerror());
    return 1;
  }
  auto descriptor = reinterpret_cast<DescriptorFn>(dlsym(module, "lv2_descriptor"));
  check(descriptor != nullptr, "lv2_descriptor exported");
  if (!descriptor) return 1;
  const LV2_Descriptor* desc = descriptor(0);
  check(desc != nullptr, "descriptor index 0 exists");
  if (!desc) return 1;
  check(std::strcmp(desc->URI,
                    "https://github.com/tylorismusic-commits/eq-suite") == 0,
        "plugin URI is the stable EQ Suite URI");

  UriMap um;
  LV2_URID_Map map{&um, &mapUri};
  LV2_Feature mapFeature{LV2_URID__map, &map};
  const LV2_Feature* features[] = {&mapFeature, nullptr};
  LV2_Handle inst = desc->instantiate(desc, 48000.0, bundle.c_str(), features);
  check(inst != nullptr, "plugin instantiates at 48 kHz");
  if (!inst) return 1;

  const uint32_t frames = 256;
  std::vector<float> inL(frames), inR(frames), outL(frames), outR(frames);
  float grOut = 0, outPeakL = 0, outPeakR = 0, inPeakL = 0, inPeakR = 0,
        latency = 0;
  desc->connect_port(inst, 0, inL.data());
  desc->connect_port(inst, 1, inR.data());
  desc->connect_port(inst, 2, outL.data());
  desc->connect_port(inst, 3, outR.data());
  std::vector<float> controls(eqs::P_COUNT);
  for (uint32_t i = 0; i < eqs::P_COUNT; ++i) {
    controls[i] = static_cast<float>(eqs::kParamSpecs[i].def);
    desc->connect_port(inst, 4 + i, &controls[i]);
  }
  const uint32_t meterBase = 4 + eqs::P_COUNT;
  desc->connect_port(inst, meterBase + 0, &outPeakL);
  desc->connect_port(inst, meterBase + 1, &outPeakR);
  desc->connect_port(inst, meterBase + 2, &inPeakL);
  desc->connect_port(inst, meterBase + 3, &inPeakR);
  desc->connect_port(inst, meterBase + 4, &latency);
  (void)grOut;

  desc->activate(inst);
  // API 550A +12 dB on the selected page.
  controls[eqs::P_MODEL] = 6.0f;
  controls[eqs::P_550A_MF_GAIN] = 10.0f;
  for (int block = 0; block < 8; ++block) {
    for (uint32_t i = 0; i < frames; ++i) {
      inL[i] = inR[i] = 0.3f * std::sin(2.0f * 3.14159265f * 1000.0f * i / 48000.0f);
    }
    desc->run(inst, frames);
    bool finite = true;
    for (uint32_t i = 0; i < frames; ++i) {
      finite = finite && std::isfinite(outL[i]) && std::isfinite(outR[i]);
    }
    if (!finite) {
      check(false, "LV2 audio output stays finite");
      break;
    }
  }
  check(std::isfinite(outL[100]) && std::fabs(latency - 45.0f) < 0.5f,
        "LV2 audio runs and reports 45 samples latency at 4x");
  check(inPeakL > -60.0f && outPeakL > -60.0f, "LV2 meter ports are driven");

  auto* display = static_cast<const InlineDisplayInterface*>(
      desc->extension_data("http://harrisonconsoles.com/lv2/inlinedisplay#interface"));
  check(display != nullptr, "inline display interface exported");
  if (display) {
    InlineDisplaySurface* surface = display->render(inst, 360, 100);
    bool nonzero = false;
    if (surface && surface->data) {
      for (int i = 0; i < surface->width * surface->height; ++i) {
        if (reinterpret_cast<uint32_t*>(surface->data)[i] != 0) {
          nonzero = true;
          break;
        }
      }
    }
    check(surface && surface->width == 360 && surface->height == 100 && nonzero,
          "inline display renders a non-empty mixer-strip curve");
  }

  auto* state = static_cast<const LV2_State_Interface*>(
      desc->extension_data(LV2_STATE__interface));
  check(state != nullptr, "state interface exported");
  if (state) {
    SavedState saved;
    check(state->save(inst, &storeFn, &saved, 0, features) == LV2_STATE_SUCCESS &&
              !saved.data.empty(),
          "LV2 state saves");
    SavedState copy = saved;
    check(state->restore(inst, &retrieveFn, &copy, 0, features) ==
              LV2_STATE_SUCCESS,
          "LV2 state restores");
  }

  desc->deactivate(inst);
  desc->cleanup(inst);
  dlclose(module);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
