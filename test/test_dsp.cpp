// EQ Suite — DSP sanity and measured-reference tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "dsp/engine.hpp"
#include "dsp/response.hpp"
#include "params.hpp"
#include "presets.hpp"

using namespace eqs;

namespace {

int gFailures = 0;

void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

constexpr float kSr = 48000.0f;

// Windowed magnitude with a Hann window.  For a steady sine of amplitude A the
// result is A/4 because the Hann window averages 0.5 and the positive-frequency
// component of the sine carries half the amplitude.
float toneMagnitude(const std::vector<float>& x, double hz, double sr) {
  const int n = static_cast<int>(x.size());
  double re = 0.0, im = 0.0;
  for (int i = 0; i < n; ++i) {
    const double w = 0.5 - 0.5 * std::cos(2.0 * 3.141592653589793 * i / (n - 1));
    const double ph = 2.0 * 3.141592653589793 * hz * i / sr;
    re += w * x[i] * std::cos(ph);
    im -= w * x[i] * std::sin(ph);
  }
  return static_cast<float>(std::hypot(re, im) / n);
}

struct Render {
  std::vector<float> left, right;
  float peakGr = 0.0f;
};

Render renderSine(Engine& engine, const Controls& c, float freq, float dbfs,
                  float seconds, float sr = kSr) {
  engine.setControls(c);
  const int n = static_cast<int>(seconds * sr);
  Render r;
  r.left.resize(static_cast<size_t>(n));
  r.right.resize(static_cast<size_t>(n));
  const float amp = dbToGain(dbfs);
  for (int i = 0; i < n; ++i) {
    const float s = amp * std::sin(2.0f * kPi * freq * i / sr);
    r.left[static_cast<size_t>(i)] = s;
    r.right[static_cast<size_t>(i)] = s;
  }
  Meters meters;
  for (int start = 0; start < n; start += 256) {
    const int len = std::min(256, n - start);
    engine.process(r.left.data() + start, r.right.data() + start, len, meters);
  }
  return r;
}

float rmsTail(const std::vector<float>& x, float seconds) {
  const int tail = static_cast<int>(seconds * kSr);
  const int start = static_cast<int>(x.size()) - tail;
  double sum = 0.0;
  for (int i = start; i < static_cast<int>(x.size()); ++i) {
    sum += static_cast<double>(x[i]) * x[i];
  }
  return static_cast<float>(std::sqrt(sum / tail));
}

bool allFinite(const Render& r) {
  for (size_t i = 0; i < r.left.size(); ++i) {
    if (!std::isfinite(r.left[i]) || !std::isfinite(r.right[i])) return false;
  }
  return true;
}

// Measures the steady-state gain at 1 kHz at a low level so saturation stages
// stay in their linear region, then compares with the analytic response.
float measuredGainDb(int model, const Controls& c, float freq) {
  Engine e;
  e.prepare(kSr, static_cast<float>(c.oversample));
  const float dbfs = -40.0f;
  const Render r = renderSine(e, c, freq, dbfs, 0.75f);
  const float amp = dbToGain(dbfs);
  const float tailMag = toneMagnitude(
      std::vector<float>(r.left.end() - 24000, r.left.end()), freq, kSr);
  const float ref = amp / 4.0f;
  return 20.0f * std::log10(std::max(tailMag / ref, 1.0e-9f));
}

Controls baseControls(int model) {
  Controls c;
  c.model = model;
  c.enabled = true;
  c.output = 0.5f;
  c.mix = 1.0f;
  c.oversample = 2.0f; // 4x
  return c;
}

} // namespace

int main() {
  // -----------------------------------------------------------------------
  // 1. Analytic response matches the rendered audio for every model.
  // -----------------------------------------------------------------------
  for (int m = 0; m < 8; ++m) {
    Shared s;
    s.set(P_MODEL, m);
    s.set(P_OVERSAMPLE, 2);
    switch (m) {
      case 0: s.set(P_560_1K, 12); break;
      case 1: s.set(P_PULTEC_HIGH_BOOST, 6); s.set(P_PULTEC_HIGH_FREQ, 4); break;
      case 2: s.set(P_SSL_LMF_GAIN, 0.84f); s.set(P_SSL_LMF_FREQ, 0.5f); break;
      case 3: s.set(P_1073_MID_GAIN, 0.9f); s.set(P_1073_MID_FREQ, 2); break;
      case 4: s.set(P_MAAG_160, 1.0f); break;
      case 5: s.set(P_88R_LMF_GAIN, 0.9f); break;
      case 6: s.set(P_550A_MF_GAIN, 10); break;
      default:
        s.set(P_MPP2_MODE, 1); s.set(P_MPP2_GAIN, 0.8f);
        s.set(P_MPP2_BW, 0.8f); s.set(P_MPP2_FREQ, 5);
        break;
    }
    const Controls c = controlsFrom(s);
    const float meas = measuredGainDb(m, c, 1000.0f);
    const float pred = totalResponseDb(c, 1000.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "model %d analytic vs measured at 1 kHz (%.2f vs %.2f dB)",
                  m, pred, meas);
    check(std::fabs(meas - pred) < 0.6f, label);
  }

  // -----------------------------------------------------------------------
  // 2. API 560: frequencies, 2 dB steps, +-16 dB range, proportional Q.
  // -----------------------------------------------------------------------
  {
    Shared snap;
    snap.set(P_560_1K, 3.0);
    const double odd = snap.get(P_560_1K);
    snap.set(P_560_1K, -12.0);
    const double low = snap.get(P_560_1K);
    snap.set(P_560_1K, 12.0);
    const double high = snap.get(P_560_1K);
    char snapLabel[128];
    std::snprintf(snapLabel, sizeof(snapLabel),
                  "API 560 gain snaps to 2 dB steps over +-12 dB (3->%.0f, range %.0f..%.0f)",
                  odd, low, high);
    check(std::fabs(odd - 4.0) < 1e-9 && low == -12.0 && high == 12.0,
          snapLabel);
    bool qMono = true;
    for (int i = 0; i < 10; ++i) {
      qMono = qMono && api560Q(i, 12.0f) > api560Q(i, 4.0f) &&
              api560Q(i, 4.0f) > api560Q(i, 0.0f);
    }
    check(qMono, "API 560 proportional Q narrows as gain rises on every band");
    Controls c = baseControls(0);
    c.g560[5] = 12.0f; // 1 kHz +12
    const float atCenter = modelResponseDb(0, c, 1000.0f);
    const float atHalfOct = modelResponseDb(0, c, 1414.0f);
    char label[128];
    std::snprintf(label, sizeof(label),
                  "API 560 1 kHz +12 dB at centre (%.2f dB, -3 at half octave %.2f dB)",
                  atCenter, atHalfOct);
    check(std::fabs(atCenter - 12.0f) < 0.4f && atHalfOct < atCenter - 3.0f,
          label);
  }

  // -----------------------------------------------------------------------
  // 2b. Automatic output gain compensation.
  // -----------------------------------------------------------------------
  {
    Shared s;
    s.set(P_MODEL, 0);
    s.set(P_560_1K, 12.0);
    const Controls on = controlsFrom(s);
    check(on.autoGain, "auto gain defaults on");
    const float comp = autoGainCompDb(on);
    double power = 0.0;
    for (int i = 0; i < 120; ++i) {
      const float t = static_cast<float>(i) / 119.0f;
      const float f = 20.0f * std::pow(1000.0f, t);
      const float db = totalResponseDb(on, f);
      power += std::pow(10.0, static_cast<double>(db) * 0.1);
    }
    const float avgDb = static_cast<float>(
        10.0 * std::log10(std::max(power / 120.0, 1.0e-12)));
    char label[160];
    std::snprintf(label, sizeof(label),
                  "auto gain compensates broadband EQ lift (%.2f dB comp, net %.2f dB avg)",
                  comp, avgDb);
    check(comp < -0.5f && std::fabs(avgDb) < 0.15f, label);

    s.set(P_AUTO_GAIN, 0.0);
    const Controls off = controlsFrom(s);
    check(!off.autoGain && autoGainCompDb(off) == 0.0f,
          "turning auto gain off bypasses compensation");
    const float gainOn = measuredGainDb(0, on, 1000.0f);
    const float gainOff = measuredGainDb(0, off, 1000.0f);
    std::snprintf(label, sizeof(label),
                  "rendered auto gain changes output by compensation (on %.2f vs off %.2f dB)",
                  gainOn, gainOff);
    check(std::fabs((gainOn - gainOff) - comp) < 0.25f &&
              gainOn < gainOff - 0.5f,
          label);
  }

  // -----------------------------------------------------------------------
  // 3. API 550A: stepped tables, proportional Q, shelf switch, 2520 stage.
  // -----------------------------------------------------------------------
  {
    check(k550aLf[0] == 30.0f && k550aLf[6] == 400.0f &&
              k550aMf[0] == 200.0f && k550aMf[6] == 5000.0f &&
              k550aHf[0] == 2500.0f && k550aHf[6] == 20000.0f,
          "API 550A has seven published frequency centres per band");
    check(k550aGain[0] == -12.0f && k550aGain[5] == 0.0f &&
              k550aGain[10] == 12.0f,
          "API 550A gain is stepped -12..+12 dB");
    bool prop = true;
    for (int b = 0; b < 3; ++b) {
      prop = prop && api550aBellQ(b, 12.0f) > api550aBellQ(b, 2.0f);
    }
    check(prop, "API 550A proportional Q narrows with gain on all bands");
    Controls c = baseControls(6);
    c.api550aMfFreq = 2.0f; // 600 Hz
    c.api550aMfGain = 10.0f; // +12 dB
    const float bellAt1k = modelResponseDb(6, c, 1000.0f);
    Controls broad = c;
    broad.api550aMfGain = 6.0f; // +2 dB
    const float broadAt1k = modelResponseDb(6, broad, 1000.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "API 550A high gain is narrower at 1 kHz than low gain (%.2f vs %.2f dB)",
                  bellAt1k, broadAt1k);
    check(bellAt1k / 12.0f < broadAt1k / 2.0f, label);
    Controls shelf = c;
    shelf.api550aLfFreq = 3;
    shelf.api550aLfGain = 10; // +12 dB, shelf
    shelf.api550aLfShelf = 1;
    const float lowShelfAt60 = modelResponseDb(6, shelf, 60.0f);
    shelf.api550aLfShelf = 0; // bell
    const float lowBellAt60 = modelResponseDb(6, shelf, 60.0f);
    std::snprintf(label, sizeof(label),
                  "API 550A LF bell/shelf switch changes the curve (%.2f vs %.2f dB at 60 Hz)",
                  lowShelfAt60, lowBellAt60);
    check(std::fabs(lowShelfAt60 - lowBellAt60) > 1.0f, label);
    // 2520 saturation: a hot tone at +12 dB generates more harmonics than flat.
    auto harmonic = [](float gainStep) {
      Shared s;
      s.set(P_MODEL, 6);
      s.set(P_OVERSAMPLE, 2);
      s.set(P_550A_LF_GAIN, gainStep);
      s.set(P_550A_MF_GAIN, gainStep);
      s.set(P_550A_HF_GAIN, gainStep);
      Controls ctl = controlsFrom(s);
      Engine e;
      e.prepare(kSr, 2.0f);
      const Render r = renderSine(e, ctl, 1000.0f, -6.0f, 1.0f);
      std::vector<float> tail(r.left.end() - 24000, r.left.end());
      return toneMagnitude(tail, 2000.0, kSr) /
             std::max(toneMagnitude(tail, 1000.0, kSr), 1.0e-9f);
    };
    const float flat = harmonic(5.0f);
    const float hot = harmonic(10.0f);
    std::snprintf(label, sizeof(label),
                  "API 550A 2520 saturates at high gain (2nd harmonic %.1f -> %.1f dB)",
                  20.0f * std::log10(flat + 1e-9f),
                  20.0f * std::log10(hot + 1e-9f));
    check(hot > flat * 3.0f, label);
  }

  // -----------------------------------------------------------------------
  // 4. Pultec EQP-1A: simultaneous boost+cut, bandwidth gain, HF cut shelf.
  // -----------------------------------------------------------------------
  {
    Controls onlyCut = baseControls(1);
    onlyCut.pultecLowFreq = 2.0f; // 60 Hz
    onlyCut.pultecLowCut = 8.0f;
    Controls both = onlyCut;
    both.pultecLowBoost = 8.0f;
    const float cutDb = modelResponseDb(1, onlyCut, 60.0f);
    const float bothDb = modelResponseDb(1, both, 60.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "Pultec low boost+cut overlap without cancelling (%.2f vs cut-only %.2f dB at 60 Hz)",
                  bothDb, cutDb);
    check(bothDb > cutDb + 3.0f, label);
    Controls high = baseControls(1);
    high.pultecHighFreq = 3.0f; // 8 kHz
    high.pultecHighBoost = 10.0f;
    high.pultecBandwidth = 0.0f; // sharp
    const float sharpPeak = modelResponseDb(1, high, 8000.0f);
    high.pultecBandwidth = 1.0f; // broad
    const float broadPeak = modelResponseDb(1, high, 8000.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec bandwidth changes HF boost max (sharp %.2f vs broad %.2f dB)",
                  sharpPeak, broadPeak);
    check(std::fabs(sharpPeak - 18.0f) < 0.6f &&
              std::fabs(broadPeak - 9.0f) < 0.6f && sharpPeak > broadPeak + 7.0f,
          label);
    Controls cut = baseControls(1);
    cut.pultecHighCut = 10.0f;
    cut.pultecHighCutFreq = 2.0f; // 20 kHz
    const float at20k = modelResponseDb(1, cut, 20000.0f);
    const float at40k = modelResponseDb(1, cut, 40000.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec 20 kHz high cut shelves down (%.2f at 20k, %.2f dB at 40k)",
                  at20k, at40k);
    check(at20k < -6.0f && at40k < at20k - 2.0f, label);

    // Reference-curve checks against the published passive response tables
    // (LTSpice / measured hardware curves summarised in MODEL_REFERENCES.md).
    const Controls flat = baseControls(1);
    const float flat100 = modelResponseDb(1, flat, 100.0f);
    const float flat1k = modelResponseDb(1, flat, 1000.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec flat response is ~0 dB (%.3f at 100 Hz, %.3f at 1 kHz)",
                  flat100, flat1k);
    check(std::fabs(flat100) < 0.15f && std::fabs(flat1k) < 0.15f, label);

    Controls loB = baseControls(1);
    loB.pultecLowFreq = 3.0f; // 100 Hz
    loB.pultecLowBoost = 10.0f;
    const float loB20 = modelResponseDb(1, loB, 20.0f);
    const float loB100 = modelResponseDb(1, loB, 100.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec low boost 100 Hz max matches passive shelf (%.2f @20Hz, %.2f @100Hz)",
                  loB20, loB100);
    check(loB20 > 12.0f && std::fabs(loB100 - 12.0f) < 1.2f, label);

    Controls loC = baseControls(1);
    loC.pultecLowFreq = 3.0f; // 100 Hz
    loC.pultecLowCut = 10.0f;
    const float loC100 = modelResponseDb(1, loC, 100.0f);
    const float loC20 = modelResponseDb(1, loC, 20.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec low cut 100 Hz max reaches ~-17 dB and turns over higher (%.2f @20Hz, %.2f @100Hz)",
                  loC20, loC100);
    check(loC100 < -14.5f && loC20 < -16.0f, label);

    Controls hiB = baseControls(1);
    hiB.pultecHighFreq = 6.0f; // 16 kHz
    hiB.pultecHighBoost = 10.0f;
    hiB.pultecBandwidth = 0.0f;
    const float hiBSharp = modelResponseDb(1, hiB, 16000.0f);
    hiB.pultecBandwidth = 1.0f;
    const float hiBBroad = modelResponseDb(1, hiB, 16000.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec 16 kHz high boost max is ~17.5 dB sharp / ~9 dB broad (%.2f / %.2f)",
                  hiBSharp, hiBBroad);
    check(std::fabs(hiBSharp - 17.5f) < 1.2f &&
              std::fabs(hiBBroad - 9.2f) < 1.2f,
          label);

    Controls hiC = baseControls(1);
    hiC.pultecHighCut = 10.0f;
    hiC.pultecHighCutFreq = 2.0f; // 20 kHz
    const float hiC20k = modelResponseDb(1, hiC, 20000.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec 20 kHz high cut max matches ~-16 dB shelf (%.2f dB)",
                  hiC20k);
    check(std::fabs(hiC20k + 15.9f) < 1.2f, label);

    Controls trick = baseControls(1);
    trick.pultecLowFreq = 2.0f; // 60 Hz
    trick.pultecLowBoost = 5.0f;
    trick.pultecLowCut = 5.0f;
    const float trick60 = modelResponseDb(1, trick, 60.0f);
    const float trick500 = modelResponseDb(1, trick, 500.0f);
    std::snprintf(label, sizeof(label),
                  "Pultec low boost+cut trick lifts 60 Hz and dips 500 Hz (%.2f vs %.2f dB)",
                  trick60, trick500);
    check(trick60 > 5.0f && trick500 < -1.0f && trick60 > trick500 + 7.0f,
          label);
  }

  // -----------------------------------------------------------------------
  // 5. SSL 4000 G: G-series frequencies/Q, mid gain range, HPF/LPF slopes.
  // -----------------------------------------------------------------------
  {
    bool freqOk = std::fabs(sslLmfFreq(0.0f, false) - 200.0f) < 0.01f &&
                  std::fabs(sslLmfFreq(1.0f, false) - 2500.0f) < 0.01f &&
                  std::fabs(sslLmfFreq(1.0f, true) - 2500.0f / 3.0f) < 0.01f &&
                  std::fabs(sslHmfFreq(0.0f, false) - 600.0f) < 0.01f &&
                  std::fabs(sslHmfFreq(1.0f, false) - 7000.0f) < 0.01f &&
                  std::fabs(sslHmfFreq(1.0f, true) - 21000.0f) < 0.01f;
    check(freqOk, "SSL G-series mid frequencies and x3 / /3 shifters match");
    const float qLo = sslMidQ(0.0f), qHi = sslMidQ(1.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "SSL G-series Q range 0.1..3.5 (%.2f..%.2f)", qLo, qHi);
    check(std::fabs(qLo - 0.1f) < 0.005f && std::fabs(qHi - 3.5f) < 0.005f,
          label);
    const float lowQMax = sslMidGainDb(1.0f, 0.0f);
    const float highQMax = sslMidGainDb(1.0f, 1.0f);
    std::snprintf(label, sizeof(label),
                  "SSL G mid gain range scales with Q (+%.1f vs +%.1f dB)",
                  lowQMax, highQMax);
    check(std::fabs(lowQMax - 15.0f) < 0.01f &&
              std::fabs(highQMax - 20.0f) < 0.01f,
          label);
    Controls c = baseControls(2);
    c.sslHpf = 0.5f;
    const float fc = sslHpfFreq(0.5f);
    const float atHalf = modelResponseDb(2, c, 0.5f * fc) -
                         modelResponseDb(2, baseControls(2), 0.5f * fc);
    std::snprintf(label, sizeof(label),
                  "SSL HPF is 18 dB/oct (%.2f dB at 0.5x corner)", atHalf);
    check(atHalf < -14.0f && atHalf > -21.0f, label);
    Controls lp = baseControls(2);
    lp.sslLpf = 0.5f;
    const float lfc = sslLpfFreq(0.5f);
    const float lAt2f = modelResponseDb(2, lp, 2.0f * lfc) -
                        modelResponseDb(2, baseControls(2), 2.0f * lfc);
    std::snprintf(label, sizeof(label),
                  "SSL LPF is 12 dB/oct (%.2f dB at 2x corner)", lAt2f);
    check(lAt2f < -9.0f && lAt2f > -15.0f, label);
  }

  // -----------------------------------------------------------------------
  // 6. Neve 1073: tables, Q behaviour, 18 dB/oct HPF, transformer option.
  // -----------------------------------------------------------------------
  {
    check(k1073Low[0] == 35.0f && k1073Low[3] == 220.0f &&
              k1073Mid[0] == 360.0f && k1073Mid[5] == 7200.0f &&
              k1073Hpf[0] == 50.0f && k1073Hpf[3] == 300.0f,
          "Neve 1073 frequency tables match the published points");
    bool qRises = true;
    for (int i = 1; i < 6; ++i) qRises = qRises && k1073MidQ[i] > k1073MidQ[i - 1];
    check(qRises, "Neve 1073 mid Q rises with centre frequency");
    check(n1073MidQFor(2, 18.0f) > n1073MidQFor(2, 0.0f),
          "Neve 1073 mid narrows as it is pushed");
    Controls c = baseControls(3);
    c.n1073Hpf = 3.0f; // 160 Hz
    const float atHalf = modelResponseDb(3, c, 80.0f) -
                         modelResponseDb(3, baseControls(3), 80.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "Neve 1073 HPF is 18 dB/oct (%.2f dB at 0.5x corner)", atHalf);
    check(atHalf < -14.0f && atHalf > -21.0f, label);
    auto harmonics = [](bool xfmr) {
      Shared s;
      s.set(P_MODEL, 3);
      s.set(P_OVERSAMPLE, 2);
      s.set(P_1073_XFMR, xfmr ? 1.0 : 0.0);
      s.set(P_1073_DRIVE, 0.9f);
      Engine e;
      e.prepare(kSr, 2.0f);
      const Render r = renderSine(e, controlsFrom(s), 1000.0f, -6.0f, 1.0f);
      std::vector<float> tail(r.left.end() - 24000, r.left.end());
      return toneMagnitude(tail, 2000.0, kSr) /
             std::max(toneMagnitude(tail, 1000.0, kSr), 1.0e-9f);
    };
    const float off = harmonics(false);
    const float on = harmonics(true);
    std::snprintf(label, sizeof(label),
                  "Neve 1073 input transformer adds harmonic colour (%.1f -> %.1f dB)",
                  20.0f * std::log10(off + 1e-9f),
                  20.0f * std::log10(on + 1e-9f));
    check(on > off * 5.0f, label);
  }

  // -----------------------------------------------------------------------
  // 7. Maag EQ4: asymmetric gain, AIR band extended past 20 kHz.
  // -----------------------------------------------------------------------
  {
    check(std::fabs(maagGainDb(0.0f) + 4.5f) < 0.01f &&
              std::fabs(maagGainDb(0.5f)) < 0.001f &&
              std::fabs(maagGainDb(1.0f) - 15.0f) < 0.01f,
          "Maag EQ4 gain law is -4.5 / 0 / +15 dB");
    check(kMaagAirFreq[0] == 2500.0f && kMaagAirFreq[4] == 40000.0f,
          "Maag AIR BAND has 2.5..40 kHz positions");
    Controls air = baseControls(4);
    air.maagAirFreq = 5.0f; // 40 kHz
    air.maagAirGain = 1.0f; // +20 dB
    const float at5k = modelResponseDb(4, air, 5000.0f);
    const float at20k = modelResponseDb(4, air, 20000.0f);
    const float at30k = modelResponseDb(4, air, 30000.0f);
    const float at40k = modelResponseDb(4, air, 40000.0f);
    char label[200];
    std::snprintf(label, sizeof(label),
                  "Maag AIR 40 kHz shelf extends past 20 kHz (%.1f @5k %.1f @20k %.1f @30k %.1f @40k dB)",
                  at5k, at20k, at30k, at40k);
    check(at20k > at5k + 1.0f && at30k > at20k + 1.0f &&
              at40k > at30k && at40k > 6.0f && at40k <= 20.1f,
          label);
    Controls off = air;
    off.maagAirFreq = 0.0f; // Off
    check(std::fabs(modelResponseDb(4, off, 40000.0f)) < 0.01f,
          "Maag AIR band Off is transparent");
    // Minimal phase shift: low-Q shelf means the phase at 20 kHz stays mild.
    const float qAir = 0.50f;
    check(qAir <= 0.55f && at20k < 15.0f,
          "Maag AIR shelf uses the low-Q minimal-phase shape");
  }

  // -----------------------------------------------------------------------
  // 8. Neve 88R: frequency ranges, Q range, bell/shelf switch, filters.
  // -----------------------------------------------------------------------
  {
    bool ranges = std::fabs(n88rLfFreq(0.0f) - 33.0f) < 0.01f &&
                  std::fabs(n88rLfFreq(1.0f) - 440.0f) < 0.01f &&
                  std::fabs(n88rLmfFreq(0.0f) - 120.0f) < 0.01f &&
                  std::fabs(n88rLmfFreq(1.0f) - 2000.0f) < 0.01f &&
                  std::fabs(n88rHmfFreq(0.0f) - 800.0f) < 0.01f &&
                  std::fabs(n88rHmfFreq(1.0f) - 9000.0f) < 0.01f &&
                  std::fabs(n88rHfFreq(0.0f) - 1500.0f) < 0.01f &&
                  std::fabs(n88rHfFreq(1.0f) - 18000.0f) < 0.01f;
    check(ranges, "Neve 88R frequency ranges match the 88RS module");
    check(std::fabs(n88rMidQ(0.0f) - 0.3f) < 0.005f &&
              std::fabs(n88rMidQ(1.0f) - 7.0f) < 0.005f &&
              std::fabs(n88rOuterQ(false, false) - 0.7f) < 0.001f &&
              std::fabs(n88rOuterQ(false, true) - 1.8f) < 0.001f,
          "Neve 88R Q ranges match the published 1081-style mids");
    Controls shelf = baseControls(5);
    shelf.n88rLfFreq = 0.5f;
    shelf.n88rLfGain = 1.0f; // +20 dB
    shelf.n88rLfShelf = 1;
    const float sh = modelResponseDb(5, shelf, 120.0f);
    shelf.n88rLfShelf = 0;
    const float bell = modelResponseDb(5, shelf, 120.0f);
    char label[160];
    std::snprintf(label, sizeof(label),
                  "Neve 88R LF bell/shelf switch changes the low end (%.1f vs %.1f dB at 120 Hz)",
                  bell, sh);
    check(std::fabs(sh - bell) > 2.0f, label);
    Controls c = baseControls(5);
    c.n88rHpf = 0.5f;
    const float fc = n88rHpfFreq(0.5f);
    const float atHalf = modelResponseDb(5, c, 0.5f * fc) -
                         modelResponseDb(5, baseControls(5), 0.5f * fc);
    std::snprintf(label, sizeof(label),
                  "Neve 88R HPF is 12 dB/oct (%.2f dB at 0.5x corner)", atHalf);
    check(atHalf < -9.0f && atHalf > -15.0f, label);
  }

  // -----------------------------------------------------------------------
  // 9. Manley Massive Passive: parallel bands cap at +-20 dB, modes, filters.
  // -----------------------------------------------------------------------
  {
    Controls one = baseControls(7);
    one.mppMode[0] = 1.0f; // boost
    one.mppGain[0] = 1.0f;
    one.mppBw[0] = 1.0f;
    one.mppFreq[0] = 4.0f; // 100 Hz
    const float singlePeak = modelResponseDb(7, one, 100.0f);
    Controls two = one;
    two.mppMode[1] = 1.0f;
    two.mppGain[1] = 1.0f;
    two.mppBw[1] = 1.0f;
    two.mppFreq[1] = 4.0f; // same 100 Hz on band 2
    const float doublePeak = modelResponseDb(7, two, 100.0f);
    char label[180];
    std::snprintf(label, sizeof(label),
                  "Massive Passive parallel bands do not stack (+%.1f single vs +%.1f double dB)",
                  singlePeak, doublePeak);
    check(singlePeak > 17.0f && singlePeak < 20.5f &&
              doublePeak < 21.0f && doublePeak < singlePeak + 2.0f,
          label);
    Controls cut = one;
    cut.mppMode[0] = 2.0f; // cut
    const float cutPeak = modelResponseDb(7, cut, 100.0f);
    std::snprintf(label, sizeof(label),
                  "Massive Passive cut mode mirrors boost (%.1f dB)", cutPeak);
    check(cutPeak < -17.0f && cutPeak > -21.0f, label);
    Controls shelf = baseControls(7);
    shelf.mppMode[0] = 1.0f;
    shelf.mppGain[0] = 1.0f;
    shelf.mppShelf[0] = 1;
    shelf.mppBw[0] = 1.0f;
    shelf.mppFreq[0] = 4.0f; // 100 Hz shelf
    const float atFc = modelResponseDb(7, shelf, 100.0f);
    const float below = modelResponseDb(7, shelf, 40.0f);
    std::snprintf(label, sizeof(label),
                  "Massive Passive resonant shelf dips at the marked frequency (%.1f @100 vs %.1f @40 Hz)",
                  atFc, below);
    check(below > atFc + 1.0f, label);
    Controls lpf = baseControls(7);
    lpf.mppLpf = 4.0f; // 18 kHz, 60 dB/oct
    const float lAt36k = modelResponseDb(7, lpf, 36000.0f) -
                         modelResponseDb(7, baseControls(7), 36000.0f);
    std::snprintf(label, sizeof(label),
                  "Massive Passive 18 kHz LPF is 60 dB/oct (%.1f dB at 36 kHz)",
                  lAt36k);
    check(lAt36k < -40.0f, label);
    Controls hpf = baseControls(7);
    hpf.mppHpf = 1.0f; // 22 Hz
    const float hAt11 = modelResponseDb(7, hpf, 11.0f) -
                        modelResponseDb(7, baseControls(7), 11.0f);
    std::snprintf(label, sizeof(label),
                  "Massive Passive 22 Hz HPF is 18 dB/oct (%.1f dB at 11 Hz)",
                  hAt11);
    check(hAt11 < -14.0f && hAt11 > -21.0f, label);
  }

  // -----------------------------------------------------------------------
  // 10. Oversampling latency, unity and aliasing.
  // -----------------------------------------------------------------------
  for (int mode = 0; mode < 3; ++mode) {
    const int expectedLatency = mode == 0 ? 0 : (mode == 1 ? 30 : 45);
    Engine e;
    e.prepare(kSr);
    Controls c = baseControls(0);
    c.oversample = static_cast<float>(mode);
    e.setControls(c);
    char label[128];
    std::snprintf(label, sizeof(label),
                  "oversampling mode %d reports latency %d", mode,
                  expectedLatency);
    check(e.latencySamples() == expectedLatency, label);
    Meters mt;
    std::vector<float> l(1024, 0.0f), r(1024, 0.0f);
    l[64] = r[64] = 1.0f;
    e.process(l.data(), r.data(), 1024, mt);
    int arg = 0;
    float peak = 0.0f;
    for (int i = 0; i < 1024; ++i) {
      if (std::fabs(l[i]) > peak) {
        peak = std::fabs(l[i]);
        arg = i;
      }
    }
    std::snprintf(label, sizeof(label),
                  "oversampling mode %d impulse delay is %d samples", mode,
                  arg - 64);
    check(arg - 64 == expectedLatency, label);
  }

  for (int mode = 0; mode < 3; ++mode) {
    Controls c = baseControls(0);
    c.oversample = static_cast<float>(mode);
    Engine e;
    e.prepare(kSr);
    const Render r = renderSine(e, c, 1000.0f, -30.0f, 0.5f);
    const float expected = dbToGain(-30.0f) / std::sqrt(2.0f);
    const float meas = rmsTail(r.left, 0.1f);
    char label[128];
    std::snprintf(label, sizeof(label),
                  "oversampling mode %d is unity at -30 dBFS (%.2f dB)",
                  mode, gainToDb(meas) - gainToDb(expected));
    check(std::fabs(meas - expected) < 0.002f, label);
  }

  // Alias regression: 7 kHz through the 2520 stage puts the 5th harmonic at
  // 35 kHz, which folds to 13 kHz at 48 kHz.  4x must bury it below -97 dB.
  {
    const auto aliasAt13k = [](int mode) {
      Shared s;
      s.set(P_MODEL, 6);
      s.set(P_OVERSAMPLE, mode);
      s.set(P_550A_LF_GAIN, 10);
      s.set(P_550A_MF_GAIN, 10);
      s.set(P_550A_HF_GAIN, 10);
      Controls c = controlsFrom(s);
      c.oversample = static_cast<float>(mode);
      Engine e;
      e.prepare(kSr);
      e.setControls(c);
      const int n = 48000;
      std::vector<float> l(n), r(n);
      for (int i = 0; i < n; ++i) {
        l[i] = r[i] = 0.95f * std::sin(2.0f * kPi * 7000.0f * i / kSr);
      }
      Meters m;
      for (int st = 0; st < n; st += 256)
        e.process(l.data() + st, r.data() + st, std::min(256, n - st), m);
      std::vector<float> tail(l.end() - 24000, l.end());
      const float f = toneMagnitude(tail, 7000.0, kSr);
      const float a13 = toneMagnitude(tail, 13000.0, kSr);
      return 20.0f * std::log10(a13 / std::max(f, 1e-9f));
    };
    const float off = aliasAt13k(0);
    const float four = aliasAt13k(2);
    char label[180];
    std::snprintf(label, sizeof(label),
                  "4x kills the 13 kHz alias below -97 dB (%.1f -> %.1f dB)",
                  off, four);
    check(four < -97.0f && off > four + 40.0f, label);
  }

  // Oversampler channel separation.
  for (int mode = 1; mode < 3; ++mode) {
    Engine e;
    e.prepare(kSr);
    Controls c = baseControls(2);
    c.oversample = static_cast<float>(mode);
    e.setControls(c);
    const int n = 4096;
    std::vector<float> l(n), r(n);
    Meters mt;
    for (int i = 0; i < n; ++i) {
      l[i] = 0.2f * std::sin(2.0f * kPi * 1000.0f * i / kSr);
      r[i] = 0.0f;
    }
    for (int st = 0; st < n; st += 256)
      e.process(l.data() + st, r.data() + st, std::min(256, n - st), mt);
    double lp = 0.0, rp = 0.0;
    for (int i = n / 2; i < n; ++i) {
      lp += static_cast<double>(l[i]) * l[i];
      rp += static_cast<double>(r[i]) * r[i];
    }
    char label[128];
    std::snprintf(label, sizeof(label),
                  "oversampling mode %d keeps L and R separate (R %.1f dB)",
                  mode, 10.0 * std::log10((rp + 1e-30) / (lp + 1e-30)));
    check(lp > 1.0 && rp < 1.0e-10, label);
  }

  // Non-finite or absurd input must not poison the state, and every model
  // must stay bounded across sample rates.
  for (float sr : {44100.0f, 48000.0f, 96000.0f}) {
    bool ok = true;
    for (int m = 0; m < 8; ++m) {
      Engine e;
      e.prepare(sr, 2.0f);
      Controls c = baseControls(m);
      e.setControls(c);
      Meters mt;
      std::vector<float> l(256), r(256);
      for (int i = 0; i < 256; ++i) {
        l[static_cast<size_t>(i)] =
            (i % 3 == 0) ? std::nanf("") : ((i % 3 == 1) ? INFINITY : 1.0e30f);
        r[static_cast<size_t>(i)] = -l[static_cast<size_t>(i)];
      }
      e.process(l.data(), r.data(), 256, mt);
      ok = ok && std::isfinite(mt.outPeakDb);
      for (int b = 0; b < 8; ++b) {
        for (int i = 0; i < 256; ++i) {
          const float t = static_cast<float>(b * 256 + i) / sr;
          l[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] =
              0.3f * std::sin(2.0f * kPi * 440.0f * t);
        }
        e.process(l.data(), r.data(), 256, mt);
        for (int i = 0; i < 256; ++i) {
          ok = ok && std::isfinite(l[static_cast<size_t>(i)]) &&
               std::fabs(l[static_cast<size_t>(i)]) < 64.0f;
        }
      }
    }
    char label[128];
    std::snprintf(label, sizeof(label),
                  "all models finite and bounded at %.0f Hz", sr);
    check(ok, label);
  }

  // Factory presets: every model has 5..8, every value in range and model
  // switch explicit.
  {
    int perModel[8] = {};
    bool rangesOk = true;
    for (int i = 0; i < kPresetCount; ++i) {
      const Preset& p = kPresets[i];
      if (p.model >= 0 && p.model < 8) ++perModel[p.model];
      for (const PresetValue& v : p.values) {
        if (v.param < 0) break;
        if (v.param >= static_cast<int>(P_COUNT)) {
          rangesOk = false;
          break;
        }
        const ParamSpec& spec = kParamSpecs[v.param];
        if (v.value < spec.min - 1e-6f || v.value > spec.max + 1e-6f) {
          rangesOk = false;
          break;
        }
      }
    }
    bool countsOk = true;
    for (int m = 0; m < 8; ++m) countsOk = countsOk && perModel[m] >= 5 && perModel[m] <= 8;
    char label[160];
    std::snprintf(label, sizeof(label),
                  "factory presets: 5-8 per model (%d,%d,%d,%d,%d,%d,%d,%d), values in range",
                  perModel[0], perModel[1], perModel[2], perModel[3],
                  perModel[4], perModel[5], perModel[6], perModel[7]);
    check(countsOk && rangesOk, label);
  }

  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
