// EQ Suite — REAPER TCP/MCP embedded layout
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The control set changes with the selected EQ model, just like the main
// panel: global options, the interactive response curve, the model's own
// knobs/faders/pills, then output/mix/meters.  Narrow MCP strips scroll.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "params.hpp"

namespace eqs {
namespace embed {

enum class Kind { Knob, Pill, Fader, Curve };
constexpr double kListThreshold = 140.0;

struct Cell {
  Kind kind = Kind::Knob;
  uint32_t param = 0;
  const char* label = "";
  double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
struct Section { const char* title = ""; double x = 0.0, y = 0.0, w = 0.0, h = 0.0; };
struct Rect { double x = 0.0, y = 0.0, w = 0.0, h = 0.0; };
struct Layout {
  double width = 0.0, height = 0.0;
  double pad = 0.0, headY = 0.0, headH = 0.0, innerX = 0.0, innerW = 0.0;
  double boxX = 0.0, boxW = 0.0, secHeadH = 0.0, pillH = 0.0, rowGap = 0.0;
  double boxPad = 0.0, knobH = 0.0, faderH = 0.0;
  bool listMode = false;
  int model = 0;
  Rect powerRect, meterRect;
  std::vector<Cell> cells;
  std::vector<Section> sections;
};

inline double clampd(double v, double lo, double hi) {
  return std::max(lo, std::min(v, hi));
}

struct RowItem { Kind kind; uint32_t param; const char* label; };

struct Plan {
  const char* title = "";
  std::vector<RowItem> knobs;
  std::vector<RowItem> pills;
  std::vector<RowItem> faders;
  int fadersPerRowGrid = 5;
};

inline Plan makePlan(int model) {
  Plan p;
  const int m = std::clamp(model, 0, 7);
  p.title = kModelLabels[m];
  auto K = [&](uint32_t id, const char* label) {
    p.knobs.push_back({Kind::Knob, id, label});
  };
  auto T = [&](uint32_t id, const char* label) {
    p.pills.push_back({Kind::Pill, id, label});
  };
  auto F = [&](uint32_t id, const char* label) {
    p.faders.push_back({Kind::Fader, id, label});
  };
  switch (m) {
    case 0: { // API 560
      const char* names[10] = {"31", "63", "125", "250", "500",
                               "1K", "2K", "4K",  "8K",  "16K"};
      for (int i = 0; i < 10; ++i) F(P_560_31 + i, names[i]);
      p.fadersPerRowGrid = 5;
      break;
    }
    case 1: // Pultec EQP-1A
      K(P_PULTEC_LOW_FREQ, "LO FREQ"); K(P_PULTEC_LOW_BOOST, "LO BOOST");
      K(P_PULTEC_LOW_CUT, "LO ATTEN"); K(P_PULTEC_BANDWIDTH, "BANDWIDTH");
      K(P_PULTEC_HIGH_FREQ, "HI FREQ"); K(P_PULTEC_HIGH_BOOST, "HI BOOST");
      K(P_PULTEC_HIGH_CUT_FREQ, "ATTEN SEL"); K(P_PULTEC_HIGH_CUT, "HI ATTEN");
      break;
    case 2: // SSL 4000 G
      K(P_SSL_LF_FREQ, "LF FREQ"); K(P_SSL_LF_GAIN, "LF GAIN");
      K(P_SSL_LMF_FREQ, "LMF FREQ"); K(P_SSL_LMF_GAIN, "LMF GAIN");
      K(P_SSL_LMF_Q, "LMF Q"); K(P_SSL_HMF_FREQ, "HMF FREQ");
      K(P_SSL_HMF_GAIN, "HMF GAIN"); K(P_SSL_HMF_Q, "HMF Q");
      K(P_SSL_HF_FREQ, "HF FREQ"); K(P_SSL_HF_GAIN, "HF GAIN");
      K(P_SSL_HPF, "HPF"); K(P_SSL_LPF, "LPF");
      T(P_SSL_LF_BELL, "LF BELL"); T(P_SSL_LMF_DIV3, "LMF /3");
      T(P_SSL_HMF_MUL3, "HMF x3"); T(P_SSL_HF_BELL, "HF BELL");
      break;
    case 3: // Neve 1073
      K(P_1073_HPF, "HPF"); K(P_1073_LOW_FREQ, "LOW FREQ");
      K(P_1073_LOW_GAIN, "LOW GAIN"); K(P_1073_MID_FREQ, "MID FREQ");
      K(P_1073_MID_GAIN, "MID GAIN"); K(P_1073_HIGH_GAIN, "HIGH GAIN");
      K(P_1073_DRIVE, "DRIVE");
      T(P_1073_XFMR, "XFMR");
      break;
    case 4: // Maag EQ4
      K(P_MAAG_SUB, "SUB 10"); K(P_MAAG_40, "40"); K(P_MAAG_160, "160");
      K(P_MAAG_650, "650"); K(P_MAAG_2500, "2.5K");
      K(P_MAAG_AIR_FREQ, "AIR FREQ"); K(P_MAAG_AIR_GAIN, "AIR GAIN");
      break;
    case 5: // Neve 88R
      K(P_88R_HPF, "HPF"); K(P_88R_LPF, "LPF");
      K(P_88R_LF_FREQ, "LF FREQ"); K(P_88R_LF_GAIN, "LF GAIN");
      K(P_88R_LMF_FREQ, "LMF FREQ"); K(P_88R_LMF_GAIN, "LMF GAIN");
      K(P_88R_LMF_Q, "LMF Q"); K(P_88R_HMF_FREQ, "HMF FREQ");
      K(P_88R_HMF_GAIN, "HMF GAIN"); K(P_88R_HMF_Q, "HMF Q");
      K(P_88R_HF_FREQ, "HF FREQ"); K(P_88R_HF_GAIN, "HF GAIN");
      T(P_88R_LF_SHELF, "LF SHLF"); T(P_88R_LF_HIQ, "LF HI-Q");
      T(P_88R_HF_SHELF, "HF SHLF"); T(P_88R_HF_HIQ, "HF HI-Q");
      break;
    case 6: // API 550A
      K(P_550A_LF_FREQ, "LF FREQ"); K(P_550A_LF_GAIN, "LF GAIN");
      K(P_550A_MF_FREQ, "MF FREQ"); K(P_550A_MF_GAIN, "MF GAIN");
      K(P_550A_HF_FREQ, "HF FREQ"); K(P_550A_HF_GAIN, "HF GAIN");
      T(P_550A_LF_SHELF, "LF SHLF"); T(P_550A_HF_SHELF, "HF SHLF");
      T(P_550A_BP, "BANDPASS");
      break;
    default: { // Manley Massive Passive
      // Mode and shelf pills for each band (labels are short band tags).
      static const char* modeLabels[4] = {"B1 MODE", "B2 MODE", "B3 MODE",
                                          "B4 MODE"};
      static const char* shelfLabels[4] = {"B1 SHAPE", "B2 SHAPE", "B3 SHAPE",
                                           "B4 SHAPE"};
      for (int b = 0; b < 4; ++b) {
        const uint32_t base = P_MPP1_MODE + static_cast<uint32_t>(b) * 5u;
        p.pills.push_back({Kind::Pill, base + 0, modeLabels[b]});
      }
      for (int b = 0; b < 4; ++b) {
        const uint32_t base = P_MPP1_MODE + static_cast<uint32_t>(b) * 5u;
        K(base + 1, "FREQ"); K(base + 2, "GAIN"); K(base + 4, "BANDWIDTH");
      }
      for (int b = 0; b < 4; ++b) {
        const uint32_t base = P_MPP1_MODE + static_cast<uint32_t>(b) * 5u;
        p.pills.push_back({Kind::Pill, base + 3, shelfLabels[b]});
      }
      K(P_MPP_HPF, "HPF"); K(P_MPP_LPF, "LPF");
      break;
    }
  }
  return p;
}

inline void fillHeader(Layout& L, double W, double H) {
  L.width = W;
  L.pad = clampd(W * 0.035, 3.0, 9.0);
  L.innerX = L.pad;
  L.innerW = std::max(10.0, W - 2.0 * L.pad - 9.0);
  L.headY = L.pad * 0.6;
  L.headH = clampd(H * 0.040, 22.0, 30.0);
  L.powerRect = {L.innerX, L.headY, L.headH, L.headH};
}

inline void addKnobRow(Layout& L, double cx, double cellW, double& ry,
                       double rowH, double rowGap,
                       std::initializer_list<RowItem> items) {
  int idx = 0;
  for (const RowItem& it : items) {
    const double cellX = cx + idx * cellW;
    L.cells.push_back({Kind::Knob, it.param, it.label, cellX, ry, cellW, rowH});
    ++idx;
  }
  ry += rowH + rowGap;
}

inline void addPillRow(Layout& L, double cx, double cw, double W, double& ry,
                       double pillH, double rowGap,
                       std::initializer_list<RowItem> items) {
  const int n = static_cast<int>(items.size());
  const double gap = clampd(W * 0.008, 1.0, 2.0);
  const double pw = (cw - gap * (n - 1)) / std::max(1, n);
  int idx = 0;
  for (const RowItem& it : items) {
    L.cells.push_back({Kind::Pill, it.param, it.label,
                       cx + idx * (pw + gap), ry, pw, pillH});
    ++idx;
  }
  ry += pillH + rowGap;
}

inline void addFaderRow(Layout& L, double cx, double cw, double& ry,
                        double rowH, double rowGap,
                        const std::vector<RowItem>& items, int perRow) {
  perRow = std::max(1, perRow);
  for (size_t i = 0; i < items.size(); i += static_cast<size_t>(perRow)) {
    const int n = static_cast<int>(
        std::min(static_cast<size_t>(perRow), items.size() - i));
    const double gap = 2.0;
    const double fw = (cw - gap * (n - 1)) / perRow;
    for (int k = 0; k < n; ++k) {
      const RowItem& it = items[i + static_cast<size_t>(k)];
      L.cells.push_back({Kind::Fader, it.param, it.label,
                         cx + k * (fw + gap), ry, fw, rowH});
    }
    ry += rowH + rowGap;
  }
}

inline Layout buildGridLayout(double W, double viewH, int model) {
  Layout L;
  fillHeader(L, W, viewH);
  L.listMode = false;
  L.model = model;
  const Plan plan = makePlan(model);
  const int nKnobs = static_cast<int>(plan.knobs.size());
  const int nPills = static_cast<int>(plan.pills.size());
  const int nFaders = static_cast<int>(plan.faders.size());
  const int knobRows = (nKnobs + 2) / 3;
  const int pillRows = (nPills + 2) / 3;
  const int faderRows =
      (nFaders + plan.fadersPerRowGrid - 1) / std::max(1, plan.fadersPerRowGrid);
  const int strips = 1;
  const int sections = 4;
  const double secHeadH = clampd(W * 0.075, 11.0, 16.0);
  const double rowGap = clampd(W * 0.012, 1.0, 2.5);
  const double boxPad = clampd(W * 0.02, 1.0, 3.0);
  const double sectionGap = clampd(W * 0.02, 2.0, 4.0);
  const double desiredKnob = clampd(W * 0.21, 26.0, 40.0);
  const double faderHeight = clampd(W * 0.55, 60.0, 96.0);
  const double curveH = clampd(W * 0.42, 80.0, 140.0);
  const double bodyTop0 = L.headY + L.headH + L.pad * 0.5;
  const double natural =
      bodyTop0 + strips * 18.0 + sections * secHeadH +
      (sections - 1) * sectionGap + 2 * sections * boxPad +
      (strips + knobRows + pillRows + faderRows + 2) * rowGap +
      knobRows * desiredKnob + faderRows * faderHeight + curveH +
      clampd(W * 0.65, 80.0, 150.0) + L.pad;
  const double H = std::max(viewH, natural);
  L.height = H;
  const double bodyTop = L.headY + L.headH + L.pad * 0.5;
  const double bodyH = std::max(20.0, H - L.pad - bodyTop);
  L.secHeadH = secHeadH;
  L.pillH = clampd(H * 0.032, 20.0, 24.0);
  L.rowGap = rowGap;
  L.boxPad = boxPad;
  L.boxX = L.innerX;
  L.boxW = L.innerW;
  const double fixed = faderRows * faderHeight + 2 * sections * boxPad +
                       sections * secHeadH + (sections - 1) * sectionGap +
                       (strips + pillRows + 2) * L.rowGap +
                       (strips + pillRows + 2) * L.pillH + curveH;
  double knobH = (bodyH - fixed) / std::max(1, knobRows);
  if (knobH < 20.0) knobH = 20.0;
  if (knobH > 54.0) knobH = 54.0;
  double faderH = bodyH - fixed - knobRows * knobH;
  if (faderH < 40.0) {
    faderH = 40.0;
    L.height = bodyTop + fixed + knobRows * knobH + faderH + L.pad;
  }
  L.knobH = knobH;
  L.faderH = faderH;

  const double cx = L.boxX + L.boxPad;
  const double cw = L.boxW - 2.0 * L.boxPad;
  const double cellW = cw / 3.0;
  double y = bodyTop;
  auto section = [&](const char* title, double height) {
    Section s;
    s.title = title;
    s.x = L.boxX;
    s.y = y;
    s.w = L.boxW;
    s.h = height;
    L.sections.push_back(s);
    const double rowY = y + L.secHeadH + L.boxPad;
    y += height + sectionGap;
    return rowY;
  };

  // GLOBAL
  {
    const double h = L.secHeadH + 2 * L.boxPad + L.pillH;
    double ry = section("GLOBAL", h);
    addPillRow(L, cx, cw, W, ry, L.pillH, L.rowGap,
               {{Kind::Pill, P_MODEL, ""},
                {Kind::Pill, P_OVERSAMPLE, "OS"},
                {Kind::Pill, P_AUTO_GAIN, "AUTO GAIN"}});
  }
  // CURVE
  {
    const double h = L.secHeadH + 2 * L.boxPad + curveH;
    double ry = section("RESPONSE", h);
    L.cells.push_back({Kind::Curve, 0xffffffffu, "CURVE", cx, ry, cw, curveH});
  }
  // MODEL
  {
    const double h = L.secHeadH + 2 * L.boxPad + knobRows * L.knobH +
                     faderRows * faderHeight + pillRows * L.pillH +
                     (knobRows + faderRows + pillRows) * L.rowGap;
    double ry = section(plan.title, h);
    // Faders first for API 560.
    if (!plan.faders.empty()) {
      addFaderRow(L, cx, cw, ry, faderHeight, L.rowGap, plan.faders,
                  plan.fadersPerRowGrid);
    }
    for (int i = 0; i < nKnobs; i += 3) {
      std::vector<RowItem> items;
      for (int k = i; k < std::min(i + 3, nKnobs); ++k)
        items.push_back(plan.knobs[static_cast<size_t>(k)]);
      if (items.size() == 1)
        addKnobRow(L, cx, cellW, ry, L.knobH, L.rowGap, {items[0]});
      else if (items.size() == 2)
        addKnobRow(L, cx, cellW, ry, L.knobH, L.rowGap, {items[0], items[1]});
      else
        addKnobRow(L, cx, cellW, ry, L.knobH, L.rowGap,
                   {items[0], items[1], items[2]});
    }
    for (int i = 0; i < nPills; i += 3) {
      std::vector<RowItem> items;
      for (int k = i; k < std::min(i + 3, nPills); ++k)
        items.push_back(plan.pills[static_cast<size_t>(k)]);
      if (items.size() == 1)
        addPillRow(L, cx, cw, W, ry, L.pillH, L.rowGap, {items[0]});
      else if (items.size() == 2)
        addPillRow(L, cx, cw, W, ry, L.pillH, L.rowGap, {items[0], items[1]});
      else
        addPillRow(L, cx, cw, W, ry, L.pillH, L.rowGap,
                   {items[0], items[1], items[2]});
    }
  }
  // OUTPUT
  {
    const double h = L.secHeadH + 2 * L.boxPad + L.knobH + L.rowGap + L.faderH;
    double ry = section("OUTPUT", h);
    addKnobRow(L, cx, cellW, ry, L.knobH, L.rowGap,
               {{Kind::Knob, P_MIX, "MIX"}});
    const double faderW = cw * 0.50;
    L.cells.push_back(
        {Kind::Fader, P_OUTPUT, "OUTPUT", cx, ry, faderW, L.faderH});
    const double mg = clampd(W * 0.01, 1.0, 3.0);
    L.meterRect = {cx + faderW + mg, ry, cw - faderW - mg, L.faderH};
  }
  return L;
}

inline Layout buildListLayout(double W, double viewH, int model) {
  Layout L;
  fillHeader(L, W, viewH);
  L.listMode = true;
  L.model = model;
  const Plan plan = makePlan(model);
  const int nKnobs = static_cast<int>(plan.knobs.size());
  const int nPills = static_cast<int>(plan.pills.size());
  const int nFaders = static_cast<int>(plan.faders.size());
  const int pillRows = (nPills + 1) / 2;
  const int faderRows = (nFaders + 1) / 2;
  const int strips = 1;
  const int sections = 4;
  const double boxPad = clampd(W * 0.02, 1.0, 3.0);
  const double secHeadH = 12.0;
  const double rowGap = clampd(W * 0.015, 1.0, 2.0);
  const double sectionGap = clampd(W * 0.03, 2.0, 4.0);
  const double pillH = clampd(W * 0.24, 22.0, 26.0);
  const double baseRowH = clampd(W * 0.42, 28.0, 40.0);
  const double faderMin = clampd(W * 0.85, 52.0, 84.0);
  const double curveH = 96.0;
  const double bodyTop = L.headY + L.headH + L.pad * 0.5;
  const double fixed = sections * secHeadH + 2 * sections * boxPad +
                       (sections - 1) * sectionGap +
                       (strips + nKnobs + pillRows + faderRows) * rowGap +
                       curveH;
  const double natural = bodyTop + fixed + nKnobs * baseRowH +
                         faderRows * faderMin + strips * pillH +
                         pillRows * pillH + faderMin + 66.0 + L.pad;
  const double H = std::max(viewH, natural);
  L.height = H;
  L.boxX = L.innerX;
  L.boxW = L.innerW;
  L.secHeadH = secHeadH;
  L.pillH = pillH;
  L.rowGap = rowGap;
  L.boxPad = boxPad;
  L.knobH = baseRowH;
  L.faderH = faderMin;
  const double cx = L.boxX + L.boxPad;
  const double cw = L.boxW - 2.0 * L.boxPad;
  double y = bodyTop;
  auto section = [&](const char* title, double height) {
    Section s;
    s.title = title;
    s.x = L.boxX;
    s.y = y;
    s.w = L.boxW;
    s.h = height;
    L.sections.push_back(s);
    const double rowY = y + secHeadH + boxPad;
    y += height + sectionGap;
    return rowY;
  };
  {
    const double h = secHeadH + 2 * boxPad + 2.0 * pillH + rowGap;
    double ry = section("GLOBAL", h);
    const double gap = 2.0;
    const double modelW = (cw - gap) * 0.68;
    L.cells.push_back({Kind::Pill, P_MODEL, "", cx, ry, modelW, pillH});
    L.cells.push_back({Kind::Pill, P_OVERSAMPLE, "OS",
                       cx + modelW + gap, ry, cw - modelW - gap, pillH});
    ry += pillH + rowGap;
    L.cells.push_back(
        {Kind::Pill, P_AUTO_GAIN, "AUTO GAIN", cx, ry, cw, pillH});
  }
  {
    const double h = secHeadH + 2 * boxPad + curveH;
    double ry = section("RESPONSE", h);
    L.cells.push_back({Kind::Curve, 0xffffffffu, "CURVE", cx, ry, cw, curveH});
  }
  {
    const double h = secHeadH + 2 * boxPad + nKnobs * baseRowH +
                     faderRows * faderMin + pillRows * pillH +
                     (nKnobs + faderRows + pillRows) * rowGap;
    double ry = section(plan.title, h);
    if (!plan.faders.empty()) {
      addFaderRow(L, cx, cw, ry, faderMin, rowGap, plan.faders, 2);
    }
    for (int i = 0; i < nKnobs; ++i) {
      addKnobRow(L, cx, cw, ry, baseRowH, rowGap, {plan.knobs[static_cast<size_t>(i)]});
    }
    for (int i = 0; i < nPills; i += 2) {
      if (i + 1 < nPills) {
        addPillRow(L, cx, cw, W, ry, pillH, rowGap,
                   {plan.pills[static_cast<size_t>(i)],
                    plan.pills[static_cast<size_t>(i + 1)]});
      } else {
        addPillRow(L, cx, cw, W, ry, pillH, rowGap,
                   {plan.pills[static_cast<size_t>(i)]});
      }
    }
  }
  {
    const double meterH = 22.0;
    const double h = secHeadH + 2 * boxPad + baseRowH + rowGap + faderMin +
                     rowGap + meterH;
    double ry = section("OUTPUT", h);
    addKnobRow(L, cx, cw, ry, baseRowH, rowGap,
               {{Kind::Knob, P_MIX, "MIX"}});
    L.cells.push_back({Kind::Fader, P_OUTPUT, "OUTPUT", cx, ry, cw, faderMin});
    ry += faderMin + rowGap;
    L.meterRect = {cx, ry, cw, meterH};
  }
  return L;
}

inline Layout buildLayout(double W, double viewH, int model) {
  if (W < kListThreshold) return buildListLayout(W, viewH, model);
  return buildGridLayout(W, viewH, model);
}

inline bool scrollable(const Layout& L, double viewH) {
  return L.height > viewH + 0.5;
}

} // namespace embed
} // namespace eqs
