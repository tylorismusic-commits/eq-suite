// EQ Suite — Pultec EQP-1A model
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Four parallel passive-style branches summed with the dry path:
//   * low boost  — resonant low shelf at the selected 20/30/60/100 Hz corner
//   * low cut    — low shelf at the same selector, turnover about 7% higher
//                  (this offset is what makes simultaneous boost+cut produce
//                  the classic resonant shelf instead of cancelling)
//   * high boost — peaking bell at 3..16 kHz whose Q and maximum gain follow
//                  the Bandwidth control (sharp gives ~9 dB more than broad)
//   * high cut   — high shelf at the independent 5/10/20 kHz Atten Select
// The input/output transformer is a gentle soft-saturating stage.
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>

#include "dsp/controls.hpp"
#include "dsp/filters.hpp"
#include "dsp/mapping.hpp"

namespace eqs {

class PultecEqp1aModel {
public:
  void prepare(float sr) noexcept {
    sr_ = sr > 0.0f ? sr : 48000.0f;
    xfmrL_.reset();
    xfmrR_.reset();
    reset();
  }

  void reset() noexcept {
    for (int ch = 0; ch < 2; ++ch) {
      lowBoost_[ch].reset();
      lowCut_[ch].reset();
      highBoost_[ch].reset();
      highCut_[ch].reset();
    }
  }

  void setControls(const Controls& c) noexcept {
    const int lf = std::clamp(static_cast<int>(std::lround(c.pultecLowFreq)), 0, 3);
    const int hf = std::clamp(static_cast<int>(std::lround(c.pultecHighFreq)), 0, 6);
    const int cf = std::clamp(static_cast<int>(std::lround(c.pultecHighCutFreq)), 0, 2);
    const float lowFreq = kPultecLowFreq[lf];
    const float highFreq = kPultecHighFreq[hf];
    const float cutFreq = kPultecHighCutFreq[cf];
    const float bw = clamp01(c.pultecBandwidth);
    const float lowBoostDb = pultecLowBoostDb(c.pultecLowBoost);
    const float lowCutDb = -pultecLowCutDb(c.pultecLowCut);
    const float highBoostDb = pultecHighBoostDb(c.pultecHighBoost, bw);
    const float highCutDb = -pultecHighCutDb(c.pultecHighCut);
    // The low cut sits slightly above the boost corner; the shelf Q rises a
    // little with boost, giving the Pultec low-end resonance.
    const float lowBoostQ = 0.66f + 0.14f * (lowBoostDb / 13.5f);
    const float lowCutQ = 0.64f;
    for (int ch = 0; ch < 2; ++ch) {
      lowBoost_[ch].configure(BandFilter::Mode::LowShelf, lowFreq, lowBoostQ,
                              lowBoostDb, sr_);
      lowCut_[ch].configure(BandFilter::Mode::LowShelf, lowFreq * 1.07f,
                            lowCutQ, lowCutDb, sr_);
      highBoost_[ch].configure(BandFilter::Mode::Bell, highFreq,
                               pultecHighQ(bw), highBoostDb, sr_);
      highCut_[ch].configure(BandFilter::Mode::HighShelf, cutFreq, 0.70f,
                             highCutDb, sr_);
    }
  }

  inline void process(float& l, float& r) noexcept {
    auto branch = [](BandFilter& f, float x, float& out) noexcept {
      out = f.process(x) - x;
    };
    float a, b, c, d;
    branch(lowBoost_[0], l, a);
    branch(lowCut_[0], l, b);
    branch(highBoost_[0], l, c);
    branch(highCut_[0], l, d);
    l += a + b + c + d;
    branch(lowBoost_[1], r, a);
    branch(lowCut_[1], r, b);
    branch(highBoost_[1], r, c);
    branch(highCut_[1], r, d);
    r += a + b + c + d;
    // Transformer colouration: subtle asymmetrical saturation, transparent
    // at normal line level and progressively richer on transients.
    l = xfmrL_.process(l, 0.28f, 0.075f);
    r = xfmrR_.process(r, 0.28f, 0.075f);
  }

  int latencySamples() const noexcept { return 0; }

  static float responseDb(const Controls& c, float freq, float /*sr*/) noexcept {
    static constexpr float kTwoPi = 6.28318530718f;
    (void)kTwoPi;
    const int lf = std::clamp(static_cast<int>(std::lround(c.pultecLowFreq)), 0, 3);
    const int hf = std::clamp(static_cast<int>(std::lround(c.pultecHighFreq)), 0, 6);
    const int cf = std::clamp(static_cast<int>(std::lround(c.pultecHighCutFreq)), 0, 2);
    const float bw = clamp01(c.pultecBandwidth);
    const float lowBoostDb = pultecLowBoostDb(c.pultecLowBoost);
    const float lowCutDb = -pultecLowCutDb(c.pultecLowCut);
    const float highBoostDb = pultecHighBoostDb(c.pultecHighBoost, bw);
    const float highCutDb = -pultecHighCutDb(c.pultecHighCut);
    const float lowBoostQ = 0.66f + 0.14f * (lowBoostDb / 13.5f);
    std::complex<float> h(1.0f, 0.0f);
    h += BandFilter::transfer(BandFilter::Mode::LowShelf,
                              kPultecLowFreq[lf], lowBoostQ, lowBoostDb,
                              freq) - 1.0f;
    h += BandFilter::transfer(BandFilter::Mode::LowShelf,
                              kPultecLowFreq[lf] * 1.07f, 0.64f, lowCutDb,
                              freq) - 1.0f;
    h += BandFilter::transfer(BandFilter::Mode::Bell,
                              kPultecHighFreq[hf], pultecHighQ(bw),
                              highBoostDb, freq) - 1.0f;
    h += BandFilter::transfer(BandFilter::Mode::HighShelf,
                              kPultecHighCutFreq[cf], 0.70f, highCutDb,
                              freq) - 1.0f;
    return 20.0f * std::log10(std::max(std::abs(h), 1.0e-6f));
  }

private:
  float sr_ = 48000.0f;
  BandFilter lowBoost_[2], lowCut_[2], highBoost_[2], highCut_[2];
  AsymShaper xfmrL_, xfmrR_;
};

} // namespace eqs
