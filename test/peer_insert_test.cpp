// EQ Suite — insert peer test (Suite protocol v6)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads the real CLAP plug-in, activates it and checks what Suite Control
// sees: kind, bypass index, parameter metadata, remote edits, the published
// response curve and the LINK assignment saved in the plug-in state.
#include <clap/all.h>
#include <dlfcn.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "params.hpp"
#include "peer.hpp"

namespace {
int failures = 0;
bool check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
  return ok;
}

uint32_t inSize(const clap_input_events_t*) { return 0; }
const clap_event_header_t* inGet(const clap_input_events_t*, uint32_t) {
  return nullptr;
}
bool outPush(const clap_output_events_t*, const clap_event_header_t*) {
  return true;
}
void requestCallback(const clap_host_t*) {}
const clap_host_t kHost = [] {
  clap_host_t h{};
  h.clap_version = CLAP_VERSION;
  h.name = "eq-insert-test";
  h.vendor = "tylorismusic";
  h.version = "0";
  h.request_callback = requestCallback;
  return h;
}();

clap_process_status process(const clap_plugin_t* plugin) {
  std::vector<float> l(256), r(256);
  for (int i = 0; i < 256; ++i) {
    l[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] =
        0.5f * std::sin(2.0f * 3.14159265f * 220.0f * i / 48000.0f);
  }
  float* chans[2] = {l.data(), r.data()};
  clap_audio_buffer_t buf{};
  buf.data32 = chans;
  buf.channel_count = 2;
  clap_input_events_t in{nullptr, inSize, inGet};
  clap_output_events_t out{nullptr, outPush};
  clap_process_t proc{};
  proc.frames_count = 256;
  proc.audio_inputs = &buf;
  proc.audio_inputs_count = 1;
  proc.audio_outputs = &buf;
  proc.audio_outputs_count = 1;
  proc.in_events = &in;
  proc.out_events = &out;
  return plugin->process(plugin, &proc);
}

struct MemStream {
  std::vector<unsigned char> data;
  size_t readPos = 0;
};
int64_t streamWrite(const clap_ostream_t* s, const void* buf, uint64_t size) {
  auto* m = static_cast<MemStream*>(s->ctx);
  const auto* b = static_cast<const unsigned char*>(buf);
  m->data.insert(m->data.end(), b, b + size);
  return static_cast<int64_t>(size);
}
} // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "build/clap/EqSuite.clap";
  void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!check(lib != nullptr, dlerror())) return 1;
  auto* entry =
      static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  if (!check(entry && entry->init(path), "bundle entry")) return 1;
  const auto* factory = static_cast<const clap_plugin_factory_t*>(
      entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  const clap_plugin_descriptor_t* desc =
      factory->get_plugin_descriptor(factory, 0);
  const clap_plugin_t* plugin =
      factory->create_plugin(factory, &kHost, desc->id);
  if (!check(plugin && plugin->init(plugin), "plugin instance")) return 1;
  check(plugin->activate(plugin, 48000.0, 16, 256), "plugin activates");
  process(plugin);

  suite::peer::Client viewer;
  auto* seg = viewer.segment();
  if (!check(seg != nullptr, "peer segment maps")) return 1;
  const int32_t pid = static_cast<int32_t>(getpid());
  int slot = -1;
  for (int i = 0; i < suite::peer::kSlots; ++i) {
    if (seg->slot[i].used.load(std::memory_order_acquire) &&
        seg->slot[i].ownerPid.load(std::memory_order_relaxed) == pid &&
        std::strcmp(seg->slot[i].name, "EQ Suite") == 0) {
      slot = i;
    }
  }
  if (!check(slot >= 0, "insert registers with the peer bus")) return 1;
  suite::peer::Slot& s = seg->slot[slot];

  check(s.kind.load() == suite::peer::kKindInsert, "kind is insert");
  check(s.bypassParam.load() == eqs::P_ENABLED, "bypass is P_ENABLED");
  check(s.metaReady.load(std::memory_order_acquire) ==
            static_cast<uint32_t>(eqs::P_COUNT),
        "metadata covers every parameter");
  check(std::strcmp(s.meta[eqs::P_MODEL].symbol, "model") == 0 &&
            s.meta[eqs::P_MODEL].labelCount == 8,
        "model enum metadata carries every model name");
  bool symbols = true;
  for (uint32_t i = 0; i < eqs::P_COUNT; ++i) {
    if (std::strcmp(s.meta[i].symbol, eqs::kParamSpecs[i].symbol) != 0) {
      symbols = false;
    }
  }
  check(symbols, "metadata symbols come from the parameter table");

  // Suite Control assigns an insert slot; the plug-in adopts it.
  s.linkBus.store(3);
  s.linkChannel.store(2);
  s.linkSlot.store(1);
  s.linkStamp.fetch_add(1, std::memory_order_release);
  std::this_thread::sleep_for(std::chrono::milliseconds(160));
  process(plugin);

  const auto* state = static_cast<const clap_plugin_state_t*>(
      plugin->get_extension(plugin, CLAP_EXT_STATE));
  if (check(state != nullptr, "state extension")) {
    MemStream saved;
    clap_ostream_t out{&saved, streamWrite};
    check(state->save(plugin, &out), "state saves");
    bool found = false;
    for (size_t i = 0; i + 20 <= saved.data.size(); ++i) {
      uint32_t header[5];
      std::memcpy(header, saved.data.data() + i, sizeof(header));
      if (header[0] == 0x4b504c43 && header[1] == 1 && header[2] == 3 &&
          header[3] == 2 && header[4] == 1) {
        found = true;
        break;
      }
    }
    check(found, "LINK assignment is saved in the plug-in state");
  }

  // Remote edit reaches the insert parameter.
  suite::peer::Client::writeRemote(s, eqs::P_MAAG_AIR_GAIN, 0.8);
  suite::peer::Client::writeRemote(s, eqs::P_MODEL, 4.0);
  suite::peer::Client::writeRemote(s, eqs::P_MAAG_AIR_FREQ, 4.0);
  std::this_thread::sleep_for(std::chrono::milliseconds(160));
  process(plugin);
  const auto* params = static_cast<const clap_plugin_params_t*>(
      plugin->get_extension(plugin, CLAP_EXT_PARAMS));
  double value = 0.0;
  check(params && params->get_value(plugin, eqs::P_MAAG_AIR_GAIN, &value) &&
            std::fabs(value - 0.8) < 1e-9,
        "remote edit reaches the insert parameter");
  check(params && params->get_value(plugin, eqs::P_MODEL, &value) &&
            std::fabs(value - 4.0) < 1e-9,
        "remote model change reaches the insert");

  suite::peer::Hub hub;
  hub.refresh();
  int hubEntry = -1;
  for (int i = 0; i < hub.size(); ++i) {
    if (hub.ownerPid(i) == pid && std::strcmp(hub.name(i), "EQ Suite") == 0) {
      hubEntry = i;
    }
  }
  if (check(hubEntry >= 0, "hub lists the insert")) {
    std::vector<float> curve(suite::peer::kMaxCurve, 0.0f);
    const uint32_t n = hub.curve(hubEntry, curve.data(), curve.size());
    bool curveNonZero = false;
    for (uint32_t i = 0; i < n; ++i) {
      if (std::fabs(curve[i]) > 0.01f) curveNonZero = true;
    }
    char label[128];
    std::snprintf(label, sizeof(label),
                  "response curve published (%u points, non-flat=%d)", n,
                  curveNonZero ? 1 : 0);
    check(n == suite::peer::kMaxCurve && curveNonZero, label);
    char text[32] = {};
    hub.text(hubEntry, eqs::P_MAAG_AIR_GAIN, text, sizeof(text));
    check(std::strstr(text, "dB") != nullptr,
          "generic insert page receives the formatted readout");

    // Metadata follows the active model so Suite Control's insert page shows
    // one model's controls, not every model's at once.
    const auto& activeMeta = hub.meta(hubEntry, eqs::P_MAAG_AIR_GAIN);
    const auto& otherMeta = hub.meta(hubEntry, eqs::P_560_1K);
    check((activeMeta.flags & suite::peer::kMetaHidden) == 0 &&
              (otherMeta.flags & suite::peer::kMetaHidden) != 0,
          "insert metadata hides inactive models for Suite Control");
  }

  // Process with the new model and check output meter telemetry reaches the hub.
  for (int i = 0; i < 8; ++i) process(plugin);
  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  if (hubEntry >= 0) {
    float inL = 0, inR = 0, outL = 0, outR = 0, gr = 0;
    hub.meter(hubEntry, &inL, &inR, &outL, &outR, &gr);
    check(outL > -60.0f && inL > -60.0f, "input/output meters reach the hub");
  }

  plugin->deactivate(plugin);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  check(s.used.load(std::memory_order_acquire) == 0,
        "insert unregisters on deactivate");
  plugin->destroy(plugin);
  entry->deinit();
  dlclose(lib);
  std::printf("%d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}
