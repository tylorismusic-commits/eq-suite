// EQ Suite — REAPER embedded strip rendering test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "clap/embedded_ui.hpp"
#include "clap/reaper_embed.hpp"

using namespace eqs;

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

class FakeBitmap : public reaper::IBitmap {
public:
  FakeBitmap(int w, int h) : w_(w), h_(h), px_(static_cast<size_t>(w) * h, 0) {}
  unsigned int* getBits() override { return px_.data(); }
  int getWidth() override { return w_; }
  int getHeight() override { return h_; }
  int getRowSpan() override { return w_; }
  bool resize(int w, int h) override {
    w_ = w;
    h_ = h;
    px_.assign(static_cast<size_t>(w) * h, 0);
    return true;
  }
private:
  int w_, h_;
  std::vector<unsigned int> px_;
};
} // namespace

int main() {
  EmbeddedPanel panel;
  Shared shared;
  check(panel.handle(shared, reaper::WM_IS_SUPPORTED, nullptr, nullptr) == 1,
        "embedded UI advertises support");
  reaper::SizeHints hints{};
  hints.flags = 2; // MCP
  check(panel.handle(shared, reaper::WM_GETMINMAXINFO, nullptr, &hints) == 1 &&
            hints.preferred_aspect > 0,
        "embedded UI returns MCP size hints");

  for (int model = 0; model < 8; ++model) {
    shared.set(P_MODEL, static_cast<double>(model));
    for (auto size : {std::pair<int, int>{360, 240}, {90, 220}}) {
      FakeBitmap bitmap(size.first, size.second);
      reaper::DrawInfo info{};
      info.context = size.first > 140 ? 1 : 2;
      info.width = size.first;
      info.height = size.second;
      const auto res = panel.handle(shared, reaper::WM_PAINT, &bitmap, &info);
      unsigned int* bits = bitmap.getBits();
      bool nonzero = false;
      for (int i = 0; i < size.first * size.second; ++i) {
        if (bits[i] != 0) {
          nonzero = true;
          break;
        }
      }
      char label[128];
      std::snprintf(label, sizeof(label),
                    "embedded paint model %d at %dx%d", model, size.first,
                    size.second);
      check(res == 1 && nonzero, label);
    }
  }

  // Double-clicking empty background asks the host to open the full editor.
  FakeBitmap bmp(360, 240);
  reaper::DrawInfo info{};
  info.context = 1;
  info.width = 360;
  info.height = 240;
  panel.handle(shared, reaper::WM_PAINT, &bmp, &info);
  info.mouse_x = 350;
  info.mouse_y = 235;
  panel.handle(shared, reaper::WM_LBUTTONDBLCLK, nullptr, &info);
  check(panel.consumeOpenUi(), "double-click background requests the editor");

  // Pills/knob hit test: click the model pill in GLOBAL and verify it cycles.
  shared.set(P_MODEL, 0.0);
  EmbeddedPanel fresh;
  FakeBitmap b2(360, 240);
  reaper::DrawInfo d2{};
  d2.context = 1;
  d2.width = 360;
  d2.height = 240;
  fresh.handle(shared, reaper::WM_PAINT, &b2, &d2);
  const double modelBefore = shared.get(P_MODEL);
  // In the wide layout the GLOBAL model pill starts just under the section
  // header; click its centre once.
  d2.mouse_x = 90;
  d2.mouse_y = 57;
  fresh.handle(shared, reaper::WM_LBUTTONDOWN, nullptr, &d2);
  fresh.handle(shared, reaper::WM_LBUTTONUP, nullptr, &d2);
  check(shared.get(P_MODEL) != modelBefore,
        "clicking the model pill switches the embedded model");


  // Curve node interaction: drag frequency/gain, wheel Q, double-click reset.
  {
    Shared sc;
    sc.set(P_MODEL, 1.0); // Pultec
    EmbeddedPanel ep;
    FakeBitmap bmp2(360, 400);
    reaper::DrawInfo di{};
    di.context = 1;
    di.width = 360;
    di.height = 400;
    ep.handle(sc, reaper::WM_PAINT, &bmp2, &di);
    auto layout = embed::buildLayout(360, 400, 1);
    embed::Cell curve{};
    bool haveCurve = false;
    for (const auto& c : layout.cells) {
      if (c.kind == embed::Kind::Curve) { curve = c; haveCurve = true; }
    }
    check(haveCurve, "embedded layout exposes an interactive curve cell");
    if (haveCurve) {
      const auto r = embed_detail::curveRect(curve);
      std::vector<CurveNode> nodes;
      buildCurveNodes(controlsFrom(sc), nodes);
      int highBoost = -1;
      for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].gainParam == P_PULTEC_HIGH_BOOST) highBoost = static_cast<int>(i);
      }
      check(highBoost >= 0, "Pultec curve has a high boost node");
      if (highBoost >= 0) {
        const double x0 = embed_detail::curveFreqX(nodes[static_cast<size_t>(highBoost)].freq, r);
        const double y0 = embed_detail::curveDbY(nodes[static_cast<size_t>(highBoost)].gainDb, r);
        di.mouse_x = static_cast<int>(x0);
        di.mouse_y = static_cast<int>(y0);
        ep.handle(sc, reaper::WM_LBUTTONDOWN, nullptr, &di);
        const float targetFreq = 4000.0f;
        const float targetDb = 6.0f;
        di.mouse_x = static_cast<int>(embed_detail::curveFreqX(targetFreq, r));
        di.mouse_y = static_cast<int>(embed_detail::curveDbY(targetDb, r));
        ep.handle(sc, reaper::WM_MOUSEMOVE, nullptr, &di);
        ep.handle(sc, reaper::WM_LBUTTONUP, nullptr, &di);
        const int newFreq = static_cast<int>(std::lround(sc.get(P_PULTEC_HIGH_FREQ)));
        check(newFreq == 1 && sc.get(P_PULTEC_HIGH_BOOST) > 0.1,
              "dragging a curve node changes frequency and gain");
        // wheel over the new node changes Bandwidth / Q.
        const double bw0 = sc.get(P_PULTEC_BANDWIDTH);
        nodes.clear();
        buildCurveNodes(controlsFrom(sc), nodes);
        di.mouse_x = static_cast<int>(embed_detail::curveFreqX(nodes[static_cast<size_t>(highBoost)].freq, r));
        di.mouse_y = static_cast<int>(embed_detail::curveDbY(nodes[static_cast<size_t>(highBoost)].gainDb, r));
        di.mousewheel_amt = 240;
        const auto wheelRes = ep.handle(sc, reaper::WM_MOUSEWHEEL, nullptr, &di);
        check(wheelRes != 0 && sc.get(P_PULTEC_BANDWIDTH) < bw0 - 0.01,
              "wheel over a curve node changes Q/bandwidth");
        // double-click resets gain and bandwidth.
        ep.handle(sc, reaper::WM_LBUTTONDBLCLK, nullptr, &di);
        check(std::fabs(sc.get(P_PULTEC_HIGH_BOOST)) < 1e-9 &&
                  std::fabs(sc.get(P_PULTEC_BANDWIDTH) -
                            kParamSpecs[P_PULTEC_BANDWIDTH].def) < 1e-9,
              "double-click resets a curve node");
      }
    }
  }

  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
