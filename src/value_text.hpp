// EQ Suite — typed parameter values
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "dsp/mapping.hpp"
#include "params.hpp"

namespace eqs {

inline std::string lowerText(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

inline std::string trimText(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  const size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

inline const char* gainBipolar(float db) {
  (void)db;
  return "";
}

inline std::string fmtHz(float hz) {
  char buf[32];
  if (hz >= 1000.0f) {
    std::snprintf(buf, sizeof(buf), "%.2g kHz", hz * 0.001f);
  } else {
    std::snprintf(buf, sizeof(buf), "%.0f Hz", hz);
  }
  return buf;
}

inline std::string fmtDbSigned(float db) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%+.1f dB", db);
  return buf;
}

inline std::string fmtDbUnsigned(float db) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.1f dB", db);
  return buf;
}

inline float outputGainFromDb(float db) {
  return std::min(std::max(db / 24.0f + 0.5f, 0.0f), 1.0f);
}

inline std::string formatParamValue(const Shared& shared, uint32_t id,
                                    double value) {
  const ParamSpec& spec = kParamSpecs[id];
  char buf[64];
  const auto labelAt = [&](int i) -> const char* {
    if (!spec.labels.names || spec.labels.count <= 0) return "";
    i = std::clamp(i, 0, spec.labels.count - 1);
    return spec.labels.names[i];
  };
  switch (id) {
    case P_MODEL:
      return labelAt(static_cast<int>(std::lround(value)));
    case P_ENABLED:
      return value > 0.5 ? "On" : "Off";
    case P_OUTPUT:
      return fmtDbSigned(outputTrimDb(static_cast<float>(value)));
    case P_MIX:
      std::snprintf(buf, sizeof(buf), "%.0f%%", value * 100.0);
      return buf;
    case P_OVERSAMPLE:
      return labelAt(static_cast<int>(std::lround(value)));

    case P_560_31: case P_560_63: case P_560_125: case P_560_250:
    case P_560_500: case P_560_1K: case P_560_2K: case P_560_4K:
    case P_560_8K: case P_560_16K:
      return fmtDbSigned(api560GainDb(static_cast<float>(value)));

    case P_PULTEC_LOW_BOOST:
      return "+" + fmtDbUnsigned(pultecLowBoostDb(static_cast<float>(value)));
    case P_PULTEC_LOW_CUT:
      return "-" + fmtDbUnsigned(pultecLowCutDb(static_cast<float>(value)));
    case P_PULTEC_LOW_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_PULTEC_HIGH_BOOST:
      return "+" + fmtDbUnsigned(pultecHighBoostDb(
                       static_cast<float>(value),
                       static_cast<float>(shared.get(P_PULTEC_BANDWIDTH))));
    case P_PULTEC_HIGH_CUT:
      return "-" + fmtDbUnsigned(pultecHighCutDb(static_cast<float>(value)));
    case P_PULTEC_HIGH_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_PULTEC_HIGH_CUT_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_PULTEC_BANDWIDTH:
      std::snprintf(buf, sizeof(buf), "%.0f%%", value * 100.0);
      return buf;

    case P_SSL_LF_FREQ:
      return fmtHz(sslLfFreq(static_cast<float>(value)));
    case P_SSL_LF_GAIN:
      return fmtDbSigned(sslLfGainDb(static_cast<float>(value)));
    case P_SSL_LF_BELL:
      return value > 0.5 ? "Bell" : "Shelf";
    case P_SSL_LMF_FREQ:
      return fmtHz(sslLmfFreq(static_cast<float>(value),
                              shared.get(P_SSL_LMF_DIV3) > 0.5));
    case P_SSL_LMF_GAIN:
      return fmtDbSigned(sslMidGainDb(static_cast<float>(value),
                                      static_cast<float>(
                                          shared.get(P_SSL_LMF_Q))));
    case P_SSL_LMF_Q:
      std::snprintf(buf, sizeof(buf), "Q %.2f", sslMidQ(static_cast<float>(value)));
      return buf;
    case P_SSL_LMF_DIV3:
      return value > 0.5 ? "On" : "Off";
    case P_SSL_HMF_FREQ:
      return fmtHz(sslHmfFreq(static_cast<float>(value),
                              shared.get(P_SSL_HMF_MUL3) > 0.5));
    case P_SSL_HMF_GAIN:
      return fmtDbSigned(sslMidGainDb(static_cast<float>(value),
                                      static_cast<float>(
                                          shared.get(P_SSL_HMF_Q))));
    case P_SSL_HMF_Q:
      std::snprintf(buf, sizeof(buf), "Q %.2f", sslMidQ(static_cast<float>(value)));
      return buf;
    case P_SSL_HMF_MUL3:
      return value > 0.5 ? "x3" : "Off";
    case P_SSL_HF_FREQ:
      return fmtHz(sslHfFreq(static_cast<float>(value)));
    case P_SSL_HF_GAIN:
      return fmtDbSigned(sslHfGainDb(static_cast<float>(value)));
    case P_SSL_HF_BELL:
      return value > 0.5 ? "Bell" : "Shelf";
    case P_SSL_HPF: {
      const float f = sslHpfFreq(static_cast<float>(value));
      return f > 0.0f ? fmtHz(f) : "Off";
    }
    case P_SSL_LPF: {
      const float f = sslLpfFreq(static_cast<float>(value));
      return f > 0.0f ? fmtHz(f) : "Off";
    }

    case P_1073_HPF:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) +
             (value > 0.5 ? " Hz" : "");
    case P_1073_LOW_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_1073_LOW_GAIN:
      return fmtDbSigned(n1073LowGainDb(static_cast<float>(value)));
    case P_1073_MID_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_1073_MID_GAIN:
      return fmtDbSigned(n1073MidGainDb(static_cast<float>(value)));
    case P_1073_HIGH_GAIN:
      return fmtDbSigned(n1073HighGainDb(static_cast<float>(value)));
    case P_1073_XFMR:
      return value > 0.5 ? "On" : "Off";
    case P_1073_DRIVE:
      std::snprintf(buf, sizeof(buf), "%.0f%%", value * 100.0);
      return buf;

    case P_MAAG_SUB: case P_MAAG_40: case P_MAAG_160: case P_MAAG_650:
    case P_MAAG_2500:
      return fmtDbSigned(maagGainDb(static_cast<float>(value)));
    case P_MAAG_AIR_GAIN:
      return fmtDbSigned(maagAirGainDb(static_cast<float>(value)));
    case P_MAAG_AIR_FREQ: {
      const int i = maagAirIndex(static_cast<float>(value));
      if (i <= 0) return "Off";
      return std::string(labelAt(i)) + " Hz";
    }

    case P_88R_HPF: {
      const float f = n88rHpfFreq(static_cast<float>(value));
      return f > 0.0f ? fmtHz(f) : "Off";
    }
    case P_88R_LPF: {
      const float f = n88rLpfFreq(static_cast<float>(value));
      return f > 0.0f ? fmtHz(f) : "Off";
    }
    case P_88R_LF_FREQ:
      return fmtHz(n88rLfFreq(static_cast<float>(value)));
    case P_88R_LF_GAIN: case P_88R_LMF_GAIN: case P_88R_HMF_GAIN:
    case P_88R_HF_GAIN:
      return fmtDbSigned(n88rGainDb(static_cast<float>(value)));
    case P_88R_LF_SHELF: case P_88R_HF_SHELF:
      return value > 0.5 ? "Shelf" : "Bell";
    case P_88R_LF_HIQ: case P_88R_HF_HIQ:
      return value > 0.5 ? "Hi-Q" : "Norm";
    case P_88R_LMF_FREQ:
      return fmtHz(n88rLmfFreq(static_cast<float>(value)));
    case P_88R_HMF_FREQ:
      return fmtHz(n88rHmfFreq(static_cast<float>(value)));
    case P_88R_LMF_Q: case P_88R_HMF_Q:
      std::snprintf(buf, sizeof(buf), "Q %.2f", n88rMidQ(static_cast<float>(value)));
      return buf;
    case P_88R_HF_FREQ:
      return fmtHz(n88rHfFreq(static_cast<float>(value)));

    case P_550A_LF_FREQ: case P_550A_MF_FREQ: case P_550A_HF_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_550A_LF_GAIN: case P_550A_MF_GAIN: case P_550A_HF_GAIN:
      return fmtDbSigned(api550aGainDb(static_cast<float>(value)));
    case P_550A_LF_SHELF: case P_550A_HF_SHELF:
      return value > 0.5 ? "Shelf" : "Bell";
    case P_550A_BP:
      return value > 0.5 ? "On" : "Off";

    case P_MPP1_MODE: case P_MPP2_MODE: case P_MPP3_MODE: case P_MPP4_MODE:
      return labelAt(static_cast<int>(std::lround(value)));
    case P_MPP1_FREQ: case P_MPP2_FREQ: case P_MPP3_FREQ: case P_MPP4_FREQ:
      return std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_MPP1_GAIN: case P_MPP2_GAIN: case P_MPP3_GAIN: case P_MPP4_GAIN: {
      const uint32_t base = id - (id - P_MPP1_MODE) % 5u;
      const int mode = static_cast<int>(std::lround(shared.get(base)));
      const float db = mppGainDb(static_cast<float>(value));
      if (mode == 2) return "-" + fmtDbUnsigned(db);
      if (mode == 1) return "+" + fmtDbUnsigned(db);
      return fmtDbUnsigned(db);
    }
    case P_MPP1_SHELF: case P_MPP2_SHELF: case P_MPP3_SHELF: case P_MPP4_SHELF:
      return value > 0.5 ? "Shelf" : "Bell";
    case P_MPP1_BW: case P_MPP2_BW: case P_MPP3_BW: case P_MPP4_BW:
      std::snprintf(buf, sizeof(buf), "%.0f%%", value * 100.0);
      return buf;
    case P_MPP_HPF:
      return value < 0.5 ? "Off" : std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    case P_MPP_LPF:
      return value > 4.5 ? "Off" : std::string(labelAt(static_cast<int>(std::lround(value)))) + " Hz";
    default:
      break;
  }
  if (spec.labels.count > 0) {
    return labelAt(static_cast<int>(std::lround(value - spec.min)));
  }
  std::snprintf(buf, sizeof(buf), "%.2f", value);
  return buf;
}

inline std::string formatEditValue(const Shared& shared, uint32_t id,
                                   double value) {
  return formatParamValue(shared, id, value);
}

inline bool parseNumber(const std::string& text, float* out) {
  const std::string s = trimText(text);
  if (s.empty()) return false;
  char* end = nullptr;
  const double v = std::strtod(s.c_str(), &end);
  if (end == s.c_str()) return false;
  *out = static_cast<float>(v);
  return true;
}

// Finds the nearest value in a sorted table.
template <size_t N>
inline int nearestIndex(const float (&table)[N], float value) {
  int best = 0;
  float bestD = 1.0e30f;
  for (int i = 0; i < static_cast<int>(N); ++i) {
    const float d = std::fabs(table[i] - value);
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  }
  return best;
}

inline bool parseParamValue(const Shared& shared, uint32_t id,
                            const char* text, double* value) {
  if (!text || !value || id >= P_COUNT) return false;
  const ParamSpec& spec = kParamSpecs[id];
  std::string s = lowerText(trimText(text));
  if (s.empty()) return false;

  // Exact label matches first ("Shelf", "Bell", "2.5k", etc.).
  if (spec.labels.count > 0) {
    for (int i = 0; i < spec.labels.count; ++i) {
      std::string lab = lowerText(spec.labels.names[i]);
      if (s == lab || s == lab + " hz" || s == lab + " db" ||
          s == lab + "%") {
        *value = spec.min + i;
        return true;
      }
    }
  }
  // On/Off toggles.
  if (s == "on" || s == "off" || s == "shelf" || s == "bell" ||
      s == "hi-q" || s == "norm" || s == "x3") {
    if (id == P_ENABLED || id == P_1073_XFMR || id == P_550A_BP) {
      *value = (s == "on") ? 1.0 : 0.0;
      return true;
    }
    if (spec.toggled) {
      if (s == "on") *value = spec.max;
      else if (s == "off") *value = spec.min;
      else if (s == "shelf") *value = 1.0;
      else if (s == "bell") *value = 0.0;
      else if (s == "hi-q") *value = 1.0;
      else if (s == "norm") *value = 0.0;
      else if (s == "x3") *value = 1.0;
      return true;
    }
  }

  // Strip trailing units.
  float num = 0.0f;
  if (!parseNumber(s, &num)) return false;
  bool khz = s.find("khz") != std::string::npos || s.find('k') != std::string::npos;
  const float hz = khz ? num * 1000.0f : num;
  const bool hasDb = s.find("db") != std::string::npos;
  const bool hasHz = s.find("hz") != std::string::npos || khz;
  const bool pct = s.find('%') != std::string::npos;

  // Stepped model tables that use meaningful physical values.
  switch (id) {
    case P_550A_LF_FREQ:
      *value = nearestIndex(k550aLf, hz);
      return true;
    case P_550A_MF_FREQ:
      *value = nearestIndex(k550aMf, hz);
      return true;
    case P_550A_HF_FREQ:
      *value = nearestIndex(k550aHf, hz);
      return true;
    case P_550A_LF_GAIN: case P_550A_MF_GAIN: case P_550A_HF_GAIN:
      *value = nearestIndex(k550aGain, num);
      return true;
    case P_560_31: case P_560_63: case P_560_125: case P_560_250:
    case P_560_500: case P_560_1K: case P_560_2K: case P_560_4K:
    case P_560_8K: case P_560_16K:
      *value = std::min(std::max(num / 2.0f + 8.0f, 0.0f), 16.0f);
      return true;
    case P_OUTPUT:
      *value = outputGainFromDb(num);
      return true;
    case P_MIX:
      *value = pct ? num / 100.0f : num;
      return true;
    case P_SSL_LF_GAIN:
      *value = num / 34.0f + 0.5f;
      return true;
    case P_SSL_HF_GAIN:
      *value = num / 34.0f + 0.5f;
      return true;
    case P_SSL_LMF_GAIN: case P_SSL_HMF_GAIN: {
      const double qRaw = id == P_SSL_LMF_GAIN ? shared.get(P_SSL_LMF_Q)
                                               : shared.get(P_SSL_HMF_Q);
      const float scale = (15.0f + 5.0f * clamp01(static_cast<float>(qRaw))) / 20.0f;
      *value = num / (20.0f * scale) + 0.5f;
      return true;
    }
    case P_SSL_LMF_FREQ:
      *value = std::log(std::max(num, 1.0f) / 200.0f) / std::log(12.5f);
      return true;
    case P_SSL_HMF_FREQ:
      *value = std::log(std::max(num, 1.0f) / 600.0f) / std::log(7000.0f / 600.0f);
      return true;
    case P_SSL_LF_FREQ:
      *value = std::log(std::max(num, 10.0f) / 30.0f) / std::log(15.0f);
      return true;
    case P_SSL_HF_FREQ:
      *value = std::log(std::max(num, 100.0f) / 1500.0f) / std::log(16000.0f / 1500.0f);
      return true;
    case P_1073_LOW_GAIN: case P_1073_HIGH_GAIN:
      *value = num / 32.0f + 0.5f;
      return true;
    case P_1073_MID_GAIN:
      *value = num / 36.0f + 0.5f;
      return true;
    case P_1073_DRIVE: case P_1073_XFMR:
      *value = pct ? num / 100.0f : num;
      return true;
    case P_MAAG_SUB: case P_MAAG_40: case P_MAAG_160: case P_MAAG_650:
    case P_MAAG_2500:
      *value = num >= 0.0f ? 0.5f + (num / 15.0f) * 0.5f
                           : 0.5f + (num / 4.5f) * 0.5f;
      return true;
    case P_MAAG_AIR_GAIN:
      *value = num / 20.0f;
      return true;
    case P_88R_LF_GAIN: case P_88R_LMF_GAIN: case P_88R_HMF_GAIN:
    case P_88R_HF_GAIN:
      *value = num / 40.0f + 0.5f;
      return true;
    case P_88R_LF_FREQ:
      *value = std::log(std::max(num, 10.0f) / 33.0f) / std::log(440.0f / 33.0f);
      return true;
    case P_88R_LMF_FREQ:
      *value = std::log(std::max(num, 10.0f) / 120.0f) / std::log(2000.0f / 120.0f);
      return true;
    case P_88R_HMF_FREQ:
      *value = std::log(std::max(num, 10.0f) / 800.0f) / std::log(9000.0f / 800.0f);
      return true;
    case P_88R_HF_FREQ:
      *value = std::log(std::max(num, 100.0f) / 1500.0f) / std::log(18000.0f / 1500.0f);
      return true;
    case P_PULTEC_LOW_BOOST:
      *value = (num < 0 ? 0.0f : num) / 1.35f;
      return true;
    case P_PULTEC_LOW_CUT:
      *value = std::fabs(num) / 1.75f;
      return true;
    case P_PULTEC_HIGH_CUT:
      *value = std::fabs(num) / 1.6f;
      return true;
    case P_PULTEC_HIGH_BOOST: {
      const double bw = shared.get(P_PULTEC_BANDWIDTH);
      *value = (num < 0 ? 0.0f : num) /
               pultecHighMaxDb(static_cast<float>(bw)) * 10.0f;
      return true;
    }
    case P_MPP1_GAIN: case P_MPP2_GAIN: case P_MPP3_GAIN: case P_MPP4_GAIN:
      *value = std::fabs(num) / 20.0f;
      return true;
    default:
      break;
  }
  (void)hasDb;
  (void)hasHz;
  *value = num;
  if (spec.stepped) *value = std::round(*value);
  return true;
}

} // namespace eqs
