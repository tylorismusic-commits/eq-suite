// EQ Suite — engine.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Hosts every EQ model behind a shared oversampled path.  Off keeps zero
// latency; 2x reports 30 samples and 4x 45, matching the Suite oversamplers.
// Model changes crossfade over 10 ms so switching tabs does not click.
#pragma once

#include <algorithm>
#include <cmath>

#include "common.hpp"
#include "controls.hpp"
#include "mapping.hpp"
#include "response.hpp"
#include "models/api550a.hpp"
#include "models/api560.hpp"
#include "models/maag_eq4.hpp"
#include "models/massive_passive.hpp"
#include "models/neve1073.hpp"
#include "models/neve88r.hpp"
#include "models/pultec_eqp1a.hpp"
#include "models/ssl4000g.hpp"

namespace eqs {

class Engine {
public:
  static int factorForMode(float mode) noexcept {
    const int m = std::clamp(static_cast<int>(std::lround(mode)), 0, 2);
    return m == 0 ? 1 : (m == 1 ? 2 : 4);
  }

  void prepare(float sampleRate, float oversampleMode = -1.0f) noexcept {
    baseRate_ = sampleRate > 0.0f ? sampleRate : 48000.0f;
    if (oversampleMode >= 0.0f) controls_.oversample = oversampleMode;
    configureRate(factorForMode(controls_.oversample));
  }

  void setDeferOversample(bool defer) noexcept { deferOversample_ = defer; }

  void setControls(const Controls& c) noexcept {
    const int requested = factorForMode(c.oversample);
    if (!deferOversample_ && requested != factor_) {
      configureRate(requested);
    }
    const int next =
        std::clamp(c.model, 0, static_cast<int>(Model::Count) - 1);
    if (active_ < 0) {
      active_ = next;
      previous_ = next;
      fade_ = 1.0f;
      resetModel(active_);
    } else if (next != active_) {
      previous_ = active_;
      active_ = next;
      resetModel(active_);
      fade_ = 0.0f;
    }
    controls_ = c;
    controls_.model = next;
    autoTrimDb_ = autoGainCompDb(controls_, baseRate_);
    applyControls(active_, controls_);
    if (fade_ < 1.0f) {
      applyControls(previous_, controls_);
    }
    mixSmooth_.setTarget(clampf(c.mix, 0.0f, 1.0f));
    enableSmooth_.setTarget(c.enabled ? 1.0f : 0.0f);
    if (!primed_) {
      primed_ = true;
      mixSmooth_.snap();
      enableSmooth_.snap();
    }
  }

  int latencySamples() const noexcept { return os_.latencySamples(); }

  // Processes interleaved-by-channel stereo buffers in place.
  void process(float* left, float* right, int frames, Meters& meters) noexcept {
    if (frames <= 0) return;
    float inPeakL = 0.0f, inPeakR = 0.0f;
    for (int i = 0; i < frames; ++i) {
      if (!std::isfinite(left[i])) left[i] = 0.0f;
      if (!std::isfinite(right[i])) right[i] = 0.0f;
      left[i] = std::min(std::max(left[i], -32.0f), 32.0f);
      right[i] = std::min(std::max(right[i], -32.0f), 32.0f);
      inPeakL = std::max(inPeakL, std::fabs(left[i]));
      inPeakR = std::max(inPeakR, std::fabs(right[i]));
    }
    if (factor_ == 1) {
      processBlock(left, right, frames);
    } else {
      for (int start = 0; start < frames;
           start += Oversampler::kMaxBaseFrames) {
        const int n = std::min(Oversampler::kMaxBaseFrames, frames - start);
        os_.up(left + start, right + start, n, osL_, osR_);
        processBlock(osL_, osR_, n * factor_);
        os_.down(osL_, osR_, n, left + start, right + start);
      }
    }
    float outPeakL = 0.0f, outPeakR = 0.0f;
    for (int i = 0; i < frames; ++i) {
      outPeakL = std::max(outPeakL, std::fabs(left[i]));
      outPeakR = std::max(outPeakR, std::fabs(right[i]));
    }
    meters.inPeakLDb = gainToDb(inPeakL);
    meters.inPeakRDb = gainToDb(inPeakR);
    meters.outPeakLDb = gainToDb(outPeakL);
    meters.outPeakRDb = gainToDb(outPeakR);
    meters.outPeakDb = std::max(meters.outPeakLDb, meters.outPeakRDb);
  }

  void reset() noexcept {
    resetModel(0);
    resetModel(1);
    resetModel(2);
    resetModel(3);
    resetModel(4);
    resetModel(5);
    resetModel(6);
    resetModel(7);
    os_.reset();
    fade_ = 1.0f;
    previous_ = active_;
  }

private:
  void configureRate(int factor) noexcept {
    factor_ = factor;
    osRate_ = baseRate_ * static_cast<float>(factor_);
    api560_.prepare(osRate_);
    pultec_.prepare(osRate_);
    ssl_.prepare(osRate_);
    n1073_.prepare(osRate_);
    maag_.prepare(osRate_);
    n88r_.prepare(osRate_);
    api550a_.prepare(osRate_);
    massive_.prepare(osRate_);
    mixSmooth_.setTime(10.0f, osRate_);
    enableSmooth_.setTime(10.0f, osRate_);
    mixSmooth_.reset(1.0f);
    enableSmooth_.reset(1.0f);
    fadeStep_ = 1.0f / std::max(1.0f, 0.010f * osRate_);
    os_.prepare(factor_);
    fade_ = 1.0f;
    active_ = -1;
    previous_ = -1;
    primed_ = false;
  }

  void processModel(int index, float& l, float& r) noexcept {
    switch (static_cast<Model>(index)) {
      case Model::Api560: api560_.process(l, r); break;
      case Model::PultecEqp1a: pultec_.process(l, r); break;
      case Model::Ssl4000G: ssl_.process(l, r); break;
      case Model::Neve1073: n1073_.process(l, r); break;
      case Model::MaagEq4: maag_.process(l, r); break;
      case Model::Neve88r: n88r_.process(l, r); break;
      case Model::Api550a: api550a_.process(l, r); break;
      case Model::MassivePassive: massive_.process(l, r); break;
      default: break;
    }
  }

  void applyControls(int index, const Controls& c) noexcept {
    switch (static_cast<Model>(index)) {
      case Model::Api560: api560_.setControls(c); break;
      case Model::PultecEqp1a: pultec_.setControls(c); break;
      case Model::Ssl4000G: ssl_.setControls(c); break;
      case Model::Neve1073: n1073_.setControls(c); break;
      case Model::MaagEq4: maag_.setControls(c); break;
      case Model::Neve88r: n88r_.setControls(c); break;
      case Model::Api550a: api550a_.setControls(c); break;
      case Model::MassivePassive: massive_.setControls(c); break;
      default: break;
    }
  }

  void resetModel(int index) noexcept {
    switch (static_cast<Model>(index)) {
      case Model::Api560: api560_.reset(); break;
      case Model::PultecEqp1a: pultec_.reset(); break;
      case Model::Ssl4000G: ssl_.reset(); break;
      case Model::Neve1073: n1073_.reset(); break;
      case Model::MaagEq4: maag_.reset(); break;
      case Model::Neve88r: n88r_.reset(); break;
      case Model::Api550a: api550a_.reset(); break;
      case Model::MassivePassive: massive_.reset(); break;
      default: break;
    }
  }

  void processBlock(float* left, float* right, int frames) noexcept {
    const float trim =
        dbGain(outputTrimDb(controls_.output) + autoTrimDb_);
    const int prev = previous_;
    if (fade_ < 1.0f && prev >= 0 && prev != active_) {
      for (int i = 0; i < frames; ++i) {
        const float dryL = left[i];
        const float dryR = right[i];
        float oldL = dryL, oldR = dryR;
        processModel(prev, oldL, oldR);
        float newL = dryL, newR = dryR;
        processModel(active_, newL, newR);
        const float f = fade_;
        const float wetL = oldL + (newL - oldL) * f;
        const float wetR = oldR + (newR - oldR) * f;
        const float mix = mixSmooth_.next();
        const float en = enableSmooth_.next();
        const float wetGain = trim;
        const float a = mix * en;
        left[i] = dryL + (wetL * wetGain - dryL) * a;
        right[i] = dryR + (wetR * wetGain - dryR) * a;
        fade_ = std::min(1.0f, fade_ + fadeStep_);
      }
      if (fade_ >= 1.0f) previous_ = active_;
      return;
    }
    for (int i = 0; i < frames; ++i) {
      const float dryL = left[i];
      const float dryR = right[i];
      float wetL = dryL, wetR = dryR;
      processModel(active_, wetL, wetR);
      const float mix = mixSmooth_.next();
      const float en = enableSmooth_.next();
      const float a = mix * en;
      left[i] = dryL + (wetL * trim - dryL) * a;
      right[i] = dryR + (wetR * trim - dryR) * a;
    }
    previous_ = active_;
  }

  float baseRate_ = 48000.0f;
  float osRate_ = 48000.0f;
  int factor_ = 1;
  bool deferOversample_ = false;
  bool primed_ = false;
  float autoTrimDb_ = 0.0f;
  Controls controls_;
  Oversampler os_;
  float osL_[Oversampler::kMaxBaseFrames * 4] = {};
  float osR_[Oversampler::kMaxBaseFrames * 4] = {};
  int active_ = -1;
  int previous_ = -1;
  float fade_ = 1.0f;
  float fadeStep_ = 0.001f;
  hdsp::Smoothed mixSmooth_;
  hdsp::Smoothed enableSmooth_;

  Api560Model api560_;
  PultecEqp1aModel pultec_;
  Ssl4000GModel ssl_;
  Neve1073Model n1073_;
  MaagEq4Model maag_;
  Neve88rModel n88r_;
  Api550aModel api550a_;
  MassivePassiveModel massive_;
};

} // namespace eqs
