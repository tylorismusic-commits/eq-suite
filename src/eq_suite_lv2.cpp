// EQ Suite — LV2 plugin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Eight classic EQ models in one plugin.  The control ports mirror the CLAP
// parameter ids: port = 4 + ParamId.  The same engine and analytic response
// are shared with the CLAP build, and the Ardour inline-display extension
// publishes the active model's response curve for the mixer strip.
#include <lv2/atom/atom.h>
#include <lv2/core/lv2.h>
#include <lv2/state/state.h>
#include <lv2/urid/urid.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "dsp/engine.hpp"
#include "dsp/inline_curve.hpp"
#include "dsp/response.hpp"
#include "insert_peer.hpp"
#include "params.hpp"
#include "value_text.hpp"

namespace eqs {
namespace {

constexpr const char* kPluginUri =
    "https://github.com/tylorismusic-commits/eq-suite";
constexpr const char* kStateUri =
    "https://github.com/tylorismusic-commits/eq-suite#insert";
constexpr const char* kInlineInterfaceURI =
    "http://harrisonconsoles.com/lv2/inlinedisplay#interface";
constexpr const char* kInlineQueueDrawURI =
    "http://harrisonconsoles.com/lv2/inlinedisplay#queue_draw";

enum Port : uint32_t {
  PORT_AUDIO_IN_L = 0,
  PORT_AUDIO_IN_R = 1,
  PORT_AUDIO_OUT_L = 2,
  PORT_AUDIO_OUT_R = 3,
  PORT_FIRST_PARAM = 4,
  PORT_OUT_PEAK_L = PORT_FIRST_PARAM + P_COUNT,
  PORT_OUT_PEAK_R,
  PORT_IN_PEAK_L,
  PORT_IN_PEAK_R,
  PORT_LATENCY,
  PORT_COUNT
};

struct InlineDisplaySurface {
  unsigned char* data = nullptr;
  int width = 0;
  int height = 0;
  int stride = 0;
};

struct InlineDisplayQueueDraw {
  void* handle = nullptr;
  void (*queue_draw)(void* handle) = nullptr;
};

struct InlineDisplayInterface {
  InlineDisplaySurface* (*render)(void* instance, uint32_t width,
                                  uint32_t height) = nullptr;
};

struct Plugin {
  float sampleRate = 48000.0f;
  Shared shared;
  Engine engine;
  Meters meters;

  std::unique_ptr<float*[]> ports;
  float* audioInL = nullptr;
  float* audioInR = nullptr;
  float* audioOutL = nullptr;
  float* audioOutR = nullptr;
  float* outPeakL = nullptr;
  float* outPeakR = nullptr;
  float* inPeakL = nullptr;
  float* inPeakR = nullptr;
  float* latency = nullptr;
  float lastPort[P_COUNT] = {};
  bool portsSeen = false;
  bool restored = false;

  // Peer remote override layer: remote edits survive while the host leaves
  // its control port unchanged.
  std::atomic<float> remoteValue[P_COUNT];
  std::atomic<uint8_t> remoteOn[P_COUNT];

  // Seqlock snapshot for the inline display renderer.
  std::atomic<uint32_t> seq{0};
  InlineSnapshot snapshot;
  InlineDisplay display;
  InlineDisplaySurface surface;
  const InlineDisplayQueueDraw* queueDraw = nullptr;
  uint32_t drawCounter = 0;

  suite::peer::Client peer;
  bool peerRegistered = false;
  std::thread peerThread;
  std::atomic<bool> peerRun{false};
  std::atomic<uint32_t> linkBus{0};
  std::atomic<uint32_t> linkChannel{0};
  std::atomic<uint32_t> linkSlot{0};
  const LV2_URID_Map* map = nullptr;
  uint32_t chunkType = 0;
  uint32_t stateKey = 0;

  Plugin() {
    for (uint32_t i = 0; i < P_COUNT; ++i) {
      remoteValue[i].store(0.0f, std::memory_order_relaxed);
      remoteOn[i].store(0, std::memory_order_relaxed);
    }
  }

  void publishSnapshot() noexcept {
    const uint32_t s = seq.load(std::memory_order_relaxed);
    seq.store(s + 1, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    snapshot.controls = controlsFrom(shared);
    seq.store(s + 2, std::memory_order_release);
  }

  bool copySnapshot(InlineSnapshot& out) noexcept {
    for (int attempt = 0; attempt < 4; ++attempt) {
      const uint32_t s1 = seq.load(std::memory_order_acquire);
      if (s1 & 1u) continue;
      out = snapshot;
      std::atomic_thread_fence(std::memory_order_acquire);
      if (seq.load(std::memory_order_acquire) == s1) return true;
    }
    return false;
  }
};

LV2_Handle instantiate(const LV2_Descriptor*, double rate, const char*,
                       const LV2_Feature* const* features) {
  auto* p = new Plugin();
  p->sampleRate = static_cast<float>(rate > 0.0 ? rate : 48000.0);
  p->engine.prepare(p->sampleRate, static_cast<float>(p->shared.get(P_OVERSAMPLE)));
  p->engine.setControls(controlsFrom(p->shared));
  p->publishSnapshot();
  for (const LV2_Feature* const* f = features; f && *f; ++f) {
    if (!std::strcmp((*f)->URI, kInlineQueueDrawURI) && (*f)->data) {
      p->queueDraw = static_cast<const InlineDisplayQueueDraw*>(
          static_cast<const void*>((*f)->data));
    } else if (!std::strcmp((*f)->URI, LV2_URID__map) && (*f)->data) {
      p->map = static_cast<const LV2_URID_Map*>(
          static_cast<const void*>((*f)->data));
      p->chunkType = p->map->map(p->map->handle, LV2_ATOM__Chunk);
      p->stateKey = p->map->map(p->map->handle, kStateUri);
    }
  }
  return p;
}

void connectPort(LV2_Handle handle, uint32_t port, void* data) {
  auto* p = static_cast<Plugin*>(handle);
  switch (port) {
    case PORT_AUDIO_IN_L: p->audioInL = static_cast<float*>(data); break;
    case PORT_AUDIO_IN_R: p->audioInR = static_cast<float*>(data); break;
    case PORT_AUDIO_OUT_L: p->audioOutL = static_cast<float*>(data); break;
    case PORT_AUDIO_OUT_R: p->audioOutR = static_cast<float*>(data); break;
    case PORT_OUT_PEAK_L: p->outPeakL = static_cast<float*>(data); break;
    case PORT_OUT_PEAK_R: p->outPeakR = static_cast<float*>(data); break;
    case PORT_IN_PEAK_L: p->inPeakL = static_cast<float*>(data); break;
    case PORT_IN_PEAK_R: p->inPeakR = static_cast<float*>(data); break;
    case PORT_LATENCY: p->latency = static_cast<float*>(data); break;
    default:
      if (!p->ports) {
        p->ports = std::make_unique<float*[]>(PORT_COUNT);
        std::memset(p->ports.get(), 0, sizeof(float*) * PORT_COUNT);
      }
      if (port < PORT_COUNT) p->ports[port] = static_cast<float*>(data);
      break;
  }
}

void startPeer(Plugin* p) {
  if (p->peerRegistered) return;
  if (p->peer.registerSlot(0, "EQ Suite", P_COUNT, suite::peer::kKindInsert,
                           P_ENABLED) < 0) {
    return;
  }
  p->peerRegistered = true;
  suite::peer::ParamMeta meta[P_COUNT];
  fillParamMeta(meta, P_COUNT,
                std::clamp(static_cast<int>(p->shared.get(P_MODEL) + 0.5), 0, 7));
  p->peer.publishMeta(meta, P_COUNT);
  p->peer.setShortName("EQ");
  p->peer.setHasGr(false);
  p->peer.publishLink(p->linkBus.load(std::memory_order_relaxed),
                      p->linkChannel.load(std::memory_order_relaxed),
                      p->linkSlot.load(std::memory_order_relaxed));
  p->peerRun.store(true, std::memory_order_relaxed);
  p->peerThread = std::thread([p] {
    float curve[suite::peer::kMaxCurve] = {};
    auto currentModel = [p]() {
      return std::clamp(static_cast<int>(p->shared.get(P_MODEL) + 0.5), 0, 7);
    };
    int metaModel = currentModel();
    suite::peer::ParamMeta meta[P_COUNT];
    while (p->peerRun.load(std::memory_order_relaxed)) {
      if (p->peerRegistered) {
        const int nowModel = currentModel();
        if (nowModel != metaModel) {
          metaModel = nowModel;
          fillParamMeta(meta, P_COUNT, nowModel);
          p->peer.publishMeta(meta, P_COUNT);
        }
        for (uint32_t i = 0; i < P_COUNT; ++i) {
          double v = 0.0;
          if (p->peer.takeRemote(static_cast<int>(i), &v) &&
              std::fabs(v - p->shared.get(i)) > 1e-12) {
            p->shared.setFromHost(i, v);
            p->remoteValue[i].store(static_cast<float>(v),
                                    std::memory_order_relaxed);
            p->remoteOn[i].store(1, std::memory_order_release);
          }
        }
        suite::peer::LinkInfo link;
        if (p->peer.takeRemoteLink(&link)) {
          p->linkBus.store(link.bus, std::memory_order_relaxed);
          p->linkChannel.store(link.channel, std::memory_order_relaxed);
          p->linkSlot.store(link.slot, std::memory_order_relaxed);
        }
        for (uint32_t i = 0; i < P_COUNT; ++i) {
          p->peer.publish(static_cast<int>(i), p->shared.get(i));
          const std::string text =
              formatParamValue(p->shared, i, p->shared.get(i));
          p->peer.publishText(static_cast<int>(i), text.c_str());
        }
        const Controls c = controlsFrom(p->shared);
        fillPeerCurve(c, curve, suite::peer::kMaxCurve);
        p->peer.publishCurve(curve, suite::peer::kMaxCurve);
        p->peer.publishMeters(p->meters.inPeakLDb, p->meters.inPeakRDb,
                              p->meters.outPeakLDb, p->meters.outPeakRDb, 0.0f);
        p->peer.beat();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
  });
}

void activate(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  p->engine.prepare(p->sampleRate,
                    static_cast<float>(p->shared.get(P_OVERSAMPLE)));
  p->engine.reset();
  p->portsSeen = false;
  p->publishSnapshot();
  startPeer(p);
}

void deactivate(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  if (p->peerRun.exchange(false) && p->peerThread.joinable()) {
    p->peerThread.join();
  }
  if (p->peerRegistered) {
    p->peer.unregisterSlot();
    p->peerRegistered = false;
  }
}

void run(LV2_Handle handle, uint32_t frames) {
  auto* p = static_cast<Plugin*>(handle);
  if (!p->audioInL || !p->audioOutL) return;
  if (!p->audioInR) p->audioInR = p->audioInL;
  if (!p->audioOutR) p->audioOutR = p->audioOutL;

  if (p->ports) {
    if (!p->portsSeen) {
      for (uint32_t i = 0; i < P_COUNT; ++i) {
        float* v = p->ports[PORT_FIRST_PARAM + i];
        if (v) {
          p->shared.setFromHost(i, static_cast<double>(*v));
          p->lastPort[i] = *v;
        }
      }
      p->portsSeen = true;
    } else if (p->restored) {
      for (uint32_t i = 0; i < P_COUNT; ++i) {
        float* v = p->ports[PORT_FIRST_PARAM + i];
        if (v) p->lastPort[i] = *v;
        p->remoteValue[i].store(static_cast<float>(p->shared.get(i)),
                                std::memory_order_relaxed);
        p->remoteOn[i].store(1, std::memory_order_release);
      }
      p->restored = false;
    } else {
      for (uint32_t i = 0; i < P_COUNT; ++i) {
        float* v = p->ports[PORT_FIRST_PARAM + i];
        if (!v) continue;
        if (*v != p->lastPort[i]) {
          p->shared.setFromHost(i, static_cast<double>(*v));
          p->lastPort[i] = *v;
          p->remoteOn[i].store(0, std::memory_order_release);
        } else if (p->remoteOn[i].load(std::memory_order_acquire)) {
          p->shared.setFromHost(
              i, static_cast<double>(p->remoteValue[i].load(std::memory_order_relaxed)));
        }
      }
    }
  }
  const Controls c = controlsFrom(p->shared);
  p->engine.setControls(c);

  if (p->audioOutL != p->audioInL) {
    std::memcpy(p->audioOutL, p->audioInL, frames * sizeof(float));
  }
  if (p->audioOutR != p->audioInR) {
    std::memcpy(p->audioOutR, p->audioInR, frames * sizeof(float));
  }
  p->engine.process(p->audioOutL, p->audioOutR, static_cast<int>(frames),
                    p->meters);

  p->shared.inPeakLDb.store(p->meters.inPeakLDb, std::memory_order_relaxed);
  p->shared.inPeakRDb.store(p->meters.inPeakRDb, std::memory_order_relaxed);
  p->shared.outPeakLDb.store(p->meters.outPeakLDb, std::memory_order_relaxed);
  p->shared.outPeakRDb.store(p->meters.outPeakRDb, std::memory_order_relaxed);
  p->shared.outPeakDb.store(p->meters.outPeakDb, std::memory_order_relaxed);
  if (p->outPeakL) *p->outPeakL = p->meters.outPeakLDb;
  if (p->outPeakR) *p->outPeakR = p->meters.outPeakRDb;
  if (p->inPeakL) *p->inPeakL = p->meters.inPeakLDb;
  if (p->inPeakR) *p->inPeakR = p->meters.inPeakRDb;
  if (p->latency) *p->latency = static_cast<float>(p->engine.latencySamples());
  p->publishSnapshot();
  // Feed Ardour's mixer-strip curve display.
  if (p->queueDraw && p->queueDraw->queue_draw &&
      ((p->drawCounter++ & 31u) == 0u)) {
    p->queueDraw->queue_draw(p->queueDraw->handle);
  }
}

void cleanup(LV2_Handle handle) {
  auto* p = static_cast<Plugin*>(handle);
  if (p->peerRun.exchange(false) && p->peerThread.joinable()) {
    p->peerThread.join();
  }
  delete p;
}

// --------------------------------------------------------------- LV2 state
constexpr uint32_t kStateMagic = 0x53514545u; // EEQS
constexpr uint32_t kStateVersion = 1;

LV2_State_Status stateSave(LV2_Handle handle, LV2_State_Store_Function store,
                           LV2_State_Handle storeHandle, uint32_t,
                           const LV2_Feature* const*) {
  auto* p = static_cast<Plugin*>(handle);
  if (!p->chunkType || !p->stateKey) return LV2_STATE_ERR_UNKNOWN;
  const uint32_t count = P_COUNT;
  std::vector<uint8_t> blob(12 + count * sizeof(double) + 3 * sizeof(uint32_t));
  std::memcpy(blob.data(), &kStateMagic, 4);
  std::memcpy(blob.data() + 4, &kStateVersion, 4);
  std::memcpy(blob.data() + 8, &count, 4);
  size_t offset = 12;
  for (uint32_t i = 0; i < count; ++i) {
    const double v = p->shared.get(i);
    std::memcpy(blob.data() + offset, &v, sizeof(double));
    offset += sizeof(double);
  }
  const uint32_t link[3] = {p->linkBus.load(std::memory_order_relaxed),
                            p->linkChannel.load(std::memory_order_relaxed),
                            p->linkSlot.load(std::memory_order_relaxed)};
  std::memcpy(blob.data() + offset, link, sizeof(link));
  return store(storeHandle, p->stateKey, blob.data(), blob.size(),
               p->chunkType, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
}

LV2_State_Status stateRestore(LV2_Handle handle,
                              LV2_State_Retrieve_Function retrieve,
                              LV2_State_Handle stateHandle, uint32_t,
                              const LV2_Feature* const*) {
  auto* p = static_cast<Plugin*>(handle);
  size_t size = 0;
  uint32_t type = 0;
  uint32_t flags = 0;
  const void* data = retrieve(stateHandle, p->stateKey, &size, &type, &flags);
  if (!data) return LV2_STATE_ERR_NO_PROPERTY;
  if (!p->chunkType || type != p->chunkType) return LV2_STATE_ERR_BAD_TYPE;
  const uint32_t count = P_COUNT;
  const size_t expected = 12 + count * sizeof(double) + 3 * sizeof(uint32_t);
  if (size != expected) return LV2_STATE_ERR_BAD_TYPE;
  const auto* bytes = static_cast<const uint8_t*>(data);
  uint32_t magic = 0, version = 0, stored = 0;
  std::memcpy(&magic, bytes, 4);
  std::memcpy(&version, bytes + 4, 4);
  std::memcpy(&stored, bytes + 8, 4);
  if (magic != kStateMagic || version != kStateVersion || stored != count) {
    return LV2_STATE_ERR_UNKNOWN;
  }
  size_t offset = 12;
  for (uint32_t i = 0; i < count; ++i) {
    double v = 0.0;
    std::memcpy(&v, bytes + offset, sizeof(double));
    offset += sizeof(double);
    p->shared.setFromHost(i, v);
    p->remoteValue[i].store(static_cast<float>(v), std::memory_order_relaxed);
    p->remoteOn[i].store(1, std::memory_order_release);
  }
  uint32_t link[3] = {};
  std::memcpy(link, bytes + offset, sizeof(link));
  p->linkBus.store(link[0], std::memory_order_relaxed);
  p->linkChannel.store(link[1], std::memory_order_relaxed);
  p->linkSlot.store(link[2], std::memory_order_relaxed);
  p->restored = true;
  p->publishSnapshot();
  return LV2_STATE_SUCCESS;
}

const LV2_State_Interface kStateInterface = {stateSave, stateRestore};

InlineDisplaySurface* renderInline(void* instance, uint32_t width,
                                   uint32_t height) {
  auto* p = static_cast<Plugin*>(instance);
  if (!p) return nullptr;
  InlineSnapshot snap;
  if (!p->copySnapshot(snap)) return nullptr;
  InlineDisplay::Surface* surface = p->display.render(snap, width, height);
  if (!surface) return nullptr;
  p->surface.data = surface->data;
  p->surface.width = surface->width;
  p->surface.height = surface->height;
  p->surface.stride = surface->stride;
  return &p->surface;
}

const InlineDisplayInterface kDisplayInterface = {&renderInline};

const void* extensionData(const char* uri) {
  if (uri && !std::strcmp(uri, kInlineInterfaceURI)) return &kDisplayInterface;
  if (uri && !std::strcmp(uri, LV2_STATE__interface)) return &kStateInterface;
  return nullptr;
}

const LV2_Descriptor kDescriptor = {
    kPluginUri, instantiate, connectPort, activate, run, deactivate, cleanup,
    extensionData};

} // namespace
} // namespace eqs

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index) {
  return index == 0 ? &eqs::kDescriptor : nullptr;
}
