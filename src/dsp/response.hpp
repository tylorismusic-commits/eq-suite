// EQ Suite — analytic model response
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>

#include "controls.hpp"
#include "models/api550a.hpp"
#include "models/api560.hpp"
#include "models/maag_eq4.hpp"
#include "models/massive_passive.hpp"
#include "models/neve1073.hpp"
#include "models/neve88r.hpp"
#include "models/pultec_eqp1a.hpp"
#include "models/ssl4000g.hpp"

namespace eqs {

inline float modelResponseDb(int model, const Controls& c, float freq,
                             float sampleRate = 48000.0f) noexcept {
  switch (static_cast<Model>(model)) {
    case Model::Api560:
      return Api560Model::responseDb(c, freq, sampleRate);
    case Model::PultecEqp1a:
      return PultecEqp1aModel::responseDb(c, freq, sampleRate);
    case Model::Ssl4000G:
      return Ssl4000GModel::responseDb(c, freq, sampleRate);
    case Model::Neve1073:
      return Neve1073Model::responseDb(c, freq, sampleRate);
    case Model::MaagEq4:
      return MaagEq4Model::responseDb(c, freq, sampleRate);
    case Model::Neve88r:
      return Neve88rModel::responseDb(c, freq, sampleRate);
    case Model::Api550a:
      return Api550aModel::responseDb(c, freq, sampleRate);
    case Model::MassivePassive:
      return MassivePassiveModel::responseDb(c, freq, sampleRate);
    default:
      return 0.0f;
  }
}

// Automatic output compensation: keeps pink/log-spaced programme level
// constant across the audio band.  The returned dB is added to the output
// trim (so a broadband boost produces a negative correction).
inline float autoGainCompDb(const Controls& c,
                            float sampleRate = 48000.0f) noexcept {
  if (!c.autoGain) return 0.0f;
  constexpr int kPoints = 120;
  double power = 0.0;
  for (int i = 0; i < kPoints; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(kPoints - 1);
    const float f = 20.0f * std::pow(1000.0f, t);
    const float db = modelResponseDb(c.model, c, f, sampleRate);
    power += std::pow(10.0, static_cast<double>(db) * 0.1);
  }
  const double avg = power / static_cast<double>(kPoints);
  const double avgDb = 10.0 * std::log10(std::max(avg, 1.0e-12));
  return static_cast<float>(std::clamp(-avgDb, -24.0, 24.0));
}

// Total response including the output trim and auto-gain compensation, in dB.
inline float totalResponseDb(const Controls& c, float freq,
                             float sampleRate = 48000.0f) noexcept {
  return modelResponseDb(c.model, c, freq, sampleRate) +
         outputTrimDb(c.output) + autoGainCompDb(c, sampleRate);
}

// Fills 96 log-spaced points (20 Hz .. 20 kHz) for the Suite peer curve.
inline void fillPeerCurve(const Controls& c, float* out, int count,
                          float sampleRate = 48000.0f) noexcept {
  if (!out || count <= 1) return;
  for (int i = 0; i < count; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(count - 1);
    const float f = 20.0f * std::pow(1000.0f, t);
    out[i] = totalResponseDb(c, f, sampleRate);
  }
}

} // namespace eqs
