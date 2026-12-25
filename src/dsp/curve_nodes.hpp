// EQ Suite — interactive curve nodes
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Maps the active model's bands to the draggable nodes in the embedded
// response view: drag adjusts frequency/gain, wheel adjusts Q/bandwidth, and
// double-click returns the band to neutral.  The REAPER embedded strip uses
// these helpers so its curve behaves like the main editor.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "dsp/controls.hpp"
#include "dsp/mapping.hpp"
#include "params.hpp"

namespace eqs {

struct CurveNode {
  uint32_t freqParam = 0xffffffffu;
  uint32_t gainParam = 0xffffffffu;
  uint32_t qParam = 0xffffffffu;
  uint32_t modeParam = 0xffffffffu;
  bool freqEditable = false;
  bool qEditable = false;
  bool gainStepped = false;
  float freq = 1000.0f;
  float gainDb = 0.0f;
  int accent = 0;
  int band = 0;
};

namespace curve_detail {

template <size_t N>
inline int nearest(const float (&table)[N], float v) {
  int best = 0;
  float d = 1.0e30f;
  for (int i = 0; i < static_cast<int>(N); ++i) {
    const float x = std::fabs(table[i] - v);
    if (x < d) {
      d = x;
      best = i;
    }
  }
  return best;
}

inline float rawFromLog(float hz, float lo, float hi) {
  return std::log(std::max(hz, lo * 0.5f) / lo) / std::log(hi / lo);
}

} // namespace curve_detail

inline void buildCurveNodes(const Controls& c, std::vector<CurveNode>& out) {
  out.clear();
  auto add = [&](CurveNode n) { out.push_back(n); };
  switch (static_cast<Model>(c.model)) {
    case Model::Api560: {
      for (int i = 0; i < 10; ++i) {
        CurveNode n;
        n.freq = k560Freq[i];
        n.gainDb = api560GainDb(c.g560[i]);
        n.gainParam = P_560_31 + static_cast<uint32_t>(i);
        n.gainStepped = true;
        n.accent = 1;
        n.band = i;
        add(n);
      }
      break;
    }
    case Model::PultecEqp1a: {
      {
        CurveNode n;
        n.freq = kPultecLowFreq[std::clamp(
            static_cast<int>(std::lround(c.pultecLowFreq)), 0, 3)];
        n.gainDb = pultecLowBoostDb(c.pultecLowBoost) -
                   pultecLowCutDb(c.pultecLowCut);
        n.freqParam = P_PULTEC_LOW_FREQ;
        n.gainParam = P_PULTEC_LOW_BOOST;
        n.freqEditable = true;
        n.accent = 0;
        add(n);
      }
      {
        CurveNode n;
        n.freq = kPultecHighFreq[std::clamp(
            static_cast<int>(std::lround(c.pultecHighFreq)), 0, 6)];
        n.gainDb = pultecHighBoostDb(c.pultecHighBoost, c.pultecBandwidth);
        n.freqParam = P_PULTEC_HIGH_FREQ;
        n.gainParam = P_PULTEC_HIGH_BOOST;
        n.qParam = P_PULTEC_BANDWIDTH;
        n.freqEditable = true;
        n.qEditable = true;
        n.accent = 2;
        n.band = 1;
        add(n);
      }
      {
        CurveNode n;
        n.freq = kPultecHighCutFreq[std::clamp(
            static_cast<int>(std::lround(c.pultecHighCutFreq)), 0, 2)];
        n.gainDb = -pultecHighCutDb(c.pultecHighCut);
        n.freqParam = P_PULTEC_HIGH_CUT_FREQ;
        n.gainParam = P_PULTEC_HIGH_CUT;
        n.freqEditable = true;
        n.accent = 3;
        n.band = 2;
        add(n);
      }
      break;
    }
    case Model::Ssl4000G: {
      CurveNode lf;
      lf.freq = sslLfFreq(c.sslLfFreq);
      lf.gainDb = sslLfGainDb(c.sslLfGain);
      lf.freqParam = P_SSL_LF_FREQ;
      lf.gainParam = P_SSL_LF_GAIN;
      lf.freqEditable = true;
      lf.accent = 0;
      lf.band = 0;
      add(lf);
      CurveNode lmf;
      lmf.freq = sslLmfFreq(c.sslLmfFreq, c.sslLmfDiv3 > 0.5f);
      lmf.gainDb = sslMidGainDb(c.sslLmfGain, c.sslLmfQ);
      lmf.freqParam = P_SSL_LMF_FREQ;
      lmf.gainParam = P_SSL_LMF_GAIN;
      lmf.qParam = P_SSL_LMF_Q;
      lmf.freqEditable = true;
      lmf.qEditable = true;
      lmf.accent = 1;
      lmf.band = 1;
      add(lmf);
      CurveNode hmf;
      hmf.freq = sslHmfFreq(c.sslHmfFreq, c.sslHmfMul3 > 0.5f);
      hmf.gainDb = sslMidGainDb(c.sslHmfGain, c.sslHmfQ);
      hmf.freqParam = P_SSL_HMF_FREQ;
      hmf.gainParam = P_SSL_HMF_GAIN;
      hmf.qParam = P_SSL_HMF_Q;
      hmf.freqEditable = true;
      hmf.qEditable = true;
      hmf.accent = 2;
      hmf.band = 2;
      add(hmf);
      CurveNode hf;
      hf.freq = sslHfFreq(c.sslHfFreq);
      hf.gainDb = sslHfGainDb(c.sslHfGain);
      hf.freqParam = P_SSL_HF_FREQ;
      hf.gainParam = P_SSL_HF_GAIN;
      hf.freqEditable = true;
      hf.accent = 3;
      hf.band = 3;
      add(hf);
      break;
    }
    case Model::Neve1073: {
      CurveNode lo;
      lo.freq = k1073Low[std::clamp(
          static_cast<int>(std::lround(c.n1073LowFreq)), 0, 3)];
      lo.gainDb = n1073LowGainDb(c.n1073LowGain);
      lo.freqParam = P_1073_LOW_FREQ;
      lo.gainParam = P_1073_LOW_GAIN;
      lo.freqEditable = true;
      lo.accent = 0;
      lo.band = 0;
      add(lo);
      CurveNode mid;
      mid.freq = k1073Mid[std::clamp(
          static_cast<int>(std::lround(c.n1073MidFreq)), 0, 5)];
      mid.gainDb = n1073MidGainDb(c.n1073MidGain);
      mid.freqParam = P_1073_MID_FREQ;
      mid.gainParam = P_1073_MID_GAIN;
      mid.freqEditable = true;
      mid.accent = 2;
      mid.band = 1;
      add(mid);
      CurveNode hi;
      hi.freq = 12000.0f;
      hi.gainDb = n1073HighGainDb(c.n1073HighGain);
      hi.gainParam = P_1073_HIGH_GAIN;
      hi.accent = 1;
      hi.band = 2;
      add(hi);
      break;
    }
    case Model::MaagEq4: {
      const float gains[5] = {maagGainDb(c.maagSub), maagGainDb(c.maag40),
                              maagGainDb(c.maag160), maagGainDb(c.maag650),
                              maagGainDb(c.maag2500)};
      const float freqs[5] = {10.0f, 40.0f, 160.0f, 650.0f, 2500.0f};
      const uint32_t ids[5] = {P_MAAG_SUB, P_MAAG_40, P_MAAG_160, P_MAAG_650,
                               P_MAAG_2500};
      for (int i = 0; i < 5; ++i) {
        CurveNode n;
        n.freq = freqs[i];
        n.gainDb = gains[i];
        n.gainParam = ids[i];
        n.accent = i == 0 ? 0 : (i == 2 ? 1 : (i == 3 ? 2 : 3));
        n.band = i;
        add(n);
      }
      const int air = maagAirIndex(c.maagAirFreq);
      if (air > 0) {
        CurveNode n;
        n.freq = kMaagAirFreq[air - 1];
        n.gainDb = maagAirGainDb(c.maagAirGain);
        n.freqParam = P_MAAG_AIR_FREQ;
        n.gainParam = P_MAAG_AIR_GAIN;
        n.freqEditable = true;
        n.accent = 0;
        n.band = 5;
        add(n);
      }
      break;
    }
    case Model::Neve88r: {
      CurveNode lf;
      lf.freq = n88rLfFreq(c.n88rLfFreq);
      lf.gainDb = n88rGainDb(c.n88rLfGain);
      lf.freqParam = P_88R_LF_FREQ;
      lf.gainParam = P_88R_LF_GAIN;
      lf.freqEditable = true;
      lf.accent = 0;
      lf.band = 0;
      add(lf);
      CurveNode lmf;
      lmf.freq = n88rLmfFreq(c.n88rLmfFreq);
      lmf.gainDb = n88rGainDb(c.n88rLmfGain);
      lmf.freqParam = P_88R_LMF_FREQ;
      lmf.gainParam = P_88R_LMF_GAIN;
      lmf.qParam = P_88R_LMF_Q;
      lmf.freqEditable = true;
      lmf.qEditable = true;
      lmf.accent = 1;
      lmf.band = 1;
      add(lmf);
      CurveNode hmf;
      hmf.freq = n88rHmfFreq(c.n88rHmfFreq);
      hmf.gainDb = n88rGainDb(c.n88rHmfGain);
      hmf.freqParam = P_88R_HMF_FREQ;
      hmf.gainParam = P_88R_HMF_GAIN;
      hmf.qParam = P_88R_HMF_Q;
      hmf.freqEditable = true;
      hmf.qEditable = true;
      hmf.accent = 2;
      hmf.band = 2;
      add(hmf);
      CurveNode hf;
      hf.freq = n88rHfFreq(c.n88rHfFreq);
      hf.gainDb = n88rGainDb(c.n88rHfGain);
      hf.freqParam = P_88R_HF_FREQ;
      hf.gainParam = P_88R_HF_GAIN;
      hf.freqEditable = true;
      hf.accent = 3;
      hf.band = 3;
      add(hf);
      break;
    }
    case Model::Api550a: {
      CurveNode lo;
      lo.freq = k550aLf[std::clamp(static_cast<int>(std::lround(c.api550aLfFreq)), 0, 6)];
      lo.gainDb = api550aGainDb(c.api550aLfGain);
      lo.freqParam = P_550A_LF_FREQ;
      lo.gainParam = P_550A_LF_GAIN;
      lo.freqEditable = true;
      lo.gainStepped = true;
      lo.accent = 0;
      add(lo);
      CurveNode mid;
      mid.freq = k550aMf[std::clamp(static_cast<int>(std::lround(c.api550aMfFreq)), 0, 6)];
      mid.gainDb = api550aGainDb(c.api550aMfGain);
      mid.freqParam = P_550A_MF_FREQ;
      mid.gainParam = P_550A_MF_GAIN;
      mid.freqEditable = true;
      mid.gainStepped = true;
      mid.accent = 1;
      mid.band = 1;
      add(mid);
      CurveNode hi;
      hi.freq = k550aHf[std::clamp(static_cast<int>(std::lround(c.api550aHfFreq)), 0, 6)];
      hi.gainDb = api550aGainDb(c.api550aHfGain);
      hi.freqParam = P_550A_HF_FREQ;
      hi.gainParam = P_550A_HF_GAIN;
      hi.freqEditable = true;
      hi.gainStepped = true;
      hi.accent = 2;
      hi.band = 2;
      add(hi);
      break;
    }
    default: { // Massive Passive
      for (int b = 0; b < 4; ++b) {
        const uint32_t base = P_MPP1_MODE + static_cast<uint32_t>(b) * 5u;
        CurveNode n;
        n.freq = mppFreq(b, c.mppFreq[b]);
        n.modeParam = base + 0;
        n.freqParam = base + 1;
        n.gainParam = base + 2;
        n.qParam = base + 4;
        n.freqEditable = true;
        n.qEditable = true;
        const int mode = mppMode(c.mppMode[b]);
        const float rawGain = mppGainDb(c.mppGain[b]);
        const bool shelf = c.mppShelf[b] > 0.5f;
        const float eff = shelf ? mppShelfGainDb(rawGain, c.mppBw[b])
                                : mppBellGainDb(rawGain, c.mppBw[b]);
        n.gainDb = mode == 0 ? 0.0f : (mode == 1 ? eff : -eff);
        n.accent = b;
        n.band = b;
        add(n);
      }
      break;
    }
  }
}

inline void setNodeFreq(Shared& shared, uint32_t param, float hz) {
  switch (param) {
    case P_PULTEC_LOW_FREQ:
      shared.set(param, curve_detail::nearest(kPultecLowFreq, hz));
      break;
    case P_PULTEC_HIGH_FREQ:
      shared.set(param, curve_detail::nearest(kPultecHighFreq, hz));
      break;
    case P_PULTEC_HIGH_CUT_FREQ:
      shared.set(param, curve_detail::nearest(kPultecHighCutFreq, hz));
      break;
    case P_SSL_LF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 30.0f, 450.0f));
      break;
    case P_SSL_LMF_FREQ: {
      const bool div3 = shared.get(P_SSL_LMF_DIV3) > 0.5;
      shared.set(param, curve_detail::rawFromLog(div3 ? hz * 3.0f : hz, 200.0f,
                                                 2500.0f));
      break;
    }
    case P_SSL_HMF_FREQ: {
      const bool mul3 = shared.get(P_SSL_HMF_MUL3) > 0.5;
      shared.set(param, curve_detail::rawFromLog(mul3 ? hz / 3.0f : hz, 600.0f,
                                                 7000.0f));
      break;
    }
    case P_SSL_HF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 1500.0f, 16000.0f));
      break;
    case P_1073_LOW_FREQ:
      shared.set(param, curve_detail::nearest(k1073Low, hz));
      break;
    case P_1073_MID_FREQ:
      shared.set(param, curve_detail::nearest(k1073Mid, hz));
      break;
    case P_MAAG_AIR_FREQ: {
      const int idx = curve_detail::nearest(kMaagAirFreq, hz) + 1;
      shared.set(param, std::clamp(idx, 1, 5));
      break;
    }
    case P_88R_LF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 33.0f, 440.0f));
      break;
    case P_88R_LMF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 120.0f, 2000.0f));
      break;
    case P_88R_HMF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 800.0f, 9000.0f));
      break;
    case P_88R_HF_FREQ:
      shared.set(param, curve_detail::rawFromLog(hz, 1500.0f, 18000.0f));
      break;
    case P_550A_LF_FREQ:
      shared.set(param, curve_detail::nearest(k550aLf, hz));
      break;
    case P_550A_MF_FREQ:
      shared.set(param, curve_detail::nearest(k550aMf, hz));
      break;
    case P_550A_HF_FREQ:
      shared.set(param, curve_detail::nearest(k550aHf, hz));
      break;
    default: {
      if (param >= P_MPP1_MODE && param <= P_MPP4_FREQ) {
        const int band = (static_cast<int>(param) - P_MPP1_MODE) / 5;
        const int i = curve_detail::nearest(kMppFreq[band], hz);
        shared.set(param, static_cast<double>(i));
      }
      break;
    }
  }
}

inline void setNodeGain(Shared& shared, uint32_t param, uint32_t modeParam,
                        float db) {
  switch (param) {
    case P_560_31: case P_560_63: case P_560_125: case P_560_250:
    case P_560_500: case P_560_1K: case P_560_2K: case P_560_4K:
    case P_560_8K: case P_560_16K:
      shared.set(param, std::round(db / 2.0f + 8.0f));
      break;
    case P_PULTEC_LOW_BOOST:
      shared.set(param, std::max(0.0f, db) / 1.35f);
      break;
    case P_PULTEC_LOW_CUT:
      shared.set(param, std::fabs(db) / 1.75f);
      break;
    case P_PULTEC_HIGH_CUT:
      shared.set(param, std::fabs(db) / 1.6f);
      break;
    case P_PULTEC_HIGH_BOOST: {
      const float bw = static_cast<float>(shared.get(P_PULTEC_BANDWIDTH));
      const float maxDb = pultecHighMaxDb(bw);
      shared.set(param, std::max(0.0f, db) / maxDb * 10.0f);
      break;
    }
    case P_SSL_LF_GAIN: case P_SSL_HF_GAIN:
      shared.set(param, db / 34.0f + 0.5f);
      break;
    case P_SSL_LMF_GAIN: case P_SSL_HMF_GAIN: {
      const uint32_t qp = param == P_SSL_LMF_GAIN ? P_SSL_LMF_Q : P_SSL_HMF_Q;
      const float scale =
          (15.0f + 5.0f * clamp01(static_cast<float>(shared.get(qp)))) / 20.0f;
      shared.set(param, db / (20.0f * scale) + 0.5f);
      break;
    }
    case P_1073_LOW_GAIN: case P_1073_HIGH_GAIN:
      shared.set(param, db / 32.0f + 0.5f);
      break;
    case P_1073_MID_GAIN:
      shared.set(param, db / 36.0f + 0.5f);
      break;
    case P_MAAG_SUB: case P_MAAG_40: case P_MAAG_160: case P_MAAG_650:
    case P_MAAG_2500:
      shared.set(param, db >= 0.0f ? 0.5f + db / 30.0f : 0.5f + db / 9.0f);
      break;
    case P_MAAG_AIR_GAIN:
      shared.set(param, std::max(0.0f, db) / 20.0f);
      break;
    case P_88R_LF_GAIN: case P_88R_LMF_GAIN: case P_88R_HMF_GAIN:
    case P_88R_HF_GAIN:
      shared.set(param, db / 40.0f + 0.5f);
      break;
    case P_550A_LF_GAIN: case P_550A_MF_GAIN: case P_550A_HF_GAIN:
      shared.set(param, curve_detail::nearest(k550aGain, db));
      break;
    default:
      if (param >= P_MPP1_GAIN && param <= P_MPP4_GAIN) {
        if (modeParam != 0xffffffffu) {
          if (std::fabs(db) < 0.08f) {
            shared.set(modeParam, 0.0);
            shared.set(param, 0.0);
          } else {
            shared.set(modeParam, db >= 0.0f ? 1.0 : 2.0);
            shared.set(param, std::min(std::fabs(db), 20.0f) / 20.0f);
          }
        } else {
          shared.set(param, std::min(std::fabs(db), 20.0f) / 20.0f);
        }
      }
      break;
  }
}

inline void adjustNodeQ(Shared& shared, uint32_t param, double steps) {
  switch (param) {
    case P_PULTEC_BANDWIDTH:
      shared.set(param, shared.get(param) - steps * 0.05);
      break;
    case P_SSL_LMF_Q: case P_SSL_HMF_Q:
    case P_88R_LMF_Q: case P_88R_HMF_Q:
      shared.set(param, shared.get(param) + steps * 0.04);
      break;
    case P_MPP1_BW: case P_MPP2_BW: case P_MPP3_BW: case P_MPP4_BW:
      shared.set(param, shared.get(param) + steps * 0.04);
      break;
    default:
      break;
  }
}

inline void resetCurveNode(Shared& shared, const CurveNode& n) {
  switch (n.gainParam) {
    case P_560_31: case P_560_63: case P_560_125: case P_560_250:
    case P_560_500: case P_560_1K: case P_560_2K: case P_560_4K:
    case P_560_8K: case P_560_16K:
      shared.set(n.gainParam, 8.0);
      break;
    case P_PULTEC_LOW_BOOST: case P_PULTEC_LOW_CUT:
    case P_PULTEC_HIGH_BOOST: case P_PULTEC_HIGH_CUT:
      shared.set(n.gainParam, 0.0);
      break;
    case P_SSL_LF_GAIN: case P_SSL_HF_GAIN:
    case P_SSL_LMF_GAIN: case P_SSL_HMF_GAIN:
    case P_1073_LOW_GAIN: case P_1073_MID_GAIN: case P_1073_HIGH_GAIN:
    case P_88R_LF_GAIN: case P_88R_LMF_GAIN: case P_88R_HMF_GAIN:
    case P_88R_HF_GAIN:
      shared.set(n.gainParam, 0.5);
      break;
    case P_MAAG_SUB: case P_MAAG_40: case P_MAAG_160: case P_MAAG_650:
    case P_MAAG_2500:
      shared.set(n.gainParam, 0.5);
      break;
    case P_MAAG_AIR_GAIN:
      shared.set(n.gainParam, 0.0);
      break;
    case P_550A_LF_GAIN: case P_550A_MF_GAIN: case P_550A_HF_GAIN:
      shared.set(n.gainParam, 5.0);
      break;
    default:
      if (n.modeParam != 0xffffffffu) {
        shared.set(n.modeParam, 0.0);
        if (n.gainParam != 0xffffffffu) shared.set(n.gainParam, 0.0);
      }
      break;
  }
  if (n.qParam != 0xffffffffu) {
    shared.set(n.qParam, kParamSpecs[n.qParam].def);
  }
}

} // namespace eqs
