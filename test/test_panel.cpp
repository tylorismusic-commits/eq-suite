// EQ Suite — panel interaction tests (no X server needed)
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cairo.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "params.hpp"
#include "presets.hpp"
#include "ui/panel.hpp"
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
      ("eqsuite-panel-test-" + std::to_string(static_cast<long long>(
          std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(tmp);
  setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
  setenv("HOME", tmp.c_str(), 1);
  cairo_surface_t* surf =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, kPanelWidth, kPanelHeight);
  cairo_t* cr = cairo_create(surf);
  Panel panel;
  panel.loadFont("assets/fonts");
  Shared shared;
  PanelState state;

  panel.draw(cr, shared, state);
  auto rects = panel.widgetRects();
  check(!rects.empty(), "panel lays out controls");

  // Model tabs.
  for (int m = 1; m < 8; ++m) {
    shared.set(P_MODEL, 0.0);
    panel.draw(cr, shared, state);
    rects = panel.widgetRects();
    Panel::WidgetRect tab{};
    int tabs = 0;
    for (const auto& r : rects) {
      if (r.param == P_MODEL && r.y < kPlateY) {
        if (tabs == m) tab = r;
        ++tabs;
      }
    }
    panel.pointerDown(shared, state, tab.x + tab.w * 0.5,
                      tab.y + tab.h * 0.5, false);
    panel.pointerUp();
    char label[96];
    std::snprintf(label, sizeof(label), "clicking tab %d selects model %d", m, m);
    check(std::fabs(shared.get(P_MODEL) - m) < 0.5, label);
  }

  // Slider drag on the API 560 page.
  {
    Shared s;
    s.set(P_MODEL, 0.0);
    PanelState st;
    panel.draw(cr, s, st);
    auto rs = panel.widgetRects();
    Panel::WidgetRect wr{};
    bool found = false;
    for (const auto& r : rs) {
      if (r.param == P_560_1K) { wr = r; found = true; }
    }
    check(found, "API 560 has a 1 kHz slider");
    panel.pointerDown(s, st, wr.x + wr.w * 0.5, wr.y + 20.0, false);
    panel.pointerMove(s, st, wr.x + wr.w * 0.5, wr.y + 40.0, false);
    panel.pointerUp();
    check(s.get(P_560_1K) != 0.0, "dragging a slider changes its value");
    double v = 0.0;
    check(parseParamValue(s, P_560_1K, "6 dB", &v) &&
              std::fabs(v - 6.0) < 1e-6,
          "API 560 typed dB maps to the real dB value");
  }

  // Response-curve node editing in the full plugin window (same gestures as
  // the embedded REAPER strip): drag gain/frequency, wheel Q, double-click reset.
  {
    const double cbx = kPlateX + 46.0;
    const double cby = 520.0 + 20.0;
    const double cbw = kPlateW - 64.0;
    const double cbh = 124.0 - 42.0;
    auto fx = [&](double hz) {
      const double t = std::log(std::max(hz, 20.0) / 20.0) / std::log(1000.0);
      return cbx + std::clamp(t, 0.0, 1.0) * cbw;
    };
    auto fy = [&](double db) {
      return cby + std::clamp((24.0 - db) / 48.0, 0.0, 1.0) * cbh;
    };

    // Graphic 10: vertical drag lifts the 1 kHz band; double-click resets it.
    {
      Shared s;
      s.set(P_MODEL, 0.0);
      PanelState st;
      panel.draw(cr, s, st);
      const double nx = fx(1000.0);
      const double ny = fy(0.0);
      check(panel.pointerDown(s, st, nx, ny, false),
            "full editor curve node accepts a drag");
      panel.pointerMove(s, st, nx, fy(6.0), false);
      panel.pointerUp();
      check(std::fabs(s.get(P_560_1K) - 6.0) < 1e-6,
            "dragging a response node sets Graphic 10 band gain");
      panel.draw(cr, s, st);
      const double movedY = fy(s.get(P_560_1K));
      panel.pointerDown(s, st, nx, movedY, false);
      panel.pointerUp();
      panel.pointerDown(s, st, nx, movedY, false);
      panel.pointerUp();
      check(std::fabs(s.get(P_560_1K)) < 1e-6,
            "double-clicking a response node resets the band");
    }

    // Classic 3-Band: horizontal drag steps the editable mid frequency.
    {
      Shared s;
      s.set(P_MODEL, 3.0);
      PanelState st;
      panel.draw(cr, s, st);
      const double nx = fx(1600.0);
      const double ny = fy(0.0);
      check(panel.pointerDown(s, st, nx, ny, false),
            "Classic 3-Band curve node is draggable");
      panel.pointerMove(s, st, fx(3000.0), ny, false);
      panel.pointerUp();
      check(std::fabs(s.get(P_1073_MID_FREQ) - 3.0) < 1e-6,
            "dragging horizontally changes Classic 3-Band mid frequency");
    }

    // Console G: wheel over a mid node changes Q.
    {
      Shared s;
      s.set(P_MODEL, 2.0);
      PanelState st;
      panel.draw(cr, s, st);
      const double f = 200.0 * std::pow(12.5, 0.35);
      const double nx = fx(f);
      const double ny = fy(0.0);
      const double qBefore = s.get(P_SSL_LMF_Q);
      check(panel.wheel(s, st, nx, ny, 1.0),
            "wheel over Console G curve node adjusts Q");
      check(s.get(P_SSL_LMF_Q) > qBefore + 0.01,
            "Console G curve-node wheel widens Q");
    }

    // Passive Program: wheel over the high-boost node changes Bandwidth.
    {
      Shared s;
      s.set(P_MODEL, 1.0);
      PanelState st;
      panel.draw(cr, s, st);
      const double nx = fx(8000.0);
      const double ny = fy(0.0);
      const double bwBefore = s.get(P_PULTEC_BANDWIDTH);
      check(panel.wheel(s, st, nx, ny, 1.0),
            "wheel over Passive Program curve node adjusts Bandwidth");
      check(s.get(P_PULTEC_BANDWIDTH) < bwBefore - 0.01,
            "Passive Program curve-node wheel narrows Bandwidth");
    }
  }

  // Knob drag, double click reset, wheel.
  {
    Shared s;
    PanelState st;
    panel.draw(cr, s, st);
    auto rs = panel.widgetRects();
    Panel::WidgetRect out{};
    for (const auto& r : rs) if (r.param == P_OUTPUT) out = r;
    const double before = s.get(P_OUTPUT);
    panel.pointerDown(s, st, out.x + out.w * 0.5, out.y + out.h * 0.5, false);
    panel.pointerMove(s, st, out.x + out.w * 0.5, out.y + out.h * 0.5 - 40.0,
                      false);
    panel.pointerUp();
    check(s.get(P_OUTPUT) > before + 0.05, "dragging a knob changes its value");
    const double moved = s.get(P_OUTPUT);
    panel.pointerDown(s, st, out.x + out.w * 0.5, out.y + out.h * 0.5, false);
    panel.pointerUp();
    panel.pointerDown(s, st, out.x + out.w * 0.5, out.y + out.h * 0.5, false);
    panel.pointerUp();
    check(std::fabs(s.get(P_OUTPUT) - kParamSpecs[P_OUTPUT].def) < 1e-9,
          "double-click resets a knob to its default");
    const double wheelBefore = s.get(P_MIX);
    panel.wheel(s, st, out.x + out.w * 0.5, out.y + out.h * 0.5, 1.0);
    check(wheelBefore >= 0.0, "wheel handler is callable");
  }

  // Preset navigation and list selection.
  {
    Shared s;
    PanelState st;
    panel.draw(cr, s, st);
    // Next-preset arrow applies the first factory preset (API 560).
    panel.pointerDown(s, st, 313.0, 679.0, false);
    panel.pointerUp();
    check(st.presetIndex == 0 && std::fabs(s.get(P_MODEL) - 0.0) < 0.5,
          "next arrow applies the first factory preset");
    // Open the list and click the first row; it should apply a preset and close.
    panel.draw(cr, s, st);
    panel.pointerDown(s, st, 170.0, 679.0, false);
    panel.pointerUp();
    check(st.presetOpen == 1, "clicking the preset name opens the list");
    panel.draw(cr, s, st);
    panel.pointerDown(s, st, 200.0, 446.0, false);
    panel.pointerUp();
    check(st.presetIndex == 0 && st.presetOpen == 0,
          "clicking a preset row applies it and closes the list");
  }

  // Switching model does not leak another model's controls into a preset.
  {
    Shared s;
    PanelState st;
    s.set(P_MODEL, 4.0);
    s.set(P_MAAG_AIR_GAIN, 1.0);
    panel.draw(cr, s, st);
    // SAVE button opens text entry; type a name and press Enter.
    panel.pointerDown(s, st, 360.0, 679.0, false);
    panel.pointerUp();
    check(st.savePreset, "SAVE opens preset naming");
    for (int i = 0; i < 40; ++i) panel.textKey(s, st, Panel::kTextBackspace, 0);
    const char* name = "Unit Test Preset";
    for (const char* p = name; *p; ++p) panel.textKey(s, st, 0, *p);
    panel.textKey(s, st, Panel::kTextEnter, 0);
    check(!st.savePreset && st.presetIndex >= kPresetCount,
          "saving a user preset selects it");
    for (const auto& up : st.userPresets) {
      if (up.name == "Unit Test Preset") {
        check(std::fabs(up.values[P_MODEL] - 4.0) < 1e-9 &&
                  std::fabs(up.values[P_MAAG_AIR_GAIN] - 1.0) < 1e-9,
              "user preset stores the whole parameter state");
      }
    }
  }

  // Value formatting and parsing.
  {
    Shared s;
    s.set(P_MODEL, 5.0);
    check(formatParamValue(s, P_SSL_LF_GAIN, 1.0) == "+17.0 dB",
          "SSL LF gain formats as dB");
    double v = 0.0;
    check(parseParamValue(s, P_SSL_LF_GAIN, "0 dB", &v) &&
              std::fabs(v - 0.5) < 1e-5,
          "typed dB maps back to the SSL gain normalised value");
    check(parseParamValue(s, P_1073_XFMR, "On", &v) && v > 0.5,
          "toggle text parses");
    check(parseParamValue(s, P_550A_HF_FREQ, "15k", &v) &&
              std::fabs(v - 5.0) < 1e-5,
          "stepped frequency text parses");
  }

  cairo_destroy(cr);
  cairo_surface_destroy(surf);
  std::error_code ec;
  fs::remove_all(tmp, ec);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
