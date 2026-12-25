// EQ Suite — params.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "dsp/controls.hpp"

namespace eqs {

// Parameter ids are the CLAP parameter ids and the index into Shared::values.
// They are also the ordering of the LV2 control ports (port = 4 + id), so this
// enum must only ever be appended to.  Do not rename symbols: they are part of
// the saved-session format and the Suite peer metadata.
enum ParamId : uint32_t {
  P_MODEL = 0,
  P_ENABLED,
  P_OUTPUT,
  P_MIX,
  P_OVERSAMPLE,

  // --- API 560 (10-band graphic) ------------------------------------------
  P_560_31,
  P_560_63,
  P_560_125,
  P_560_250,
  P_560_500,
  P_560_1K,
  P_560_2K,
  P_560_4K,
  P_560_8K,
  P_560_16K,

  // --- Pultec EQP-1A ------------------------------------------------------
  P_PULTEC_LOW_BOOST,
  P_PULTEC_LOW_CUT,
  P_PULTEC_LOW_FREQ,
  P_PULTEC_HIGH_BOOST,
  P_PULTEC_HIGH_CUT,
  P_PULTEC_HIGH_FREQ,
  P_PULTEC_HIGH_CUT_FREQ,
  P_PULTEC_BANDWIDTH,

  // --- SSL 4000 G ---------------------------------------------------------
  P_SSL_LF_FREQ,
  P_SSL_LF_GAIN,
  P_SSL_LF_BELL,
  P_SSL_LMF_FREQ,
  P_SSL_LMF_GAIN,
  P_SSL_LMF_Q,
  P_SSL_LMF_DIV3,
  P_SSL_HMF_FREQ,
  P_SSL_HMF_GAIN,
  P_SSL_HMF_Q,
  P_SSL_HMF_MUL3,
  P_SSL_HF_FREQ,
  P_SSL_HF_GAIN,
  P_SSL_HF_BELL,
  P_SSL_HPF,
  P_SSL_LPF,

  // --- Neve 1073 ----------------------------------------------------------
  P_1073_HPF,
  P_1073_LOW_FREQ,
  P_1073_LOW_GAIN,
  P_1073_MID_FREQ,
  P_1073_MID_GAIN,
  P_1073_HIGH_GAIN,
  P_1073_XFMR,
  P_1073_DRIVE,

  // --- Maag EQ4 -----------------------------------------------------------
  P_MAAG_SUB,
  P_MAAG_40,
  P_MAAG_160,
  P_MAAG_650,
  P_MAAG_2500,
  P_MAAG_AIR_GAIN,
  P_MAAG_AIR_FREQ,

  // --- Neve 88R -----------------------------------------------------------
  P_88R_HPF,
  P_88R_LPF,
  P_88R_LF_FREQ,
  P_88R_LF_GAIN,
  P_88R_LF_SHELF,
  P_88R_LF_HIQ,
  P_88R_LMF_FREQ,
  P_88R_LMF_GAIN,
  P_88R_LMF_Q,
  P_88R_HMF_FREQ,
  P_88R_HMF_GAIN,
  P_88R_HMF_Q,
  P_88R_HF_FREQ,
  P_88R_HF_GAIN,
  P_88R_HF_SHELF,
  P_88R_HF_HIQ,

  // --- API 550A -----------------------------------------------------------
  P_550A_LF_FREQ,
  P_550A_LF_GAIN,
  P_550A_LF_SHELF,
  P_550A_MF_FREQ,
  P_550A_MF_GAIN,
  P_550A_HF_FREQ,
  P_550A_HF_GAIN,
  P_550A_HF_SHELF,
  P_550A_BP,

  // --- Manley Massive Passive --------------------------------------------
  P_MPP1_MODE,
  P_MPP1_FREQ,
  P_MPP1_GAIN,
  P_MPP1_SHELF,
  P_MPP1_BW,
  P_MPP2_MODE,
  P_MPP2_FREQ,
  P_MPP2_GAIN,
  P_MPP2_SHELF,
  P_MPP2_BW,
  P_MPP3_MODE,
  P_MPP3_FREQ,
  P_MPP3_GAIN,
  P_MPP3_SHELF,
  P_MPP3_BW,
  P_MPP4_MODE,
  P_MPP4_FREQ,
  P_MPP4_GAIN,
  P_MPP4_SHELF,
  P_MPP4_BW,
  P_MPP_HPF,
  P_MPP_LPF,

  P_COUNT
};

// Scale-point labels for a stepped parameter.  Values are always 0..count-1.
struct Labels {
  const char* const* names = nullptr;
  int count = 0;
};

template <size_t N>
constexpr Labels labels(const char* const (&arr)[N]) noexcept {
  return Labels{arr, static_cast<int>(N)};
}

// One table drives the DSP, the CLAP parameters, the editor and the LV2
// metadata (via tools/gen_ttl.cpp).  `symbol` is the LV2 port symbol and is
// part of the saved-session format: never rename it.
struct ParamSpec {
  const char* symbol;
  const char* name;
  const char* module;
  double min;
  double max;
  double def;
  bool stepped;
  bool hidden;
  bool toggled;
  const char* unit;
  Labels labels;
};

inline constexpr const char* kModelLabels[] = {
    "API 560", "Pultec EQP-1A", "SSL 4000 G", "Neve 1073",
    "Maag EQ4", "Neve 88R",      "API 550A",   "Massive Passive"};

inline constexpr const char* kOversampleLabels[] = {"Off", "2x", "4x"};

inline constexpr const char* kPultecLowFreqLabels[] = {"20", "30", "60", "100"};
inline constexpr const char* kPultecHighFreqLabels[] = {
    "3k", "4k", "5k", "8k", "10k", "12k", "16k"};
inline constexpr const char* kPultecHighCutFreqLabels[] = {"5k", "10k", "20k"};
inline constexpr const char* k1073HpfLabels[] = {"Off", "50", "80", "160", "300"};
inline constexpr const char* k1073LowLabels[] = {"35", "60", "110", "220"};
inline constexpr const char* k1073MidLabels[] = {"360", "700", "1.6k", "3.2k",
                                                 "4.8k", "7.2k"};
inline constexpr const char* kMaagAirLabels[] = {"Off", "2.5k", "5k", "10k",
                                                 "20k", "40k"};
inline constexpr const char* k550aLfLabels[] = {"30", "40", "50", "100",
                                                "200", "300", "400"};
inline constexpr const char* k550aMfLabels[] = {"200", "400", "600", "800",
                                                "1.5k", "3k", "5k"};
inline constexpr const char* k550aHfLabels[] = {"2.5k", "5k", "7k", "10k",
                                                "12.5k", "15k", "20k"};
inline constexpr const char* k550aGainLabels[] = {
    "-12", "-9", "-6", "-4", "-2", "0", "+2", "+4", "+6", "+9", "+12"};
inline constexpr const char* kMppModeLabels[] = {"Out", "Boost", "Cut"};
inline constexpr const char* kMppLowLabels[] = {"22", "33", "47",  "68", "100",
                                                "150", "220", "330", "470", "680",
                                                "1k"};
inline constexpr const char* kMppLmLabels[] = {
    "82", "120", "180", "270", "390", "560",
    "820", "1.2k", "1.8k", "2.7k", "3.9k"};
inline constexpr const char* kMppHmLabels[] = {
    "220", "330", "470", "680", "1k", "1.5k",
    "2.2k", "3.3k", "4.7k", "6.8k", "10k"};
inline constexpr const char* kMppHiLabels[] = {
    "560", "820", "1.2k", "1.8k", "2.7k", "3.9k",
    "5.6k", "8.2k", "12k", "16k", "27k"};
inline constexpr const char* kMppHpfLabels[] = {"Off", "22", "39", "68", "120",
                                                "220"};
inline constexpr const char* kMppLpfLabels[] = {"6k", "7.5k", "9k", "12k",
                                                "18k", "Off"};

inline constexpr const char* k560Names[] = {
    "31 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz",
    "1 kHz", "2 kHz",  "4 kHz",  "8 kHz",   "16 kHz"};

inline constexpr ParamSpec kParamSpecs[P_COUNT] = {
    {"model", "Model", "Global", 0.0,
     static_cast<double>(sizeof(kModelLabels) / sizeof(kModelLabels[0]) - 1),
     0.0, true, false, false, nullptr, labels(kModelLabels)},
    {"power", "Power", "Global", 0.0, 1.0, 1.0, true, false, true, nullptr, {}},
    {"output", "Output", "Global", 0.0, 1.0, 0.5, false, false, false, "db",
     {}},
    {"mix", "Mix", "Global", 0.0, 1.0, 1.0, false, false, false, nullptr, {}},
    {"oversample", "Oversampling", "Global", 0.0, 2.0, 2.0, true, false,
     false, nullptr, labels(kOversampleLabels)},

    // API 560
    {"g31", "31 Hz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g63", "63 Hz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g125", "125 Hz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g250", "250 Hz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g500", "500 Hz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g1k", "1 kHz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g2k", "2 kHz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g4k", "4 kHz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g8k", "8 kHz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},
    {"g16k", "16 kHz", "API 560", -16.0, 16.0, 0.0, true, false, false, "db",
     {}},

    // Pultec EQP-1A
    {"pultec_low_boost", "Low Boost", "Pultec EQP-1A", 0.0, 10.0, 0.0, true,
     false, false, "db", {}},
    {"pultec_low_cut", "Low Atten", "Pultec EQP-1A", 0.0, 10.0, 0.0, true,
     false, false, "db", {}},
    {"pultec_low_freq", "Low Frequency", "Pultec EQP-1A", 0.0, 3.0, 2.0, true,
     false, false, "hz", labels(kPultecLowFreqLabels)},
    {"pultec_high_boost", "High Boost", "Pultec EQP-1A", 0.0, 10.0, 0.0, true,
     false, false, "db", {}},
    {"pultec_high_cut", "High Atten", "Pultec EQP-1A", 0.0, 10.0, 0.0, true,
     false, false, "db", {}},
    {"pultec_high_freq", "High Frequency", "Pultec EQP-1A", 0.0, 6.0, 3.0,
     true, false, false, "hz", labels(kPultecHighFreqLabels)},
    {"pultec_high_cut_freq", "Atten Select", "Pultec EQP-1A", 0.0, 2.0, 2.0,
     true, false, false, "hz", labels(kPultecHighCutFreqLabels)},
    {"pultec_bandwidth", "Bandwidth", "Pultec EQP-1A", 0.0, 1.0, 0.35, false,
     false, false, nullptr, {}},

    // SSL 4000 G
    {"ssl_lf_freq", "LF Frequency", "SSL 4000 G", 0.0, 1.0, 0.40, false, false,
     false, "hz", {}},
    {"ssl_lf_gain", "LF Gain", "SSL 4000 G", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"ssl_lf_bell", "LF Bell", "SSL 4000 G", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},
    {"ssl_lmf_freq", "LMF Frequency", "SSL 4000 G", 0.0, 1.0, 0.35, false,
     false, false, "hz", {}},
    {"ssl_lmf_gain", "LMF Gain", "SSL 4000 G", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"ssl_lmf_q", "LMF Q", "SSL 4000 G", 0.0, 1.0, 0.5, false, false, false,
     nullptr, {}},
    {"ssl_lmf_div3", "LMF /3", "SSL 4000 G", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},
    {"ssl_hmf_freq", "HMF Frequency", "SSL 4000 G", 0.0, 1.0, 0.40, false,
     false, false, "hz", {}},
    {"ssl_hmf_gain", "HMF Gain", "SSL 4000 G", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"ssl_hmf_q", "HMF Q", "SSL 4000 G", 0.0, 1.0, 0.5, false, false, false,
     nullptr, {}},
    {"ssl_hmf_mul3", "HMF x3", "SSL 4000 G", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},
    {"ssl_hf_freq", "HF Frequency", "SSL 4000 G", 0.0, 1.0, 0.5, false, false,
     false, "hz", {}},
    {"ssl_hf_gain", "HF Gain", "SSL 4000 G", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"ssl_hf_bell", "HF Bell", "SSL 4000 G", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},
    {"ssl_hpf", "HPF", "SSL 4000 G", 0.0, 1.0, 0.0, false, false, false, "hz",
     {}},
    {"ssl_lpf", "LPF", "SSL 4000 G", 0.0, 1.0, 0.0, false, false, false, "hz",
     {}},

    // Neve 1073
    {"neve1073_hpf", "HPF", "Neve 1073", 0.0, 4.0, 0.0, true, false, false,
     "hz", labels(k1073HpfLabels)},
    {"neve1073_low_freq", "Low Frequency", "Neve 1073", 0.0, 3.0, 2.0, true,
     false, false, "hz", labels(k1073LowLabels)},
    {"neve1073_low_gain", "Low Gain", "Neve 1073", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve1073_mid_freq", "Mid Frequency", "Neve 1073", 0.0, 5.0, 2.0, true,
     false, false, "hz", labels(k1073MidLabels)},
    {"neve1073_mid_gain", "Mid Gain", "Neve 1073", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve1073_high_gain", "High Gain", "Neve 1073", 0.0, 1.0, 0.5, false,
     false, false, "db", {}},
    {"neve1073_xfmr", "Input Transformer", "Neve 1073", 0.0, 1.0, 0.0, true,
     false, true, nullptr, {}},
    {"neve1073_drive", "Transformer Drive", "Neve 1073", 0.0, 1.0, 0.35,
     false, false, false, nullptr, {}},

    // Maag EQ4
    {"maag_sub", "Sub 10 Hz", "Maag EQ4", 0.0, 1.0, 0.5, false, false, false,
     "db", {}},
    {"maag_40", "40 Hz", "Maag EQ4", 0.0, 1.0, 0.5, false, false, false, "db",
     {}},
    {"maag_160", "160 Hz", "Maag EQ4", 0.0, 1.0, 0.5, false, false, false,
     "db", {}},
    {"maag_650", "650 Hz", "Maag EQ4", 0.0, 1.0, 0.5, false, false, false,
     "db", {}},
    {"maag_2500", "2.5 kHz", "Maag EQ4", 0.0, 1.0, 0.5, false, false, false,
     "db", {}},
    {"maag_air_gain", "Air Gain", "Maag EQ4", 0.0, 1.0, 0.0, false, false,
     false, "db", {}},
    {"maag_air_freq", "Air Band", "Maag EQ4", 0.0, 5.0, 0.0, true, false, false,
     "hz", labels(kMaagAirLabels)},

    // Neve 88R
    {"neve88r_hpf", "HPF", "Neve 88R", 0.0, 1.0, 0.0, false, false, false, "hz",
     {}},
    {"neve88r_lpf", "LPF", "Neve 88R", 0.0, 1.0, 0.0, false, false, false, "hz",
     {}},
    {"neve88r_lf_freq", "LF Frequency", "Neve 88R", 0.0, 1.0, 0.5, false,
     false, false, "hz", {}},
    {"neve88r_lf_gain", "LF Gain", "Neve 88R", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve88r_lf_shelf", "LF Shelf", "Neve 88R", 0.0, 1.0, 0.0, true, false,
     true, nullptr, {}},
    {"neve88r_lf_hiq", "LF Hi-Q", "Neve 88R", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},
    {"neve88r_lmf_freq", "LMF Frequency", "Neve 88R", 0.0, 1.0, 0.5, false,
     false, false, "hz", {}},
    {"neve88r_lmf_gain", "LMF Gain", "Neve 88R", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve88r_lmf_q", "LMF Q", "Neve 88R", 0.0, 1.0, 0.5, false, false, false,
     nullptr, {}},
    {"neve88r_hmf_freq", "HMF Frequency", "Neve 88R", 0.0, 1.0, 0.5, false,
     false, false, "hz", {}},
    {"neve88r_hmf_gain", "HMF Gain", "Neve 88R", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve88r_hmf_q", "HMF Q", "Neve 88R", 0.0, 1.0, 0.5, false, false, false,
     nullptr, {}},
    {"neve88r_hf_freq", "HF Frequency", "Neve 88R", 0.0, 1.0, 0.5, false,
     false, false, "hz", {}},
    {"neve88r_hf_gain", "HF Gain", "Neve 88R", 0.0, 1.0, 0.5, false, false,
     false, "db", {}},
    {"neve88r_hf_shelf", "HF Shelf", "Neve 88R", 0.0, 1.0, 0.0, true, false,
     true, nullptr, {}},
    {"neve88r_hf_hiq", "HF Hi-Q", "Neve 88R", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},

    // API 550A
    {"api550a_lf_freq", "LF Frequency", "API 550A", 0.0, 6.0, 3.0, true, false,
     false, "hz", labels(k550aLfLabels)},
    {"api550a_lf_gain", "LF Gain", "API 550A", 0.0, 10.0, 5.0, true, false,
     false, "db", labels(k550aGainLabels)},
    {"api550a_lf_shelf", "LF Shelf", "API 550A", 0.0, 1.0, 1.0, true, false,
     true, nullptr, {}},
    {"api550a_mf_freq", "MF Frequency", "API 550A", 0.0, 6.0, 2.0, true, false,
     false, "hz", labels(k550aMfLabels)},
    {"api550a_mf_gain", "MF Gain", "API 550A", 0.0, 10.0, 5.0, true, false,
     false, "db", labels(k550aGainLabels)},
    {"api550a_hf_freq", "HF Frequency", "API 550A", 0.0, 6.0, 3.0, true, false,
     false, "hz", labels(k550aHfLabels)},
    {"api550a_hf_gain", "HF Gain", "API 550A", 0.0, 10.0, 5.0, true, false,
     false, "db", labels(k550aGainLabels)},
    {"api550a_hf_shelf", "HF Shelf", "API 550A", 0.0, 1.0, 1.0, true, false,
     true, nullptr, {}},
    {"api550a_bp", "Bandpass", "API 550A", 0.0, 1.0, 0.0, true, false, true,
     nullptr, {}},

    // Manley Massive Passive — four parallel bands
    {"mpp1_mode", "Band 1 Mode", "Massive Passive", 0.0, 2.0, 0.0, true, false,
     false, nullptr, labels(kMppModeLabels)},
    {"mpp1_freq", "Band 1 Frequency", "Massive Passive", 0.0, 10.0, 4.0, true,
     false, false, "hz", labels(kMppLowLabels)},
    {"mpp1_gain", "Band 1 Gain", "Massive Passive", 0.0, 1.0, 0.0, false,
     false, false, "db", {}},
    {"mpp1_shelf", "Band 1 Shelf", "Massive Passive", 0.0, 1.0, 0.0, true,
     false, true, nullptr, {}},
    {"mpp1_bw", "Band 1 Bandwidth", "Massive Passive", 0.0, 1.0, 0.5, false,
     false, false, nullptr, {}},
    {"mpp2_mode", "Band 2 Mode", "Massive Passive", 0.0, 2.0, 0.0, true, false,
     false, nullptr, labels(kMppModeLabels)},
    {"mpp2_freq", "Band 2 Frequency", "Massive Passive", 0.0, 10.0, 5.0, true,
     false, false, "hz", labels(kMppLmLabels)},
    {"mpp2_gain", "Band 2 Gain", "Massive Passive", 0.0, 1.0, 0.0, false,
     false, false, "db", {}},
    {"mpp2_shelf", "Band 2 Shelf", "Massive Passive", 0.0, 1.0, 0.0, true,
     false, true, nullptr, {}},
    {"mpp2_bw", "Band 2 Bandwidth", "Massive Passive", 0.0, 1.0, 0.5, false,
     false, false, nullptr, {}},
    {"mpp3_mode", "Band 3 Mode", "Massive Passive", 0.0, 2.0, 0.0, true, false,
     false, nullptr, labels(kMppModeLabels)},
    {"mpp3_freq", "Band 3 Frequency", "Massive Passive", 0.0, 10.0, 6.0, true,
     false, false, "hz", labels(kMppHmLabels)},
    {"mpp3_gain", "Band 3 Gain", "Massive Passive", 0.0, 1.0, 0.0, false,
     false, false, "db", {}},
    {"mpp3_shelf", "Band 3 Shelf", "Massive Passive", 0.0, 1.0, 0.0, true,
     false, true, nullptr, {}},
    {"mpp3_bw", "Band 3 Bandwidth", "Massive Passive", 0.0, 1.0, 0.5, false,
     false, false, nullptr, {}},
    {"mpp4_mode", "Band 4 Mode", "Massive Passive", 0.0, 2.0, 0.0, true, false,
     false, nullptr, labels(kMppModeLabels)},
    {"mpp4_freq", "Band 4 Frequency", "Massive Passive", 0.0, 10.0, 7.0, true,
     false, false, "hz", labels(kMppHiLabels)},
    {"mpp4_gain", "Band 4 Gain", "Massive Passive", 0.0, 1.0, 0.0, false,
     false, false, "db", {}},
    {"mpp4_shelf", "Band 4 Shelf", "Massive Passive", 0.0, 1.0, 0.0, true,
     false, true, nullptr, {}},
    {"mpp4_bw", "Band 4 Bandwidth", "Massive Passive", 0.0, 1.0, 0.5, false,
     false, false, nullptr, {}},
    {"mpp_hpf", "High Pass Filter", "Massive Passive", 0.0, 5.0, 0.0, true,
     false, false, "hz", labels(kMppHpfLabels)},
    {"mpp_lpf", "Low Pass Filter", "Massive Passive", 0.0, 5.0, 5.0, true,
     false, false, "hz", labels(kMppLpfLabels)},
};

static_assert(sizeof(kParamSpecs) / sizeof(kParamSpecs[0]) == P_COUNT,
              "kParamSpecs must cover every parameter id");

// Quantises a host or editor value to the parameter's actual hardware step.
// API 560 gains are real dB values moving in 2 dB detents; other stepped
// parameters are index/count steps.
inline double snapParamValue(uint32_t p, double v) noexcept {
  const ParamSpec& s = kParamSpecs[p];
  if (!s.stepped) return v;
  if (p >= P_560_31 && p <= P_560_16K) {
    return std::round(v / 2.0) * 2.0;
  }
  return static_cast<double>(std::llround(v));
}

// The control values and dirty flags shared between the audio thread, the
// host thread, and the editor.
class Shared {
public:
  Shared() {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      values_[p].store(kParamSpecs[p].def, std::memory_order_relaxed);
      dirty_[p].store(false, std::memory_order_relaxed);
    }
    inPeakLDb.store(-120.0f, std::memory_order_relaxed);
    inPeakRDb.store(-120.0f, std::memory_order_relaxed);
    outPeakLDb.store(-120.0f, std::memory_order_relaxed);
    outPeakRDb.store(-120.0f, std::memory_order_relaxed);
    outPeakDb.store(-120.0f, std::memory_order_relaxed);
  }

  double get(uint32_t p) const noexcept {
    return values_[p].load(std::memory_order_relaxed);
  }

  // Clamps to the parameter range and marks the value for the host.
  void set(uint32_t p, double v) noexcept {
    if (!std::isfinite(v)) {
      return;
    }
    const ParamSpec& s = kParamSpecs[p];
    v = std::min(std::max(v, s.min), s.max);
    v = snapParamValue(p, v);
    values_[p].store(v, std::memory_order_relaxed);
    dirty_[p].store(true, std::memory_order_release);
  }

  // Stores a value that came from the host, without marking it dirty.
  void setFromHost(uint32_t p, double v) noexcept {
    if (!std::isfinite(v)) {
      return;
    }
    const ParamSpec& s = kParamSpecs[p];
    v = std::min(std::max(v, s.min), s.max);
    v = snapParamValue(p, v);
    values_[p].store(v, std::memory_order_relaxed);
  }

  bool takeDirty(uint32_t p) noexcept {
    return dirty_[p].exchange(false, std::memory_order_acquire);
  }

  bool isDirty(uint32_t p) const noexcept {
    return dirty_[p].load(std::memory_order_acquire);
  }

  bool anyDirty() const noexcept {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      if (dirty_[p].load(std::memory_order_acquire)) {
        return true;
      }
    }
    return false;
  }

  std::atomic<float> inPeakLDb;
  std::atomic<float> inPeakRDb;
  std::atomic<float> outPeakLDb;
  std::atomic<float> outPeakRDb;
  std::atomic<float> outPeakDb;

private:
  std::atomic<double> values_[P_COUNT];
  std::atomic<bool> dirty_[P_COUNT];
};

// Maps host-facing raw parameter values to the model controls.
inline Controls controlsFrom(const Shared& s) {
  Controls c;
  c.model = static_cast<int>(s.get(P_MODEL) + 0.5);
  c.enabled = s.get(P_ENABLED) > 0.5;
  c.output = static_cast<float>(s.get(P_OUTPUT));
  c.mix = static_cast<float>(s.get(P_MIX));
  c.oversample = static_cast<float>(s.get(P_OVERSAMPLE));

  for (int i = 0; i < 10; ++i) {
    c.g560[i] = static_cast<float>(s.get(P_560_31 + i));
  }

  c.pultecLowBoost = static_cast<float>(s.get(P_PULTEC_LOW_BOOST));
  c.pultecLowCut = static_cast<float>(s.get(P_PULTEC_LOW_CUT));
  c.pultecLowFreq = static_cast<float>(s.get(P_PULTEC_LOW_FREQ));
  c.pultecHighBoost = static_cast<float>(s.get(P_PULTEC_HIGH_BOOST));
  c.pultecHighCut = static_cast<float>(s.get(P_PULTEC_HIGH_CUT));
  c.pultecHighFreq = static_cast<float>(s.get(P_PULTEC_HIGH_FREQ));
  c.pultecHighCutFreq = static_cast<float>(s.get(P_PULTEC_HIGH_CUT_FREQ));
  c.pultecBandwidth = static_cast<float>(s.get(P_PULTEC_BANDWIDTH));

  c.sslLfFreq = static_cast<float>(s.get(P_SSL_LF_FREQ));
  c.sslLfGain = static_cast<float>(s.get(P_SSL_LF_GAIN));
  c.sslLfBell = static_cast<float>(s.get(P_SSL_LF_BELL));
  c.sslLmfFreq = static_cast<float>(s.get(P_SSL_LMF_FREQ));
  c.sslLmfGain = static_cast<float>(s.get(P_SSL_LMF_GAIN));
  c.sslLmfQ = static_cast<float>(s.get(P_SSL_LMF_Q));
  c.sslLmfDiv3 = static_cast<float>(s.get(P_SSL_LMF_DIV3));
  c.sslHmfFreq = static_cast<float>(s.get(P_SSL_HMF_FREQ));
  c.sslHmfGain = static_cast<float>(s.get(P_SSL_HMF_GAIN));
  c.sslHmfQ = static_cast<float>(s.get(P_SSL_HMF_Q));
  c.sslHmfMul3 = static_cast<float>(s.get(P_SSL_HMF_MUL3));
  c.sslHfFreq = static_cast<float>(s.get(P_SSL_HF_FREQ));
  c.sslHfGain = static_cast<float>(s.get(P_SSL_HF_GAIN));
  c.sslHfBell = static_cast<float>(s.get(P_SSL_HF_BELL));
  c.sslHpf = static_cast<float>(s.get(P_SSL_HPF));
  c.sslLpf = static_cast<float>(s.get(P_SSL_LPF));

  c.n1073Hpf = static_cast<float>(s.get(P_1073_HPF));
  c.n1073LowFreq = static_cast<float>(s.get(P_1073_LOW_FREQ));
  c.n1073LowGain = static_cast<float>(s.get(P_1073_LOW_GAIN));
  c.n1073MidFreq = static_cast<float>(s.get(P_1073_MID_FREQ));
  c.n1073MidGain = static_cast<float>(s.get(P_1073_MID_GAIN));
  c.n1073HighGain = static_cast<float>(s.get(P_1073_HIGH_GAIN));
  c.n1073Xfmr = static_cast<float>(s.get(P_1073_XFMR));
  c.n1073Drive = static_cast<float>(s.get(P_1073_DRIVE));

  c.maagSub = static_cast<float>(s.get(P_MAAG_SUB));
  c.maag40 = static_cast<float>(s.get(P_MAAG_40));
  c.maag160 = static_cast<float>(s.get(P_MAAG_160));
  c.maag650 = static_cast<float>(s.get(P_MAAG_650));
  c.maag2500 = static_cast<float>(s.get(P_MAAG_2500));
  c.maagAirGain = static_cast<float>(s.get(P_MAAG_AIR_GAIN));
  c.maagAirFreq = static_cast<float>(s.get(P_MAAG_AIR_FREQ));

  c.n88rHpf = static_cast<float>(s.get(P_88R_HPF));
  c.n88rLpf = static_cast<float>(s.get(P_88R_LPF));
  c.n88rLfFreq = static_cast<float>(s.get(P_88R_LF_FREQ));
  c.n88rLfGain = static_cast<float>(s.get(P_88R_LF_GAIN));
  c.n88rLfShelf = static_cast<float>(s.get(P_88R_LF_SHELF));
  c.n88rLfHiQ = static_cast<float>(s.get(P_88R_LF_HIQ));
  c.n88rLmfFreq = static_cast<float>(s.get(P_88R_LMF_FREQ));
  c.n88rLmfGain = static_cast<float>(s.get(P_88R_LMF_GAIN));
  c.n88rLmfQ = static_cast<float>(s.get(P_88R_LMF_Q));
  c.n88rHmfFreq = static_cast<float>(s.get(P_88R_HMF_FREQ));
  c.n88rHmfGain = static_cast<float>(s.get(P_88R_HMF_GAIN));
  c.n88rHmfQ = static_cast<float>(s.get(P_88R_HMF_Q));
  c.n88rHfFreq = static_cast<float>(s.get(P_88R_HF_FREQ));
  c.n88rHfGain = static_cast<float>(s.get(P_88R_HF_GAIN));
  c.n88rHfShelf = static_cast<float>(s.get(P_88R_HF_SHELF));
  c.n88rHfHiQ = static_cast<float>(s.get(P_88R_HF_HIQ));

  c.api550aLfFreq = static_cast<float>(s.get(P_550A_LF_FREQ));
  c.api550aLfGain = static_cast<float>(s.get(P_550A_LF_GAIN));
  c.api550aLfShelf = static_cast<float>(s.get(P_550A_LF_SHELF));
  c.api550aMfFreq = static_cast<float>(s.get(P_550A_MF_FREQ));
  c.api550aMfGain = static_cast<float>(s.get(P_550A_MF_GAIN));
  c.api550aHfFreq = static_cast<float>(s.get(P_550A_HF_FREQ));
  c.api550aHfGain = static_cast<float>(s.get(P_550A_HF_GAIN));
  c.api550aHfShelf = static_cast<float>(s.get(P_550A_HF_SHELF));
  c.api550aBp = static_cast<float>(s.get(P_550A_BP));

  for (int b = 0; b < 4; ++b) {
    const uint32_t base = P_MPP1_MODE + static_cast<uint32_t>(b) * 5u;
    c.mppMode[b] = static_cast<float>(s.get(base + 0));
    c.mppFreq[b] = static_cast<float>(s.get(base + 1));
    c.mppGain[b] = static_cast<float>(s.get(base + 2));
    c.mppShelf[b] = static_cast<float>(s.get(base + 3));
    c.mppBw[b] = static_cast<float>(s.get(base + 4));
  }
  c.mppHpf = static_cast<float>(s.get(P_MPP_HPF));
  c.mppLpf = static_cast<float>(s.get(P_MPP_LPF));
  return c;
}

} // namespace eqs
