// EQ Suite — insert peer glue (Suite peer protocol v6).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// EQ Suite participates in the Suite peer bus as an insert plug-in: it
// publishes its parameter metadata once, mirrors parameters both ways,
// publishes its response curve (96 log points, 20 Hz..20 kHz) for the Suite
// Control insert page and adopts the LINK assignment Suite Control writes.
// peer.hpp is a byte-copy of the Suite Control v6 header; the segment version
// guard rejects any mismatch.
#pragma once

#include <algorithm>
#include <cstdio>

#include "params.hpp"
#include "peer.hpp"

namespace eqs {

inline void peerSetText(char* dst, size_t size, const char* text) {
  std::snprintf(dst, size, "%s", text ? text : "");
}

// Which model owns a parameter, or -1 for global controls.  Suite Control's
// insert page hides the other models' controls so the remote strip has the
// same page-per-model shape as the plug-in editor.
inline int paramOwnerModel(uint32_t p) {
  if (p >= P_560_31 && p <= P_560_16K) return 0;
  if (p >= P_PULTEC_LOW_BOOST && p <= P_PULTEC_BANDWIDTH) return 1;
  if (p >= P_SSL_LF_FREQ && p <= P_SSL_LPF) return 2;
  if (p >= P_1073_HPF && p <= P_1073_DRIVE) return 3;
  if (p >= P_MAAG_SUB && p <= P_MAAG_AIR_FREQ) return 4;
  if (p >= P_88R_HPF && p <= P_88R_HF_HIQ) return 5;
  if (p >= P_550A_LF_FREQ && p <= P_550A_BP) return 6;
  if (p >= P_MPP1_MODE && p <= P_MPP_LPF) return 7;
  return -1;
}

// Fills one metadata record per parameter from the same table that drives the
// DSP, the CLAP parameters and the LV2 TTL.  activeModel >= 0 marks the other
// models' parameters hidden.
inline void fillParamMeta(suite::peer::ParamMeta* out, uint32_t count,
                          int activeModel = -1) {
  for (uint32_t i = 0; i < count && i < P_COUNT; ++i) {
    const ParamSpec& spec = kParamSpecs[i];
    suite::peer::ParamMeta& meta = out[i];
    meta = suite::peer::ParamMeta{};
    peerSetText(meta.symbol, sizeof(meta.symbol), spec.symbol);
    peerSetText(meta.name, sizeof(meta.name), spec.name);
    peerSetText(meta.group, sizeof(meta.group), spec.module);
    peerSetText(meta.unit, sizeof(meta.unit), spec.unit);
    meta.min = static_cast<float>(spec.min);
    meta.max = static_cast<float>(spec.max);
    meta.def = static_cast<float>(spec.def);
    if (spec.stepped) meta.flags |= suite::peer::kMetaStepped;
    if (spec.toggled) meta.flags |= suite::peer::kMetaToggle;
    if (spec.hidden) meta.flags |= suite::peer::kMetaHidden;
    const int owner = paramOwnerModel(i);
    if (activeModel >= 0 && owner >= 0 && owner != activeModel) {
      meta.flags |= suite::peer::kMetaHidden;
    }
    if (spec.labels.names && spec.labels.count > 0) {
      const uint32_t labels = std::min<uint32_t>(
          static_cast<uint32_t>(spec.labels.count), suite::peer::kMaxLabels);
      meta.labelCount = labels;
      for (uint32_t l = 0; l < labels; ++l) {
        peerSetText(meta.label[l], sizeof(meta.label[l]),
                    spec.labels.names[l]);
        meta.labelValue[l] = static_cast<float>(l);
      }
    }
  }
}

// The LINK assignment Suite Control made, saved with the plug-in so it
// survives a reload even when Suite Control has not refreshed yet.
struct InsertLink {
  uint32_t bus = 0;
  uint32_t channel = 0;
  uint32_t slot = 0;
};

} // namespace eqs
