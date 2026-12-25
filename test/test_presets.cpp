// EQ Suite — user preset and value-text tests
// SPDX-License-Identifier: GPL-3.0-or-later
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "params.hpp"
#include "presets.hpp"
#include "user_presets.hpp"
#include "value_text.hpp"

using namespace eqs;

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}
} // namespace

int main() {
  namespace fs = std::filesystem;
  const fs::path tmp = fs::temp_directory_path() /
                       ("eqsuite-preset-test-" +
                        std::to_string(static_cast<long long>(
                            std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(tmp);
  setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
  setenv("HOME", tmp.c_str(), 1);

  Shared s;
  s.set(P_MODEL, 3.0);
  s.set(P_1073_MID_GAIN, 0.8);
  s.set(P_1073_XFMR, 1.0);
  s.set(P_OUTPUT, 0.62);

  const fs::path dir = userPresetDir();
  check(dir == tmp / "EQSuite" / "presets", "presets live in ~/.config/EQSuite/presets");

  check(saveUserPreset(dir, "My 1073", s), "save user preset");
  auto list = loadUserPresets(dir);
  check(list.size() == 1 && list[0].name == "My 1073", "load sees the preset");
  check(!list.empty() && std::fabs(list[0].values[P_MODEL] - 3.0) < 1e-9 &&
            std::fabs(list[0].values[P_1073_MID_GAIN] - 0.8) < 1e-9 &&
            std::fabs(list[0].values[P_OUTPUT] - 0.62) < 1e-9,
        "preset round-trips every parameter");

  check(renameUserPreset(dir, "My 1073", "Renamed 1073", list[0].values),
        "rename user preset");
  list = loadUserPresets(dir);
  check(list.size() == 1 && list[0].name == "Renamed 1073",
        "renamed preset replaces the old file");
  check(deleteUserPreset(dir, "Renamed 1073"), "delete user preset");
  check(loadUserPresets(dir).empty(), "deleted preset is gone");

  // Export path helper.
  check(userPresetExportDir() == tmp / "Documents" / "EQ Suite Presets",
        "export folder is ~/Documents/EQ Suite Presets");

  // Factory banks: 5-8 presets per model and every preset names its model.
  int perModel[8] = {};
  for (int i = 0; i < kPresetCount; ++i) {
    if (kPresets[i].model >= 0 && kPresets[i].model < 8) {
      ++perModel[kPresets[i].model];
    }
    check(kPresets[i].name && *kPresets[i].name &&
              kPresets[i].category && *kPresets[i].category,
          "factory preset has name and category");
  }
  bool ok = true;
  for (int m = 0; m < 8; ++m) ok = ok && perModel[m] >= 5 && perModel[m] <= 8;
  check(ok, "five to eight factory presets per model");

  // Value formatting / parsing for every mapping family.
  check(formatParamValue(s, P_MODEL, 7.0) == "Parallel Passive",
        "model label formats");
  check(formatParamValue(s, P_OUTPUT, 0.5) == "+0.0 dB", "output formats as dB");
  check(formatParamValue(s, P_560_1K, 8.0) == "+8.0 dB", "API 560 formats dB");
  check(formatParamValue(s, P_550A_MF_GAIN, 10.0) == "+12.0 dB",
        "API 550A stepped gain formats dB");
  check(formatParamValue(s, P_MAAG_AIR_FREQ, 5.0) == "40k Hz",
        "Maag AIR frequency formats");
  check(formatParamValue(s, P_MPP1_MODE, 2.0) == "Cut",
        "Massive mode formats");
  double v = 0.0;
  check(parseParamValue(s, P_MODEL, "Passive Program", &v) && v == 1.0,
        "model name parses");
  check(parseParamValue(s, P_OUTPUT, "-6 dB", &v) && std::fabs(v - 0.25) < 1e-5,
        "output dB parses to normalised trim");
  check(parseParamValue(s, P_PULTEC_LOW_BOOST, "6.75 dB", &v) &&
            std::fabs(v - 5.0) < 1e-4,
        "Pultec low boost parses");
  check(parseParamValue(s, P_MAAG_AIR_GAIN, "10 dB", &v) &&
            std::fabs(v - 0.5) < 1e-4,
        "Maag air gain parses");
  check(parseParamValue(s, P_88R_LMF_FREQ, "1 kHz", &v), "Neve 88R frequency parses");
  check(parseParamValue(s, P_PULTEC_HIGH_FREQ, "16k", &v) && v == 6.0,
        "Pultec stepped frequency parses");

  std::error_code ec;
  fs::remove_all(tmp, ec);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
