// EQ Suite — panel.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/panel.hpp"

#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <X11/Xlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "dsp/curve_nodes.hpp"
#include "dsp/response.hpp"
#include "ui/skin.hpp"
#include "presets.hpp"
#include "value_text.hpp"

namespace eqs {

namespace {

constexpr double kPiD = 3.14159265358979323846;
constexpr double kHeaderH = 64.0;
constexpr double kFooterY = 644.0;

const Rgb kFooterInk{0.94, 0.95, 0.96};
const Rgb kFooterDim{0.70, 0.73, 0.77};

const char* const kTabLabels[] = {"GRAPHIC", "PASSIVE", "CONSOLE G",
                                  "CLASSIC", "AIR EQ", "4-BAND", "STEPPED",
                                  "PARALLEL"};

} // namespace

// ---------------------------------------------------------------------------
// Text / drawing basics
// ---------------------------------------------------------------------------
Panel::Panel() = default;

Panel::~Panel() {
  if (font_ && font_ != fallback_) cairo_font_face_destroy(font_);
  if (fallback_) cairo_font_face_destroy(fallback_);
  if (ftFace_) FT_Done_Face(static_cast<FT_Face>(ftFace_));
  if (ft_) FT_Done_FreeType(static_cast<FT_Library>(ft_));
}

void Panel::loadFont(const std::string& dir) {
  if (!fallback_) {
    fallback_ = cairo_toy_font_face_create(
        "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
  }
  font_ = fallback_;
  const std::string path = dir + "/Jost-ExtraBold.ttf";
  FT_Library lib = nullptr;
  if (FT_Init_FreeType(&lib) != 0) return;
  FT_Face face = nullptr;
  if (FT_New_Face(lib, path.c_str(), 0, &face) != 0) {
    FT_Done_FreeType(lib);
    return;
  }
  cairo_font_face_t* cf = cairo_ft_font_face_create_for_ft_face(face, 0);
  if (ftFace_) FT_Done_Face(static_cast<FT_Face>(ftFace_));
  if (ft_) FT_Done_FreeType(static_cast<FT_Library>(ft_));
  ft_ = lib;
  ftFace_ = face;
  font_ = cf;
}

void Panel::text(cairo_t* cr, const char* s, double x, double y, double size,
                 int align, double r, double g, double b, double a) const {
  if (!s || !*s) return;
  cairo_set_font_face(cr, font_ ? font_ : fallback_);
  cairo_set_font_size(cr, size);
  cairo_text_extents_t ext{};
  cairo_text_extents(cr, s, &ext);
  double px = x;
  if (align == 1) px -= ext.width * 0.5 + ext.x_bearing;
  else if (align == 2) px -= ext.width + ext.x_bearing;
  cairo_set_source_rgba(cr, r, g, b, a);
  cairo_move_to(cr, px, y);
  cairo_show_text(cr, s);
  cairo_new_path(cr);
}

double Panel::textWidth(cairo_t* cr, const char* s, double size) const {
  if (!s || !*s) return 0.0;
  cairo_set_font_face(cr, font_ ? font_ : fallback_);
  cairo_set_font_size(cr, size);
  cairo_text_extents_t ext{};
  cairo_text_extents(cr, s, &ext);
  return ext.width;
}

namespace {

void roundedRect(cairo_t* cr, double x, double y, double w, double h,
                 double r) {
  r = std::min(r, std::min(w, h) * 0.5);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -kPiD * 0.5, 0.0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0.0, kPiD * 0.5);
  cairo_arc(cr, x + r, y + h - r, r, kPiD * 0.5, kPiD);
  cairo_arc(cr, x + r, y + r, r, kPiD, kPiD * 1.5);
  cairo_close_path(cr);
}

void setRgb(cairo_t* cr, Rgb c, double a = 1.0) {
  cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

// Response-strip geometry shared by drawing and curve-node interaction.
struct CurveBox {
  double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
CurveBox curveBox() {
  return {kPlateX + 46.0, 520.0 + 20.0, kPlateW - 46.0 - 18.0,
          124.0 - 20.0 - 22.0};
}
double curveFreqX(double hz, const CurveBox& r) {
  const double t = std::log(std::max(hz, 20.0) / 20.0) / std::log(1000.0);
  return r.x + std::clamp(t, 0.0, 1.0) * r.w;
}
double curveDbY(double db, const CurveBox& r) {
  const double t = std::clamp((24.0 - db) / 48.0, 0.0, 1.0);
  return r.y + t * r.h;
}
float curveFreqAt(double x, const CurveBox& r) {
  const double t = std::clamp((x - r.x) / std::max(1.0, r.w), 0.0, 1.0);
  return static_cast<float>(20.0 * std::pow(1000.0, t));
}
float curveDbAt(double y, const CurveBox& r) {
  const double t = std::clamp((y - r.y) / std::max(1.0, r.h), 0.0, 1.0);
  return static_cast<float>(24.0 - t * 48.0);
}

double knobAngle(double f) {
  return (135.0 + 270.0 * std::min(std::max(f, 0.0), 1.0)) * kPiD / 180.0;
}

void drawScrew(cairo_t* cr, double x, double y, const Skin& skin) {
  cairo_arc(cr, x, y, 5.5, 0, 2 * kPiD);
  setRgb(cr, skin.screw);
  cairo_fill(cr);
  cairo_arc(cr, x, y, 4.0, 0, 2 * kPiD);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.25);
  cairo_fill(cr);
  cairo_set_line_width(cr, 1.4);
  setRgb(cr, mix(skin.screw, {0, 0, 0}, 0.45));
  cairo_move_to(cr, x - 3.1, y - 1.6);
  cairo_line_to(cr, x + 3.1, y + 1.6);
  cairo_stroke(cr);
}

} // namespace

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------
void Panel::buildLayout(const Shared& shared) {
  const int model = static_cast<int>(shared.get(P_MODEL) + 0.5);
  widgets_.clear();

  // Header model tabs and power.
  for (int i = 0; i < static_cast<int>(Model::Count); ++i) {
    Widget w;
    w.kind = Kind::Tab;
    w.param = P_MODEL;
    w.value = static_cast<double>(i);
    w.x = 140.0 + i * 112.0;
    w.y = 15.0;
    w.w = 108.0;
    w.h = 34.0;
    w.label = kTabLabels[i];
    widgets_.push_back(w);
  }
  {
    Widget w;
    w.kind = Kind::Power;
    w.param = P_ENABLED;
    w.x = 20.0;
    w.y = 16.0;
    w.w = 28.0;
    w.h = 28.0;
    w.r = 14.0;
    widgets_.push_back(w);
  }

  // Footer global controls.
  {
    Widget w;
    w.kind = Kind::Knob;
    w.param = P_OUTPUT;
    w.x = 575.0;
    w.y = 651.0;
    w.w = 34.0;
    w.h = 34.0;
    w.r = 17.0;
    w.label = "OUTPUT";
    w.accent = 4;
    widgets_.push_back(w);
  }
  {
    Widget w;
    w.kind = Kind::Knob;
    w.param = P_MIX;
    w.x = 643.0;
    w.y = 651.0;
    w.w = 34.0;
    w.h = 34.0;
    w.r = 17.0;
    w.label = "MIX";
    w.accent = 4;
    widgets_.push_back(w);
  }
  {
    Widget w;
    w.kind = Kind::Pill;
    w.param = P_AUTO_GAIN;
    w.x = 698.0;
    w.y = 664.0;
    w.w = 98.0;
    w.h = 30.0;
    w.label = "AUTO GAIN";
    widgets_.push_back(w);
  }
  {
    Widget w;
    w.kind = Kind::Pill;
    w.param = P_OVERSAMPLE;
    w.x = 802.0;
    w.y = 664.0;
    w.w = 88.0;
    w.h = 30.0;
    w.label = "OS";
    widgets_.push_back(w);
  }

  auto knob = [&](uint32_t param, const char* label, double cx, double cy,
                  double r, int accent = -1) {
    Widget w;
    w.kind = Kind::Knob;
    w.param = param;
    w.x = cx - r;
    w.y = cy - r;
    w.w = 2.0 * r;
    w.h = 2.0 * r;
    w.r = r;
    w.label = label;
    w.accent = accent;
    widgets_.push_back(w);
  };
  auto slider = [&](uint32_t param, const char* label, double cx, double y,
                    double sw, double sh) {
    Widget b;
    b.kind = Kind::Slider;
    b.param = param;
    b.x = cx - sw * 0.5;
    b.y = y;
    b.w = sw;
    b.h = sh;
    b.label = label;
    widgets_.push_back(b);
  };
  auto pill = [&](uint32_t param, const char* label, double cx, double cy,
                  double pw, double ph) {
    Widget b;
    b.kind = Kind::Pill;
    b.param = param;
    b.x = cx - pw * 0.5;
    b.y = cy - ph * 0.5;
    b.w = pw;
    b.h = ph;
    b.label = label;
    widgets_.push_back(b);
  };
  auto concentric = [&](uint32_t freqParam, uint32_t gainParam,
                        const char* label, double cx, double cy, double r) {
    Widget w;
    w.kind = Kind::Concentric;
    w.param = freqParam;
    w.param2 = gainParam;
    w.x = cx - r;
    w.y = cy - r;
    w.w = 2.0 * r;
    w.h = 2.0 * r;
    w.r = r;
    w.label = label;
    widgets_.push_back(w);
  };

  switch (model) {
    case 0: { // API 560: ten vertical faders
      const uint32_t ids[10] = {P_560_31, P_560_63, P_560_125, P_560_250,
                                P_560_500, P_560_1K, P_560_2K, P_560_4K,
                                P_560_8K, P_560_16K};
      const char* names[10] = {"31",   "63",   "125",  "250",  "500",
                               "1K",   "2K",   "4K",   "8K",   "16K"};
      for (int i = 0; i < 10; ++i) {
        slider(ids[i], names[i], 80.0 + i * 106.67, 148.0, 46.0, 332.0);
      }
      break;
    }
    case 1: { // Pultec EQP-1A
      knob(P_PULTEC_LOW_FREQ, "LOW FREQ", 150, 196, 34, 0);
      knob(P_PULTEC_LOW_BOOST, "LOW BOOST", 130, 360, 38, 0);
      knob(P_PULTEC_LOW_CUT, "LOW ATTEN", 280, 360, 38, 1);
      knob(P_PULTEC_BANDWIDTH, "BANDWIDTH", 455, 246, 38, 4);
      knob(P_PULTEC_HIGH_BOOST, "HIGH BOOST", 620, 360, 38, 2);
      knob(P_PULTEC_HIGH_CUT, "HIGH ATTEN", 770, 360, 38, 3);
      knob(P_PULTEC_HIGH_FREQ, "HIGH FREQ", 902, 196, 34, 2);
      knob(P_PULTEC_HIGH_CUT_FREQ, "ATTEN SEL", 1034, 196, 32, 3);
      break;
    }
    case 2: { // SSL 4000 G
      knob(P_SSL_LF_FREQ, "LF FREQ", 140, 212, 32, 0);
      knob(P_SSL_LF_GAIN, "LF GAIN", 140, 344, 32, 0);
      pill(P_SSL_LF_BELL, "LF BELL", 140, 440, 104, 28);
      knob(P_SSL_LMF_FREQ, "LMF FREQ", 342, 174, 30, 1);
      knob(P_SSL_LMF_GAIN, "LMF GAIN", 342, 284, 30, 1);
      knob(P_SSL_LMF_Q, "LMF Q", 342, 388, 27, 1);
      pill(P_SSL_LMF_DIV3, "LMF /3", 342, 470, 96, 28);
      knob(P_SSL_HMF_FREQ, "HMF FREQ", 548, 174, 30, 2);
      knob(P_SSL_HMF_GAIN, "HMF GAIN", 548, 284, 30, 2);
      knob(P_SSL_HMF_Q, "HMF Q", 548, 388, 27, 2);
      pill(P_SSL_HMF_MUL3, "HMF x3", 548, 470, 96, 28);
      knob(P_SSL_HF_FREQ, "HF FREQ", 752, 212, 32, 3);
      knob(P_SSL_HF_GAIN, "HF GAIN", 752, 344, 32, 3);
      pill(P_SSL_HF_BELL, "HF BELL", 752, 440, 104, 28);
      knob(P_SSL_HPF, "HPF", 958, 196, 34, 4);
      knob(P_SSL_LPF, "LPF", 958, 372, 34, 4);
      break;
    }
    case 3: { // Neve 1073
      knob(P_1073_HIGH_GAIN, "HIGH 12K", 196, 224, 46, 0);
      concentric(P_1073_MID_FREQ, P_1073_MID_GAIN, "MID", 480, 286, 62);
      concentric(P_1073_LOW_FREQ, P_1073_LOW_GAIN, "LOW", 760, 286, 62);
      knob(P_1073_HPF, "HPF", 964, 190, 36, 2);
      pill(P_1073_XFMR, "INPUT XFMR", 964, 314, 128, 30);
      knob(P_1073_DRIVE, "DRIVE", 964, 414, 30, 0);
      break;
    }
    case 4: { // Maag EQ4
      knob(P_MAAG_SUB, "SUB 10", 112, 272, 38, 0);
      knob(P_MAAG_40, "40", 236, 272, 38, 0);
      knob(P_MAAG_160, "160", 360, 272, 38, 1);
      knob(P_MAAG_650, "650", 484, 272, 38, 2);
      knob(P_MAAG_2500, "2.5K", 608, 272, 38, 3);
      knob(P_MAAG_AIR_FREQ, "AIR BAND", 848, 190, 38, 4);
      knob(P_MAAG_AIR_GAIN, "AIR GAIN", 848, 352, 58, 0);
      break;
    }
    case 5: { // Neve 88R
      knob(P_88R_LF_FREQ, "LF FREQ", 130, 186, 31, 0);
      knob(P_88R_LF_GAIN, "LF GAIN", 130, 302, 31, 0);
      pill(P_88R_LF_SHELF, "LF SHELF", 130, 382, 100, 26);
      pill(P_88R_LF_HIQ, "LF HI-Q", 130, 420, 100, 26);
      knob(P_88R_LMF_FREQ, "LMF FREQ", 340, 172, 30, 1);
      knob(P_88R_LMF_GAIN, "LMF GAIN", 340, 286, 30, 1);
      knob(P_88R_LMF_Q, "LMF Q", 340, 398, 29, 1);
      knob(P_88R_HMF_FREQ, "HMF FREQ", 550, 172, 30, 2);
      knob(P_88R_HMF_GAIN, "HMF GAIN", 550, 286, 30, 2);
      knob(P_88R_HMF_Q, "HMF Q", 550, 398, 29, 2);
      knob(P_88R_HF_FREQ, "HF FREQ", 760, 186, 31, 3);
      knob(P_88R_HF_GAIN, "HF GAIN", 760, 302, 31, 3);
      pill(P_88R_HF_SHELF, "HF SHELF", 760, 382, 100, 26);
      pill(P_88R_HF_HIQ, "HF HI-Q", 760, 420, 100, 26);
      knob(P_88R_HPF, "HPF", 966, 196, 33, 4);
      knob(P_88R_LPF, "LPF", 966, 372, 33, 4);
      break;
    }
    case 6: { // API 550A: three concentric stepped knobs
      concentric(P_550A_LF_FREQ, P_550A_LF_GAIN, "LOW", 206, 286, 82);
      concentric(P_550A_MF_FREQ, P_550A_MF_GAIN, "MID", 556, 286, 82);
      concentric(P_550A_HF_FREQ, P_550A_HF_GAIN, "HIGH", 906, 286, 82);
      pill(P_550A_LF_SHELF, "LF SHELF", 206, 444, 126, 30);
      pill(P_550A_BP, "BANDPASS", 556, 444, 130, 30);
      pill(P_550A_HF_SHELF, "HF SHELF", 906, 444, 126, 30);
      break;
    }
    default: { // Manley Massive Passive
      const uint32_t base = P_MPP1_MODE;
      const char* names[4] = {"BAND 1  LOW", "BAND 2  LOW-MID",
                              "BAND 3  HIGH-MID", "BAND 4  HIGH"};
      const double cx[4] = {132.0, 350.0, 568.0, 786.0};
      for (int b = 0; b < 4; ++b) {
        const uint32_t p = base + static_cast<uint32_t>(b) * 5u;
        (void)names[b];
        pill(p + 0, "MODE", cx[b], 122, 128, 28);
        pill(p + 3, "SHAPE", cx[b], 158, 128, 26);
        knob(p + 1, "FREQ", cx[b], 252, 40, b);
        knob(p + 2, "GAIN", cx[b] - 48, 390, 32, b);
        knob(p + 4, "BANDWIDTH", cx[b] + 48, 390, 32, 4);
      }
      knob(P_MPP_HPF, "HIGH PASS", 980, 196, 40, 4);
      knob(P_MPP_LPF, "LOW PASS", 980, 386, 40, 4);
      break;
    }
  }
  layoutModel_ = model;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void Panel::draw(cairo_t* cr, const Shared& shared, const PanelState& state) {
  const int model = std::clamp(static_cast<int>(shared.get(P_MODEL) + 0.5), 0,
                               static_cast<int>(Model::Count) - 1);
  if (layoutModel_ != model) buildLayout(shared);
  Skin skin = skins(model);

  // Whole window background.
  cairo_pattern_t* bg = cairo_pattern_create_linear(0, 0, 0, kPanelHeight);
  cairo_pattern_add_color_stop_rgb(bg, 0.0, 0.075, 0.085, 0.10);
  cairo_pattern_add_color_stop_rgb(bg, 1.0, 0.035, 0.040, 0.050);
  cairo_set_source(cr, bg);
  cairo_paint(cr);
  cairo_pattern_destroy(bg);

  // Header bar.
  cairo_rectangle(cr, 0, 0, kPanelWidth, kHeaderH);
  cairo_set_source_rgb(cr, skin.headerBg.r, skin.headerBg.g, skin.headerBg.b);
  cairo_fill(cr);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
  cairo_rectangle(cr, 0, 0, kPanelWidth, 1);
  cairo_fill(cr);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
  cairo_rectangle(cr, 0, kHeaderH - 1, kPanelWidth, 1);
  cairo_fill(cr);

  const double headerLuma = 0.299 * skin.headerBg.r + 0.587 * skin.headerBg.g +
                            0.114 * skin.headerBg.b;
  const Rgb ink = headerLuma < 0.38 ? Rgb{0.94, 0.93, 0.90}
                                    : Rgb{0.08, 0.08, 0.09};
  text(cr, "EQ", 58, 37, 19, 0, ink.r, ink.g, ink.b);
  text(cr, "SUITE", 58, 52, 11, 0, ink.r, ink.g, ink.b, 0.72);
  cairo_set_source_rgba(cr, skin.tabOn.r, skin.tabOn.g, skin.tabOn.b, 0.85);
  cairo_rectangle(cr, 112, 14, 2, 36);
  cairo_fill(cr);

  for (const Widget& w : widgets_) {
    if (w.kind == Kind::Tab) {
      const bool on = std::fabs(shared.get(P_MODEL) - w.value) < 0.5;
      roundedRect(cr, w.x, w.y, w.w, w.h, 5.0);
      setRgb(cr, on ? skin.tabOn : skin.tabOff, on ? 1.0 : 0.85);
      cairo_fill_preserve(cr);
      setRgb(cr, on ? skin.tabOn : mix(skin.tabOff, {0, 0, 0}, 0.35), 0.9);
      cairo_set_line_width(cr, 1.0);
      cairo_stroke(cr);
      const double fs = std::min(11.0, 150.0 / std::max(1.0, textWidth(cr, w.label, 11.0)));
      text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + fs * 0.36,
           std::max(7.0, fs), 1,
           on ? skin.tabTextOn.r : skin.tabTextOff.r,
           on ? skin.tabTextOn.g : skin.tabTextOff.g,
           on ? skin.tabTextOn.b : skin.tabTextOff.b);
    } else if (w.kind == Kind::Power) {
      // Same top-left circular power button as Comp Suite.
      const bool on = shared.get(P_ENABLED) > 0.5;
      const double px = w.x + w.w * 0.5;
      const double py = w.y + w.h * 0.5;
      const double r = w.r;
      cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
      cairo_arc(cr, px, py + 1.0, r + 1.0, 0, 2 * kPiD);
      cairo_fill(cr);
      cairo_pattern_t* pw =
          cairo_pattern_create_linear(0, py - r, 0, py + r);
      cairo_pattern_add_color_stop_rgb(pw, 0.0, 0.22, 0.23, 0.26);
      cairo_pattern_add_color_stop_rgb(pw, 1.0, 0.09, 0.10, 0.12);
      cairo_arc(cr, px, py, r, 0, 2 * kPiD);
      cairo_set_source(cr, pw);
      cairo_fill(cr);
      cairo_pattern_destroy(pw);
      cairo_set_line_width(cr, 1.0);
      cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.18);
      cairo_arc(cr, px, py, r - 0.5, 0, 2 * kPiD);
      cairo_stroke(cr);
      if (on) {
        cairo_set_source_rgba(cr, 0.30, 0.78, 1.0, 0.25);
        cairo_set_line_width(cr, 4.5);
        cairo_new_path(cr);
        cairo_arc(cr, px, py, 7, -kPiD / 2 + 0.6, -kPiD / 2 + 2 * kPiD - 0.6);
        cairo_stroke(cr);
      }
      setRgb(cr, on ? Rgb{0.42, 0.88, 1.0} : Rgb{0.44, 0.46, 0.50});
      cairo_set_line_width(cr, 2.2);
      cairo_new_path(cr);
      cairo_arc(cr, px, py, 7, -kPiD / 2 + 0.6, -kPiD / 2 + 2 * kPiD - 0.6);
      cairo_stroke(cr);
      cairo_move_to(cr, px, py - 9);
      cairo_line_to(cr, px, py - 1);
      cairo_stroke(cr);
    }
  }

  // Faceplate.
  cairo_save(cr);
  roundedRect(cr, kPlateX, kPlateY, kPlateW, kPlateH, 8.0);
  cairo_pattern_t* plate = cairo_pattern_create_linear(0, kPlateY, 0,
                                                       kPlateY + kPlateH);
  cairo_pattern_add_color_stop_rgb(plate, 0.0, skin.bodyTop.r, skin.bodyTop.g,
                                   skin.bodyTop.b);
  cairo_pattern_add_color_stop_rgb(plate, 1.0, skin.bodyBottom.r,
                                   skin.bodyBottom.g, skin.bodyBottom.b);
  cairo_set_source(cr, plate);
  cairo_fill_preserve(cr);
  cairo_pattern_destroy(plate);
  setRgb(cr, skin.plateEdge, 0.95);
  cairo_set_line_width(cr, 1.2);
  cairo_stroke(cr);
  cairo_save(cr);
  roundedRect(cr, kPlateX, kPlateY, kPlateW, kPlateH, 8.0);
  cairo_clip(cr);
  cairo_pattern_t* hi = cairo_pattern_create_linear(kPlateX, 0,
                                                    kPlateX + kPlateW, 0);
  cairo_pattern_add_color_stop_rgba(hi, 0.0, 1, 1, 1, 0.10);
  cairo_pattern_add_color_stop_rgba(hi, 0.12, 1, 1, 1, 0.0);
  cairo_pattern_add_color_stop_rgba(hi, 0.88, 0, 0, 0, 0.0);
  cairo_pattern_add_color_stop_rgba(hi, 1.0, 0, 0, 0, 0.12);
  cairo_set_source(cr, hi);
  cairo_rectangle(cr, kPlateX, kPlateY, kPlateW, kPlateH);
  cairo_fill(cr);
  cairo_pattern_destroy(hi);
  cairo_restore(cr);

  drawScrew(cr, kPlateX + 18, kPlateY + 18, skin);
  drawScrew(cr, kPlateX + kPlateW - 18, kPlateY + 18, skin);
  drawScrew(cr, kPlateX + 18, kPlateY + kPlateH - 18, skin);
  drawScrew(cr, kPlateX + kPlateW - 18, kPlateY + kPlateH - 18, skin);

  // Plate caption and model-specific decorative markings.
  text(cr, skin.caption, kPlateX + 38, kPlateY + 28, 13, 0, skin.legend.r,
       skin.legend.g, skin.legend.b, 0.92);
  cairo_set_source_rgba(cr, skin.legendDim.r, skin.legendDim.g,
                        skin.legendDim.b, 0.40);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, kPlateX + 38, kPlateY + 36);
  cairo_line_to(cr, kPlateX + kPlateW - 38, kPlateY + 36);
  cairo_stroke(cr);

  if (model == 0) {
    const char* dbLabels[3] = {"+16", "0", "-16"};
    for (int i = 0; i < 3; ++i) {
      const double y = 156.0 + i * 150.0;
      text(cr, dbLabels[i], 42, y + 4, 9, 2, skin.legendDim.r,
           skin.legendDim.g, skin.legendDim.b, 0.9);
    }
  } else if (model == 4) {
    // SIGNAL / PEAK LEDs on the Maag faceplate.
    cairo_arc(cr, 1018, 176, 5, 0, 2 * kPiD);
    setRgb(cr, {0.22, 0.75, 0.38}, 0.9);
    cairo_fill(cr);
    text(cr, "SIGNAL", 1018, 198, 8, 1, skin.legendDim.r, skin.legendDim.g,
         skin.legendDim.b);
    text(cr, "PEAK", 1018, 230, 8, 1, skin.legendDim.r, skin.legendDim.g,
         skin.legendDim.b);
    cairo_arc(cr, 1018, 216, 5, 0, 2 * kPiD);
    setRgb(cr, {0.35, 0.10, 0.10}, 0.9);
    cairo_fill(cr);
  }

  for (const Widget& w : widgets_) {
    if (w.kind == Kind::Tab || w.kind == Kind::Power) continue;
    drawWidget(cr, w, shared, state);
  }

  if (editing_ && !editPreset_) drawTextEntry(cr, shared, state);
  cairo_restore(cr);

  // Curve display and footer.
  drawCurveStrip(cr, shared, model);
  drawFooter(cr, shared, state);

  if (state.presetOpen) drawPresetList(cr, shared, state);
  if (editing_ && editPreset_) drawTextEntry(cr, shared, state);

  if (!state.presetNotice.empty()) {
    const auto now = std::chrono::duration<double>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
    if (now < state.presetNoticeUntil) {
      roundedRect(cr, 640, 606, 400, 28, 5);
      cairo_set_source_rgba(cr, 0.05, 0.06, 0.08, 0.92);
      cairo_fill(cr);
      text(cr, state.presetNotice.c_str(), 840, 625, 10, 1, 0.93, 0.88, 0.68);
    }
  }
}

float outPeakForShared(const Shared& shared) {
  return shared.outPeakDb.load(std::memory_order_relaxed);
}

void Panel::drawWidget(cairo_t* cr, const Widget& w, const Shared& shared,
                       const PanelState& state) const {
  (void)state;
  const int model = std::clamp(static_cast<int>(shared.get(P_MODEL) + 0.5), 0,
                               static_cast<int>(Model::Count) - 1);
  const Skin& skin = skins(model);
  if (w.kind == Kind::Knob) {
    const ParamSpec& spec = kParamSpecs[w.param];
    const double value = shared.get(w.param);
    const double frac = spec.max > spec.min
                            ? (value - spec.min) / (spec.max - spec.min)
                            : 0.0;
    const std::string val = formatParamValue(shared, w.param, value);
    const double cx = w.x + w.w * 0.5;
    const double cy = w.y + w.h * 0.5;
    const int ticks = spec.stepped && spec.labels.count > 0
                          ? std::min(spec.labels.count, 17)
                          : 11;
    Rgb accent = w.accent >= 0 ? skin.accent[std::clamp(w.accent, 0, 4)]
                               : skin.knobCap;
    drawKnob(cr, cx, cy, w.r, frac, 0, 1, spec.stepped, ticks, w.accent,
             w.param, w.label, val.c_str());
    (void)accent;
  } else if (w.kind == Kind::Slider) {
    drawSlider(cr, w, shared.get(w.param), shared);
  } else if (w.kind == Kind::Pill) {
    drawPill(cr, w, shared);
  } else if (w.kind == Kind::Concentric) {
    drawConcentric(cr, w, shared);
  } else if (w.kind == Kind::Button) {
    roundedRect(cr, w.x, w.y, w.w, w.h, 4.0);
    setRgb(cr, skin.btnOff);
    cairo_fill_preserve(cr);
    setRgb(cr, mix(skin.btnOff, {0, 0, 0}, 0.35));
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    text(cr, w.label, w.x + w.w * 0.5, w.y + w.h * 0.5 + 3.5, 9, 1,
         skin.btnText.r, skin.btnText.g, skin.btnText.b);
  }
}

void Panel::drawKnob(cairo_t* cr, double cx, double cy, double r, double value,
                     double minV, double maxV, bool stepped, int tickCount,
                     int accent, uint32_t param, const char* label,
                     const char* valueText) const {
  (void)stepped;
  const int model = layoutModel_;
  const Skin& skin = skins(model);
  const bool footer = cy > kFooterY + 2.0;
  const double frac =
      maxV > minV ? std::min(std::max((value - minV) / (maxV - minV), 0.0), 1.0)
                  : 0.0;
  // Panel scale ticks.
  for (int i = 0; i < tickCount; ++i) {
    const double t = tickCount > 1 ? static_cast<double>(i) / (tickCount - 1) : 0.0;
    const double a = knobAngle(t);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.legendDim, 0.55);
    cairo_move_to(cr, cx + std::cos(a) * r * 1.10,
                  cy + std::sin(a) * r * 1.10);
    cairo_line_to(cr, cx + std::cos(a) * r * 1.20,
                  cy + std::sin(a) * r * 1.20);
    cairo_stroke(cr);
  }
  // Knob body.
  cairo_arc(cr, cx + 0.8, cy + 1.8, r * 1.02, 0, 2 * kPiD);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.28);
  cairo_fill(cr);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPiD);
  setRgb(cr, skin.knobSkirt);
  cairo_fill(cr);
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, skin.knobEdge, 0.35);
  cairo_arc(cr, cx, cy, r * 0.98, 0, 2 * kPiD);
  cairo_stroke(cr);
  // Hardware-accurate cap colours.
  Rgb capCol = skin.knobCap;
  if (model == 2) {
    capCol = skin.accent[std::clamp(accent, 0, 4)];
  } else if (model == 3) {
    if (param == P_1073_HIGH_GAIN || param == P_1073_MID_GAIN ||
        param == P_1073_LOW_GAIN) {
      capCol = skin.knobCap;
    } else {
      capCol = Rgb{0.12, 0.13, 0.15};
    }
  } else if (model == 4) {
    capCol = (param == P_MAAG_AIR_GAIN) ? skin.accent[0] : skin.knobCap;
  } else if (model == 6) {
    capCol = skin.knobCap;
  }
  // Vertical shading only: no fixed off-centre "ball" highlight.
  const Rgb hi = mix(capCol, {1, 1, 1}, 0.16);
  const Rgb lo = mix(capCol, {0, 0, 0}, 0.22);
  cairo_pattern_t* cap = cairo_pattern_create_linear(
      cx, cy - r * 0.82, cx, cy + r * 0.82);
  cairo_pattern_add_color_stop_rgb(cap, 0.0, hi.r, hi.g, hi.b);
  cairo_pattern_add_color_stop_rgb(cap, 0.55, capCol.r, capCol.g, capCol.b);
  cairo_pattern_add_color_stop_rgb(cap, 1.0, lo.r, lo.g, lo.b);
  cairo_new_path(cr);
  cairo_arc(cr, cx, cy, r * 0.80, 0, 2 * kPiD);
  cairo_set_source(cr, cap);
  cairo_fill(cr);
  cairo_pattern_destroy(cap);
  // Etched cap ring.
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, skin.knobEdge, 0.5);
  cairo_arc(cr, cx, cy, r * 0.80, 0, 2 * kPiD);
  cairo_stroke(cr);
  // Moving indicator line.
  const double a = knobAngle(frac);
  const Rgb indicator = contrastInk(capCol);
  cairo_set_line_width(cr, std::max(1.8, r * 0.14));
  setRgb(cr, indicator, 0.95);
  cairo_move_to(cr, cx + std::cos(a) * r * 0.24, cy + std::sin(a) * r * 0.24);
  cairo_line_to(cr, cx + std::cos(a) * r * 0.76, cy + std::sin(a) * r * 0.76);
  cairo_stroke(cr);

  const Rgb labelCol = footer ? Rgb{0.88, 0.90, 0.92} : skin.legend;
  const Rgb valueCol = footer ? Rgb{0.96, 0.97, 0.98}
                              : mix(skin.legend, skin.legendDim, 0.30);
  const double labelDy = footer ? 11.0 : 15.5;
  const double valueDy = footer ? 22.0 : 28.5;
  if (footer) {
    setRgb(cr, skin.knobSkirt);
    cairo_arc(cr, cx, cy, r, 0, 2 * kPiD);
    cairo_fill(cr);
    cairo_pattern_t* cap2 = cairo_pattern_create_linear(
        cx, cy - r * 0.82, cx, cy + r * 0.82);
    cairo_pattern_add_color_stop_rgb(cap2, 0.0, hi.r, hi.g, hi.b);
    cairo_pattern_add_color_stop_rgb(cap2, 1.0, lo.r, lo.g, lo.b);
    cairo_arc(cr, cx, cy, r * 0.80, 0, 2 * kPiD);
    cairo_set_source(cr, cap2);
    cairo_fill(cr);
    cairo_pattern_destroy(cap2);
    setRgb(cr, indicator, 0.95);
    cairo_set_line_width(cr, std::max(1.6, r * 0.14));
    cairo_move_to(cr, cx + std::cos(a) * r * 0.24, cy + std::sin(a) * r * 0.24);
    cairo_line_to(cr, cx + std::cos(a) * r * 0.76, cy + std::sin(a) * r * 0.76);
    cairo_stroke(cr);
  }
  text(cr, label ? label : "", cx, cy + r + labelDy, 9.2, 1, labelCol.r,
       labelCol.g, labelCol.b, 0.95);
  if (valueText && *valueText) {
    text(cr, valueText, cx, cy + r + valueDy, 8.8, 1, valueCol.r,
         valueCol.g, valueCol.b, 0.98);
  }
}

void Panel::drawSlider(cairo_t* cr, const Widget& w, double value,
                       const Shared& shared) const {
  const int model = layoutModel_;
  const Skin& skin = skins(model);
  const ParamSpec& spec = kParamSpecs[w.param];
  const double frac = (value - spec.min) / (spec.max - spec.min);
  const double cx = w.x + w.w * 0.5;
  const double top = w.y + 8.0;
  const double bottom = w.y + w.h - 18.0;
  const double thumbY = bottom - frac * (bottom - top);
  const double trackW = 8.0;
  // Track slot.
  roundedRect(cr, cx - trackW * 0.5, top, trackW, bottom - top, 4.0);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
  cairo_fill(cr);
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, skin.legendDim, 0.35);
  roundedRect(cr, cx - trackW * 0.5 + 0.5, top + 0.5, trackW - 1.0,
              bottom - top - 1.0, 4.0);
  cairo_stroke(cr);
  // Scale ticks and labels at center lines.
  const char* scaleLabels[13] = {"-12", "-10", "-8", "-6", "-4", "-2", "0",
                                 "+2",  "+4",  "+6", "+8", "+10", "+12"};
  for (int i = 0; i < 13; ++i) {
    const double y = bottom - (i / 12.0) * (bottom - top);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.legendDim, 0.65);
    cairo_move_to(cr, cx - 8.0, y);
    cairo_line_to(cr, cx - 12.0, y);
    cairo_stroke(cr);
    if (i % 2 == 0) {
      text(cr, scaleLabels[i], cx - 16.0, y + 3.0, 7.5, 2, skin.legendDim.r,
           skin.legendDim.g, skin.legendDim.b, 0.95);
    }
  }
  // Thumb.
  roundedRect(cr, cx - 15.0, thumbY - 11.0, 30.0, 22.0, 4.0);
  cairo_pattern_t* cap = cairo_pattern_create_linear(0, thumbY - 11.0, 0,
                                                     thumbY + 11.0);
  cairo_pattern_add_color_stop_rgb(cap, 0.0, skin.knobCap.r,
                                   skin.knobCap.g, skin.knobCap.b);
  cairo_pattern_add_color_stop_rgb(cap, 1.0, skin.knobSkirt.r,
                                   skin.knobSkirt.g, skin.knobSkirt.b);
  cairo_set_source(cr, cap);
  cairo_fill_preserve(cr);
  cairo_pattern_destroy(cap);
  setRgb(cr, skin.knobEdge, 0.9);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  cairo_set_source_rgba(cr, skin.accent[0].r, skin.accent[0].g,
                        skin.accent[0].b, 0.98);
  cairo_rectangle(cr, cx - 10.0, thumbY - 1.5, 20.0, 3.0);
  cairo_fill(cr);
  // Value above, frequency below.
  const std::string val = formatParamValue(shared, w.param, value);
  text(cr, val.c_str(), cx, w.y - 6.0, 9.0, 1, skin.legend.r, skin.legend.g,
       skin.legend.b);
  text(cr, w.label, cx, w.y + w.h - 2.0, 10.0, 1, skin.legend.r, skin.legend.g,
       skin.legend.b);
}

void Panel::drawPill(cairo_t* cr, const Widget& w, const Shared& shared) const {
  const int model = layoutModel_;
  const Skin& skin = skins(model);
  const ParamSpec& spec = kParamSpecs[w.param];
  const double value = shared.get(w.param);
  const bool on = spec.toggled ? value > 0.5
                               : std::fabs(value - spec.def) > 0.25;
  const std::string val = formatParamValue(shared, w.param, value);
  const bool isMppMode = (w.param == P_MPP1_MODE || w.param == P_MPP2_MODE ||
                          w.param == P_MPP3_MODE || w.param == P_MPP4_MODE);
  const bool isOs = w.param == P_OVERSAMPLE;
  Rgb fill = on ? skin.btnOn : skin.btnOff;
  if (isMppMode) {
    if (value > 0.5 && value < 1.5) fill = Rgb{0.20, 0.56, 0.32};
    else if (value > 1.5) fill = Rgb{0.74, 0.18, 0.14};
    else fill = skin.btnOff;
  } else if (isOs) {
    fill = skin.btnOff;
  } else if (spec.toggled && !on) {
    fill = skin.btnOff;
  }
  roundedRect(cr, w.x, w.y, w.w, w.h, 4.0);
  setRgb(cr, fill);
  cairo_fill_preserve(cr);
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, mix(fill, {0, 0, 0}, 0.35), 0.95);
  cairo_stroke(cr);
  if (luminance(fill) > 0.2) {
    cairo_set_source_rgba(cr, 1, 1, 1, 0.12);
    cairo_move_to(cr, w.x + 3.0, w.y + 1.0);
    cairo_line_to(cr, w.x + w.w - 3.0, w.y + 1.0);
    cairo_stroke(cr);
  }
  const Rgb ink = contrastInk(fill);
  const double cx = w.x + w.w * 0.5;
  if (isOs) {
    const std::string shown = "OS " + val;
    text(cr, shown.c_str(), cx, w.y + w.h * 0.5 + 3.4, 9.0, 1, ink.r, ink.g,
         ink.b);
  } else if (isMppMode || (w.label && *w.label)) {
    const std::string cap = isMppMode ? "MODE" : (w.label ? w.label : "");
    text(cr, cap.c_str(), cx, w.y + 11.0, 7.5, 1, ink.r, ink.g, ink.b, 0.86);
    text(cr, val.c_str(), cx, w.y + w.h - 4.2, 9.2, 1, ink.r, ink.g, ink.b,
         0.98);
  } else {
    text(cr, val.c_str(), cx, w.y + w.h * 0.5 + 3.4, 9.0, 1, ink.r, ink.g,
         ink.b);
  }
}

void Panel::drawConcentric(cairo_t* cr, const Widget& w,
                           const Shared& shared) const {
  const int model = layoutModel_;
  const Skin& skin = skins(model);
  const double cx = w.x + w.w * 0.5;
  const double cy = w.y + w.h * 0.5;
  const double R = w.r;
  const ParamSpec& outer = kParamSpecs[w.param];
  const ParamSpec& inner = kParamSpecs[w.param2];
  const double outV = shared.get(w.param);
  const double inV = shared.get(w.param2);
  const int n = outer.labels.count > 0
                    ? outer.labels.count
                    : static_cast<int>(outer.max - outer.min) + 1;
  const int selIndex = std::clamp(
      static_cast<int>(std::lround(outV - outer.min)), 0, std::max(0, n - 1));
  const Rgb ink = contrastInk(skin.bodyBottom);
  // Outer stepped frequency ring labels and ticks.
  for (int i = 0; i < n; ++i) {
    const double t = n > 1 ? static_cast<double>(i) / (n - 1) : 0.5;
    const double a = knobAngle(t);
    const bool lit = i == selIndex;
    cairo_set_line_width(cr, lit ? 2.2 : 1.0);
    setRgb(cr, lit ? skin.accent[0] : skin.legendDim, lit ? 1.0 : 0.55);
    cairo_move_to(cr, cx + std::cos(a) * R * 1.06,
                  cy + std::sin(a) * R * 1.06);
    cairo_line_to(cr, cx + std::cos(a) * R * 1.19,
                  cy + std::sin(a) * R * 1.19);
    cairo_stroke(cr);
    if (outer.labels.names && outer.labels.count > 0) {
      const char* lab = outer.labels.names[i];
      const double lr = R + 19.0;
      text(cr, lab, cx + std::cos(a) * lr, cy + std::sin(a) * lr + 2.5,
           lit ? 8.2 : 7.6, 1, lit ? skin.legend.r : skin.legendDim.r,
           lit ? skin.legend.g : skin.legendDim.g,
           lit ? skin.legend.b : skin.legendDim.b, lit ? 1.0 : 0.88);
    }
  }
  // Outer knob shell.
  cairo_arc(cr, cx + 0.7, cy + 1.6, R * 0.88, 0, 2 * kPiD);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.28);
  cairo_fill(cr);
  cairo_arc(cr, cx, cy, R * 0.86, 0, 2 * kPiD);
  setRgb(cr, skin.knobSkirt);
  cairo_fill(cr);
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, skin.knobEdge, 0.5);
  cairo_arc(cr, cx, cy, R * 0.86, 0, 2 * kPiD);
  cairo_stroke(cr);
  if (skin.knurled) {
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.knobEdge, 0.7);
    for (int i = 0; i < 32; ++i) {
      const double a = i * kPiD / 16.0;
      cairo_move_to(cr, cx + std::cos(a) * R * 0.79,
                    cy + std::sin(a) * R * 0.79);
      cairo_line_to(cr, cx + std::cos(a) * R * 0.86,
                    cy + std::sin(a) * R * 0.86);
      cairo_stroke(cr);
    }
  }
  const double of = outer.max > outer.min
                        ? (outV - outer.min) / (outer.max - outer.min)
                        : 0.0;
  const double oa = knobAngle(of);
  cairo_set_line_width(cr, std::max(2.0, R * 0.055));
  setRgb(cr, Rgb{0.94, 0.94, 0.92}, 0.95);
  cairo_move_to(cr, cx + std::cos(oa) * R * 0.56,
                cy + std::sin(oa) * R * 0.56);
  cairo_line_to(cr, cx + std::cos(oa) * R * 0.84,
                cy + std::sin(oa) * R * 0.84);
  cairo_stroke(cr);
  // Inner gain knob.
  const double rIn = R * 0.58;
  const Rgb capCol = (model == 3) ? skin.knobCap
                                   : (model == 6 ? skin.knobCap : skin.knobCap);
  cairo_arc(cr, cx + 0.5, cy + 1.2, rIn * 1.02, 0, 2 * kPiD);
  cairo_set_source_rgba(cr, 0, 0, 0, 0.30);
  cairo_fill(cr);
  const Rgb hi = mix(capCol, {1, 1, 1}, 0.16);
  const Rgb lo = mix(capCol, {0, 0, 0}, 0.22);
  cairo_pattern_t* cap = cairo_pattern_create_linear(
      cx, cy - rIn, cx, cy + rIn);
  cairo_pattern_add_color_stop_rgb(cap, 0.0, hi.r, hi.g, hi.b);
  cairo_pattern_add_color_stop_rgb(cap, 0.55, capCol.r, capCol.g, capCol.b);
  cairo_pattern_add_color_stop_rgb(cap, 1.0, lo.r, lo.g, lo.b);
  cairo_arc(cr, cx, cy, rIn, 0, 2 * kPiD);
  cairo_set_source(cr, cap);
  cairo_fill(cr);
  cairo_pattern_destroy(cap);
  cairo_set_line_width(cr, 1.0);
  setRgb(cr, skin.knobEdge, 0.55);
  cairo_arc(cr, cx, cy, rIn, 0, 2 * kPiD);
  cairo_stroke(cr);
  const double ifr = inner.max > inner.min
                         ? (inV - inner.min) / (inner.max - inner.min)
                         : 0.0;
  const double ia = knobAngle(ifr);
  cairo_set_line_width(cr, std::max(1.6, rIn * 0.13));
  setRgb(cr, contrastInk(capCol), 0.95);
  cairo_move_to(cr, cx + std::cos(ia) * rIn * 0.24,
                cy + std::sin(ia) * rIn * 0.24);
  cairo_line_to(cr, cx + std::cos(ia) * rIn * 0.76,
                cy + std::sin(ia) * rIn * 0.76);
  cairo_stroke(cr);
  // Name and selected frequency / gain below the knob, clear of the scale.
  const std::string ov = formatParamValue(shared, w.param, outV);
  const std::string iv = formatParamValue(shared, w.param2, inV);
  const Rgb nameCol = skin.legend;
  const Rgb valCol = mix(skin.legend, skin.legendDim, 0.25);
  text(cr, w.label, cx, cy + R + 37.0, 10.0, 1, nameCol.r, nameCol.g,
       nameCol.b);
  const std::string both = ov + "   " + iv;
  text(cr, both.c_str(), cx, cy + R + 50.0, 9.0, 1, valCol.r, valCol.g,
       valCol.b);
  (void)ink;
}

void Panel::drawCurveStrip(cairo_t* cr, const Shared& shared, int model) const {
  const Skin& skin = skins(model);
  const double x0 = kPlateX, y0 = 520.0, w = kPlateW, h = 124.0;
  roundedRect(cr, x0, y0, w, h, 6.0);
  cairo_set_source_rgb(cr, 0.035, 0.043, 0.058);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, skin.plateEdge.r, skin.plateEdge.g,
                        skin.plateEdge.b, 0.8);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  const CurveBox cb = curveBox();
  const double left = cb.x, right = cb.x + cb.w;
  const double top = cb.y, bottom = cb.y + cb.h;
  const double midY = (top + bottom) * 0.5;
  auto fx = [&](double hz) { return curveFreqX(hz, cb); };
  auto fy = [&](double db) { return curveDbY(db, cb); };
  // Grid.
  cairo_set_line_width(cr, 1.0);
  for (double f : {30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0,
                   10000.0, 20000.0}) {
    const double x = fx(f);
    cairo_set_source_rgba(cr, 0.25, 0.32, 0.42, 0.34);
    cairo_move_to(cr, x, top);
    cairo_line_to(cr, x, bottom);
    cairo_stroke(cr);
  }
  for (double db : {-24.0, -12.0, 0.0, 12.0, 24.0}) {
    const double y = fy(db);
    cairo_set_source_rgba(cr, 0.25, 0.32, 0.42, db == 0.0 ? 0.65 : 0.25);
    cairo_move_to(cr, left, y);
    cairo_line_to(cr, right, y);
    cairo_stroke(cr);
  }
  text(cr, "+24", x0 + 10, top + 4, 8.0, 0, 0.55, 0.62, 0.70);
  text(cr, "0", x0 + 10, midY + 3, 8.0, 0, 0.72, 0.78, 0.86);
  text(cr, "-24", x0 + 10, bottom, 8.0, 0, 0.55, 0.62, 0.70);
  for (double f : {100.0, 1000.0, 10000.0}) {
    char lab[16];
    std::snprintf(lab, sizeof(lab), "%.0f", f);
    text(cr, lab, fx(f), bottom + 14, 8.0, 1, 0.55, 0.62, 0.70);
  }
  // Curve.
  const Controls c = controlsFrom(shared);
  const int steps = 420;
  cairo_move_to(cr, left, midY);
  for (int i = 0; i <= steps; ++i) {
    const double t = static_cast<double>(i) / steps;
    const double f = 20.0 * std::pow(1000.0, t);
    const double db = modelResponseDb(model, c, static_cast<float>(f));
    const double x = left + t * (right - left);
    const double y = fy(db);
    if (i == 0) cairo_move_to(cr, x, y);
    else cairo_line_to(cr, x, y);
  }
  cairo_set_source_rgba(cr, 0.56, 0.92, 0.72, 0.95);
  cairo_set_line_width(cr, 2.0);
  cairo_stroke(cr);
  // Fill under the curve toward 0 dB.
  cairo_move_to(cr, left, midY);
  for (int i = 0; i <= steps; ++i) {
    const double t = static_cast<double>(i) / steps;
    const double f = 20.0 * std::pow(1000.0, t);
    const double db = modelResponseDb(model, c, static_cast<float>(f));
    cairo_line_to(cr, left + t * (right - left), fy(db));
  }
  cairo_line_to(cr, right, midY);
  cairo_close_path(cr);
  cairo_set_source_rgba(cr, 0.56, 0.92, 0.72, 0.10);
  cairo_fill(cr);
  // Interactive band nodes, matching the embedded mixer strip.
  std::vector<CurveNode> nodes;
  buildCurveNodes(c, nodes);
  for (size_t i = 0; i < nodes.size(); ++i) {
    const CurveNode& n = nodes[i];
    if (n.freq < 20.0) continue;
    const double x = curveFreqX(n.freq, cb);
    const double y = curveDbY(n.gainDb, cb);
    const bool sel = static_cast<int>(i) == selectedNode_;
    const Rgb col = skin.accent[std::clamp(n.accent, 0, 4)];
    if (sel) {
      cairo_arc(cr, x, y, 6.8, 0, 2 * kPiD);
      cairo_set_source_rgba(cr, 1, 1, 1, 0.88);
      cairo_fill(cr);
    }
    cairo_arc(cr, x, y, sel ? 4.6 : 3.7, 0, 2 * kPiD);
    setRgb(cr, col);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.05, 0.06, 0.08, 0.9);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
  }
  text(cr, "RESPONSE", right - 2.0, y0 + 14.0, 8.0, 2, 0.55, 0.62, 0.70);
  if (c.autoGain) {
    const float comp = autoGainCompDb(c, 48000.0f);
    std::string lab = "AUTO GAIN";
    if (std::fabs(comp) >= 0.05f) {
      char b[32];
      std::snprintf(b, sizeof(b), " %+.1f dB", comp);
      lab += b;
    }
    text(cr, lab.c_str(), left + 4.0, y0 + 14.0, 8.0, 0, 0.56, 0.82, 0.68,
         0.92);
  }
}

void Panel::drawFooter(cairo_t* cr, const Shared& shared,
                       const PanelState& state) const {
  const int model = static_cast<int>(shared.get(P_MODEL) + 0.5);
  const Skin& skin = skins(model);
  cairo_rectangle(cr, 0, kFooterY, kPanelWidth, kPanelHeight - kFooterY);
  cairo_set_source_rgb(cr, skin.headerBg.r * 0.85, skin.headerBg.g * 0.85,
                       skin.headerBg.b * 0.85);
  cairo_fill(cr);
  cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
  cairo_rectangle(cr, 0, kFooterY, kPanelWidth, 1);
  cairo_fill(cr);
  drawPresetBar(cr, shared, state);
  for (const Widget& w : widgets_) {
    if (w.kind == Kind::Tab || w.kind == Kind::Power) continue;
    if (w.y >= kFooterY - 2.0) drawWidget(cr, w, shared, state);
  }
  // Output meter bars on the far right.
  const double mx = 902.0, my = 658.0, mw = 196.0, mh = 38.0;
  auto bar = [&](double x, double w, float db) {
    roundedRect(cr, x, my, w, mh, 3.0);
    cairo_set_source_rgb(cr, 0.02, 0.025, 0.03);
    cairo_fill(cr);
    const double f = std::min(std::max((db + 60.0f) / 66.0f, 0.0f), 1.0f);
    if (f > 0.002) {
      Rgb col = f > 0.94f ? Rgb{0.95, 0.28, 0.22}
                          : (f > 0.82f ? Rgb{0.93, 0.75, 0.26}
                                       : Rgb{0.32, 0.78, 0.46});
      setRgb(cr, col);
      cairo_rectangle(cr, x + 2.0, my + mh - 2.0 - f * (mh - 4.0), w - 4.0,
                      f * (mh - 4.0));
      cairo_fill(cr);
    }
  };
  bar(mx, 46.0, shared.inPeakLDb.load(std::memory_order_relaxed));
  bar(mx + 50.0, 46.0, shared.inPeakRDb.load(std::memory_order_relaxed));
  bar(mx + 100.0, 46.0, shared.outPeakLDb.load(std::memory_order_relaxed));
  bar(mx + 150.0, 46.0, shared.outPeakRDb.load(std::memory_order_relaxed));
  text(cr, "IN", mx + 23.0, my - 5.0, 8.5, 1, kFooterDim.r, kFooterDim.g,
       kFooterDim.b);
  text(cr, "IN", mx + 73.0, my - 5.0, 8.5, 1, kFooterDim.r, kFooterDim.g,
       kFooterDim.b);
  text(cr, "OUT", mx + 123.0, my - 5.0, 8.5, 1, kFooterDim.r, kFooterDim.g,
       kFooterDim.b);
  text(cr, "OUT", mx + 173.0, my - 5.0, 8.5, 1, kFooterDim.r, kFooterDim.g,
       kFooterDim.b);
}

// Preset bar geometry (footer left half).
namespace {
constexpr double kPresetPrevX = 22.0, kPresetPrevY = 663.0;
constexpr double kPresetBoxX = 52.0, kPresetBoxY = 663.0, kPresetBoxW = 244.0,
                 kPresetBoxH = 32.0;
constexpr double kPresetNextX = 300.0;
constexpr double kPresetSaveX = 334.0, kPresetSaveW = 58.0;
constexpr double kPresetInitX = 398.0, kPresetInitW = 52.0;
constexpr double kPopupX = 52.0, kPopupY = 430.0, kPopupW = 420.0;
constexpr double kPopupRow = 24.0;
constexpr double kPopupVisible = 6.0;
} // namespace

void Panel::drawPresetBar(cairo_t* cr, const Shared& shared,
                          const PanelState& state) const {
  const Skin& skin = skins(static_cast<int>(shared.get(P_MODEL) + 0.5));
  auto arrow = [&](double x, double y, bool right) {
    roundedRect(cr, x, y, 26.0, 32.0, 4.0);
    setRgb(cr, skin.btnOff);
    cairo_fill_preserve(cr);
    setRgb(cr, mix(skin.btnOff, {0, 0, 0}, 0.4));
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    setRgb(cr, kFooterInk);
    cairo_set_line_width(cr, 2.0);
    const double cx = x + 13.0, cy = y + 16.0;
    if (right) {
      cairo_move_to(cr, cx - 4.0, cy - 6.0);
      cairo_line_to(cr, cx + 4.0, cy);
      cairo_line_to(cr, cx - 4.0, cy + 6.0);
    } else {
      cairo_move_to(cr, cx + 4.0, cy - 6.0);
      cairo_line_to(cr, cx - 4.0, cy);
      cairo_line_to(cr, cx + 4.0, cy + 6.0);
    }
    cairo_stroke(cr);
  };
  arrow(kPresetPrevX, kPresetPrevY, false);
  roundedRect(cr, kPresetBoxX, kPresetBoxY, kPresetBoxW, kPresetBoxH, 4.0);
  cairo_set_source_rgba(cr, 0.02, 0.03, 0.04, 0.78);
  cairo_fill_preserve(cr);
  setRgb(cr, kFooterDim, 0.7);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  const int count = presetCount(state);
  std::string name = "INIT";
  if (state.presetIndex >= 0 && state.presetIndex < count) {
    name = presetName(state, state.presetIndex);
  }
  text(cr, name.c_str(), kPresetBoxX + 10.0, kPresetBoxY + 21.0, 11.0, 0,
       kFooterInk.r, kFooterInk.g, kFooterInk.b);
  // Dropdown chevron.
  setRgb(cr, kFooterDim);
  cairo_move_to(cr, kPresetBoxX + kPresetBoxW - 18.0, kPresetBoxY + 14.0);
  cairo_line_to(cr, kPresetBoxX + kPresetBoxW - 12.0, kPresetBoxY + 21.0);
  cairo_line_to(cr, kPresetBoxX + kPresetBoxW - 6.0, kPresetBoxY + 14.0);
  cairo_stroke(cr);
  if (state.presetDirty) {
    cairo_arc(cr, kPresetBoxX + kPresetBoxW - 28.0, kPresetBoxY + 16.0, 3.0,
              0, 2 * kPiD);
    setRgb(cr, skin.accent[0]);
    cairo_fill(cr);
  }
  arrow(kPresetNextX, kPresetPrevY, true);
  // SAVE button.
  roundedRect(cr, kPresetSaveX, kPresetPrevY, kPresetSaveW, 32.0, 4.0);
  setRgb(cr, state.savePreset ? skin.btnOn : skin.btnOff);
  cairo_fill_preserve(cr);
  setRgb(cr, mix(skin.btnOff, {0, 0, 0}, 0.4));
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  {
    const Rgb saveFill = state.savePreset ? skin.btnOn : skin.btnOff;
    const Rgb ink = contrastInk(saveFill);
    text(cr, "SAVE", kPresetSaveX + kPresetSaveW * 0.5, kPresetPrevY + 21.0,
         9.0, 1, ink.r, ink.g, ink.b);
  }
  // INIT / reset button.
  roundedRect(cr, kPresetInitX, kPresetPrevY, kPresetInitW, 32.0, 4.0);
  setRgb(cr, skin.btnOff);
  cairo_fill_preserve(cr);
  setRgb(cr, mix(skin.btnOff, {0, 0, 0}, 0.4));
  cairo_stroke(cr);
  {
    const Rgb ink = contrastInk(skin.btnOff);
    text(cr, "INIT", kPresetInitX + kPresetInitW * 0.5, kPresetPrevY + 21.0,
         9.0, 1, ink.r, ink.g, ink.b);
  }
  text(cr, "PRESETS", 54.0, 656.0, 8.5, 0, kFooterDim.r, kFooterDim.g,
       kFooterDim.b, 0.9);
}

void Panel::drawPresetList(cairo_t* cr, const Shared& shared,
                           const PanelState& state) const {
  const Skin& skin = skins(static_cast<int>(shared.get(P_MODEL) + 0.5));
  const std::vector<int> order = presetOrder(state);
  const int visible = static_cast<int>(std::min<double>(kPopupVisible, order.size()));
  const double listH = std::max(1, visible) * kPopupRow;
  const double popupH = listH + 68.0;
  // Popup sits above the footer.
  const double py = kFooterY - popupH - 6.0;
  roundedRect(cr, kPopupX, py, kPopupW, popupH, 8.0);
  cairo_set_source_rgba(cr, 0.055, 0.065, 0.085, 0.98);
  cairo_fill_preserve(cr);
  setRgb(cr, skin.legendDim, 0.7);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  const int first = std::max(0, std::min(state.presetScroll,
                                         std::max(0, static_cast<int>(order.size()) - visible)));
  for (int row = 0; row < visible; ++row) {
    const int idx = order[static_cast<size_t>(first + row)];
    const double ry = py + 8.0 + row * kPopupRow;
    const bool sel = idx == state.presetIndex;
    if (sel) {
      roundedRect(cr, kPopupX + 5, ry - 1, kPopupW - 10, kPopupRow - 1, 4.0);
      setRgb(cr, Rgb{0.20, 0.38, 0.55}, 0.75);
      cairo_fill(cr);
    }
    text(cr, presetName(state, idx), kPopupX + 14.0, ry + 15.0, 10.0, 0,
         kFooterInk.r, kFooterInk.g, kFooterInk.b);
    text(cr, presetCategory(state, idx), kPopupX + kPopupW - 14.0, ry + 15.0,
         9.0, 2, kFooterDim.r, kFooterDim.g, kFooterDim.b);
  }
  // Scroll up/down indicators.
  if (order.size() > static_cast<size_t>(visible)) {
    if (first > 0) text(cr, "^", kPopupX + kPopupW - 6.0, py + 18.0, 10.0, 2,
                        kFooterDim.r, kFooterDim.g, kFooterDim.b);
    if (first + visible < static_cast<int>(order.size()))
      text(cr, "v", kPopupX + kPopupW - 6.0, py + 8.0 + listH - 2.0, 10.0, 2,
           kFooterDim.r, kFooterDim.g, kFooterDim.b);
  }
  // Actions row.
  const double ay = py + listH + 14.0;
  struct Action { const char* label; double x, w; };
  const Action actions[] = {{"SAVE", 12, 58},   {"RENAME", 74, 66},
                            {"DUP", 144, 48},   {"DELETE", 196, 62},
                            {"EXPORT", 262, 64}, {"IMPORT", 330, 66}};
  for (const Action& a : actions) {
    roundedRect(cr, kPopupX + a.x, ay, a.w, 28.0, 4.0);
    setRgb(cr, skin.btnOff);
    cairo_fill_preserve(cr);
    setRgb(cr, mix(skin.btnOff, {0, 0, 0}, 0.4));
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    {
      const Rgb ink = contrastInk(skin.btnOff);
      text(cr, a.label, kPopupX + a.x + a.w * 0.5, ay + 18.0, 8.5, 1,
           ink.r, ink.g, ink.b);
    }
  }
  if (!state.presetError.empty()) {
    text(cr, state.presetError.c_str(), kPopupX + 10.0, py + popupH - 4.0, 8.5,
         0, 0.95, 0.50, 0.42);
  }
}

void Panel::drawTextEntry(cairo_t* cr, const Shared& shared,
                          const PanelState& state) const {
  (void)shared;
  const Skin& skin = skins(layoutModel_);
  double x = editBoxX_, y = editBoxY_, w = editBoxW_, h = editBoxH_;
  if (editPreset_) {
    x = kPopupX + 8.0;
    y = 92.0;
    w = kPopupW - 16.0;
    h = 30.0;
  }
  roundedRect(cr, x, y, w, h, 5.0);
  cairo_set_source_rgba(cr, 0.03, 0.04, 0.05, 0.97);
  cairo_fill_preserve(cr);
  setRgb(cr, skin.accent[4], 0.9);
  cairo_set_line_width(cr, 1.4);
  cairo_stroke(cr);
  const std::string shown =
      state.presetTextFresh ? editText_ : (editText_ + "_");
  text(cr, shown.c_str(), x + 8.0, y + h * 0.5 + 4.0, 11.0, 0, kFooterInk.r,
       kFooterInk.g, kFooterInk.b);
  if (editPreset_) {
    text(cr, state.renamePreset ? "Rename preset:" : "Preset name:",
         kPopupX + 12.0, 84.0, 9.0, 0, kFooterDim.r, kFooterDim.g,
         kFooterDim.b);
  }
}

// ---------------------------------------------------------------------------
// Preset methods
// ---------------------------------------------------------------------------
int Panel::presetCount(const PanelState& state) const {
  return kPresetCount + static_cast<int>(state.userPresets.size());
}

const char* Panel::presetName(const PanelState& state, int index) const {
  if (index < 0) return "";
  if (index < kPresetCount) return kPresets[index].name;
  const int u = index - kPresetCount;
  if (u < static_cast<int>(state.userPresets.size()))
    return state.userPresets[static_cast<size_t>(u)].name.c_str();
  return "";
}

const char* Panel::presetCategory(const PanelState& state, int index) const {
  if (index < 0) return "";
  if (index < kPresetCount) return kPresets[index].category;
  return "User";
}

int Panel::presetModel(const PanelState& state, int index) const {
  if (index < 0) return 0;
  if (index < kPresetCount) return kPresets[index].model;
  const int u = index - kPresetCount;
  if (u < static_cast<int>(state.userPresets.size())) {
    const auto& v = state.userPresets[static_cast<size_t>(u)].values;
    if (!v.empty()) return static_cast<int>(std::lround(v[P_MODEL]));
  }
  return 0;
}

std::vector<int> Panel::presetOrder(const PanelState& state) const {
  std::vector<int> out;
  const int total = presetCount(state);
  out.reserve(static_cast<size_t>(total));
  for (int i = 0; i < total; ++i) out.push_back(i);
  return out;
}

void Panel::reloadUserPresets(PanelState& state) {
  state.userPresets = loadUserPresets(userPresetDir());
  if (state.presetIndex >= presetCount(state)) state.presetIndex = -1;
}

void Panel::rescanUserPresets(PanelState& state) { reloadUserPresets(state); }

void Panel::setPresetNotice(PanelState& state, const std::string& text) const {
  state.presetNotice = text;
  const auto now = std::chrono::duration<double>(
                       std::chrono::steady_clock::now().time_since_epoch())
                       .count();
  state.presetNoticeUntil = now + 3.0;
}

double Panel::presetResetValue(const PanelState& state, uint32_t param) const {
  if (state.presetIndex >= 0 && state.presetIndex < kPresetCount) {
    const Preset& p = kPresets[state.presetIndex];
    for (const PresetValue& v : p.values) {
      if (v.param < 0) break;
      if (static_cast<uint32_t>(v.param) == param) return v.value;
    }
  }
  if (state.presetIndex >= kPresetCount) {
    const int u = state.presetIndex - kPresetCount;
    if (u < static_cast<int>(state.userPresets.size())) {
      const auto& vals = state.userPresets[static_cast<size_t>(u)].values;
      if (param < vals.size()) return vals[param];
    }
  }
  return kParamSpecs[param].def;
}

void Panel::applyPresetValues(Shared& shared,
                              const std::vector<double>& values) const {
  for (uint32_t i = 0; i < P_COUNT; ++i) {
    shared.set(i, i < values.size() ? values[i] : kParamSpecs[i].def);
  }
}

void Panel::applyPreset(Shared& shared, PanelState& state, int index) {
  if (index < 0 || index >= presetCount(state)) return;
  if (index < kPresetCount) {
    std::vector<double> values(P_COUNT);
    for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = kParamSpecs[i].def;
    values[P_MODEL] = static_cast<double>(kPresets[index].model);
    for (const PresetValue& v : kPresets[index].values) {
      if (v.param < 0) break;
      if (v.param < static_cast<int>(P_COUNT)) {
        values[static_cast<size_t>(v.param)] = v.value;
      }
    }
    applyPresetValues(shared, values);
  } else {
    const int u = index - kPresetCount;
    if (u < 0 || u >= static_cast<int>(state.userPresets.size())) return;
    applyPresetValues(shared, state.userPresets[static_cast<size_t>(u)].values);
  }
  state.presetIndex = index;
  state.presetDirty = false;
  state.presetError.clear();
  selectedNode_ = -1;
  dragNode_ = -1;
}

void Panel::duplicatePreset(Shared& shared, PanelState& state) {
  (void)shared;
  const int idx = state.presetIndex;
  std::vector<double> values(P_COUNT);
  for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = kParamSpecs[i].def;
  if (idx >= 0) {
    if (idx < kPresetCount) {
      values[P_MODEL] = static_cast<double>(kPresets[idx].model);
      for (const PresetValue& v : kPresets[idx].values) {
        if (v.param < 0) break;
        if (v.param < static_cast<int>(P_COUNT))
          values[static_cast<size_t>(v.param)] = v.value;
      }
    } else {
      const int u = idx - kPresetCount;
      if (u < static_cast<int>(state.userPresets.size()))
        values = state.userPresets[static_cast<size_t>(u)].values;
    }
  }
  const std::string base = idx >= 0 ? std::string(presetName(state, idx)) + " Copy"
                                    : "Preset Copy";
  const std::string name = uniquePresetName(userPresetDir(), base);
  if (writeUserPreset(userPresetDir(), name, values)) {
    reloadUserPresets(state);
    for (int i = 0; i < static_cast<int>(state.userPresets.size()); ++i) {
      if (state.userPresets[static_cast<size_t>(i)].name == name) {
        state.presetIndex = kPresetCount + i;
        break;
      }
    }
    state.presetDirty = false;
    setPresetNotice(state, "Duplicated as '" + name + "'");
  } else {
    state.presetError = "Could not write preset";
  }
}

void Panel::exportPreset(const Shared& shared, PanelState& state) const {
  std::vector<double> values(P_COUNT);
  for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = shared.get(i);
  std::string name = state.presetIndex >= 0 ? presetName(state, state.presetIndex)
                                            : "EQ Suite Preset";
  const std::filesystem::path dir = userPresetExportDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::string unique = uniquePresetName(dir, name);
  if (writeUserPreset(dir, unique, values)) {
    setPresetNotice(state, "Exported to ~/Documents/EQ Suite Presets");
  } else {
    state.presetError = "Export failed";
  }
}

bool Panel::importPresetFile(Shared& shared, PanelState& state,
                             const std::string& path) {
  UserPreset preset;
  if (!readUserPresetFile(path, preset)) {
    state.presetError = "Unsupported preset file";
    return false;
  }
  const std::string name =
      uniquePresetName(userPresetDir(), preset.name.empty() ? "Imported" : preset.name);
  if (!writeUserPreset(userPresetDir(), name, preset.values)) {
    state.presetError = "Could not save imported preset";
    return false;
  }
  reloadUserPresets(state);
  for (int i = 0; i < static_cast<int>(state.userPresets.size()); ++i) {
    if (state.userPresets[static_cast<size_t>(i)].name == name) {
      applyPreset(shared, state, kPresetCount + i);
      setPresetNotice(state, "Imported '" + name + "'");
      return true;
    }
  }
  return false;
}

bool Panel::importDroppedFile(Shared& shared, PanelState& state,
                              const std::string& path) {
  return importPresetFile(shared, state, path);
}

bool Panel::commitPresetName(Shared& shared, PanelState& state) {
  const std::string name = sanitizePresetName(state.presetText);
  if (name.empty()) {
    state.presetError = "Preset name is empty";
    return false;
  }
  std::vector<double> values(P_COUNT);
  for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = shared.get(i);
  if (state.renamePreset && state.presetIndex >= kPresetCount) {
    const int u = state.presetIndex - kPresetCount;
    if (u >= 0 && u < static_cast<int>(state.userPresets.size())) {
      const std::string oldName = state.userPresets[static_cast<size_t>(u)].name;
      if (!renameUserPreset(userPresetDir(), oldName, name, values)) {
        state.presetError = "Rename failed";
        return false;
      }
      reloadUserPresets(state);
      for (int i = 0; i < static_cast<int>(state.userPresets.size()); ++i) {
        if (state.userPresets[static_cast<size_t>(i)].name == name) {
          state.presetIndex = kPresetCount + i;
          break;
        }
      }
    }
  } else {
    const std::filesystem::path dir = userPresetDir();
    const std::filesystem::path target = dir / (name + kUserPresetExt);
    std::error_code ec;
    if (std::filesystem::exists(target, ec) && !state.presetOverwriteConfirm) {
      state.presetOverwriteConfirm = true;
      state.presetError = "Name exists - press Enter again to overwrite";
      return false;
    }
    if (!writeUserPreset(dir, name, values)) {
      state.presetError = "Could not save preset";
      return false;
    }
    reloadUserPresets(state);
    for (int i = 0; i < static_cast<int>(state.userPresets.size()); ++i) {
      if (state.userPresets[static_cast<size_t>(i)].name == name) {
        state.presetIndex = kPresetCount + i;
        break;
      }
    }
  }
  state.savePreset = false;
  state.renamePreset = false;
  state.presetOverwriteConfirm = false;
  state.presetDirty = false;
  state.presetError.clear();
  setPresetNotice(state, "Saved '" + name + "'");
  return true;
}

bool Panel::handlePresetClick(Shared& shared, PanelState& state, double x,
                              double y) {
  // Popup rows and actions.
  if (state.presetOpen) {
    const std::vector<int> order = presetOrder(state);
    const int visible = static_cast<int>(
        std::min<double>(kPopupVisible, order.size()));
    const double listH = std::max(1, visible) * kPopupRow;
    const double popupH = listH + 68.0;
    const double py = kFooterY - popupH - 6.0;
    if (x >= kPopupX && x <= kPopupX + kPopupW && y >= py &&
        y <= py + popupH) {
      if (y <= py + 8.0 + listH) {
        const int first = std::max(
            0, std::min(state.presetScroll,
                        std::max(0, static_cast<int>(order.size()) - visible)));
        const int row = static_cast<int>((y - py - 8.0) / kPopupRow);
        if (row >= 0 && row < visible && first + row < static_cast<int>(order.size())) {
          applyPreset(shared, state, order[static_cast<size_t>(first + row)]);
          state.presetOpen = 0;
        }
        return true;
      }
      const double ay = py + listH + 14.0;
      if (y >= ay && y <= ay + 28.0 && x >= kPopupX) {
        const double lx = x - kPopupX;
        if (lx >= 12 && lx <= 70) { // SAVE
          state.savePreset = true;
          state.renamePreset = false;
          state.presetText = state.presetIndex >= 0 ? presetName(state, state.presetIndex) : "";
          state.presetTextFresh = true;
          state.presetOverwriteConfirm = false;
          beginTextEntry(shared, state, 0, 0);
          return true;
        }
        if (lx >= 74 && lx <= 140) { // RENAME
          if (state.presetIndex >= kPresetCount) {
            state.renamePreset = true;
            state.savePreset = false;
            state.presetText = presetName(state, state.presetIndex);
            state.presetTextFresh = true;
            beginTextEntry(shared, state, 0, 0);
          } else {
            state.presetError = "Rename is for user presets; use SAVE";
          }
          return true;
        }
        if (lx >= 144 && lx <= 192) {
          duplicatePreset(shared, state);
          return true;
        }
        if (lx >= 196 && lx <= 258) {
          if (state.presetIndex >= kPresetCount) {
            if (!state.deletePresetConfirm) {
              state.deletePresetConfirm = true;
              setPresetNotice(state, "Press DELETE again to confirm");
            } else {
              const int u = state.presetIndex - kPresetCount;
              if (u >= 0 && u < static_cast<int>(state.userPresets.size())) {
                deleteUserPreset(userPresetDir(),
                                 state.userPresets[static_cast<size_t>(u)].name);
                state.presetIndex = -1;
                reloadUserPresets(state);
              }
              state.deletePresetConfirm = false;
            }
          } else {
            state.presetError = "Factory presets cannot be deleted";
          }
          return true;
        }
        if (lx >= 262 && lx <= 326) {
          exportPreset(shared, state);
          return true;
        }
        if (lx >= 330 && lx <= 396) {
          state.presetError = "Drop a .eq-suite file on the window to import";
          return true;
        }
      }
      state.presetOpen = 0;
      return true;
    }
    state.presetOpen = 0;
  }

  // Preset bar.
  if (y >= kPresetPrevY && y <= kPresetPrevY + 32.0) {
    const int count = presetCount(state);
    if (x >= kPresetPrevX && x <= kPresetPrevX + 26.0) {
      const int next = state.presetIndex <= 0 ? count - 1 : state.presetIndex - 1;
      applyPreset(shared, state, next);
      return true;
    }
    if (x >= kPresetNextX && x <= kPresetNextX + 26.0) {
      const int next = state.presetIndex + 1 >= count ? 0 : state.presetIndex + 1;
      applyPreset(shared, state, next);
      return true;
    }
    if (x >= kPresetBoxX && x <= kPresetBoxX + kPresetBoxW) {
      state.presetOpen = state.presetOpen ? 0 : 1;
      state.presetError.clear();
      state.presetScroll = 0;
      return true;
    }
    if (x >= kPresetSaveX && x <= kPresetSaveX + kPresetSaveW) {
      state.savePreset = true;
      state.renamePreset = false;
      state.presetText = state.presetIndex >= 0 ? presetName(state, state.presetIndex) : "";
      state.presetTextFresh = true;
      state.presetOverwriteConfirm = false;
      beginTextEntry(shared, state, 0, 0);
      return true;
    }
    if (x >= kPresetInitX && x <= kPresetInitX + kPresetInitW) {
      std::vector<double> defaults(P_COUNT);
      for (uint32_t i = 0; i < P_COUNT; ++i) defaults[i] = kParamSpecs[i].def;
      applyPresetValues(shared, defaults);
      state.presetIndex = -1;
      state.presetDirty = false;
      selectedNode_ = -1;
      dragNode_ = -1;
      return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------------------
// Interaction
// ---------------------------------------------------------------------------
int Panel::hitWidget(double x, double y) const {
  for (int i = static_cast<int>(widgets_.size()) - 1; i >= 0; --i) {
    const Widget& w = widgets_[static_cast<size_t>(i)];
    if (x >= w.x && x <= w.x + w.w && y >= w.y && y <= w.y + w.h) {
      return i;
    }
  }
  return -1;
}

int Panel::hitConcentric(const Widget& w, double x, double y) const {
  const double cx = w.x + w.w * 0.5;
  const double cy = w.y + w.h * 0.5;
  const double d = std::hypot(x - cx, y - cy);
  if (d <= w.r * 0.58) return 1; // inner gain
  if (d <= w.r * 1.25) return 0; // outer frequency
  return -1;
}

int Panel::hitCurveNode(const Shared& shared, double x, double y) const {
  const CurveBox r = curveBox();
  if (x < r.x - 13.0 || x > r.x + r.w + 13.0 || y < r.y - 13.0 ||
      y > r.y + r.h + 13.0) {
    return -1;
  }
  const Controls c = controlsFrom(shared);
  std::vector<CurveNode> nodes;
  buildCurveNodes(c, nodes);
  int best = -1;
  double bestD = 13.0 * 13.0;
  for (size_t i = 0; i < nodes.size(); ++i) {
    const double nx = curveFreqX(nodes[i].freq, r);
    const double ny = curveDbY(nodes[i].gainDb, r);
    const double d = (x - nx) * (x - nx) + (y - ny) * (y - ny);
    if (d < bestD) {
      bestD = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

bool Panel::pointerDown(Shared& shared, PanelState& state, double x, double y,
                        bool fine) {
  (void)fine;
  // Finish any current drag.
  pointerUp();
  if (handlePresetClick(shared, state, x, y)) return true;
  // Response-curve nodes: drag frequency/gain, double-click resets the band.
  {
    const int ni = hitCurveNode(shared, x, y);
    if (ni >= 0) {
      const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
      const double nowMs = static_cast<double>(now) / 1.0e6;
      const bool second =
          lastCurveNode_ == ni && nowMs - lastCurveTime_ < 380.0 &&
          std::fabs(x - lastCurveX_) < 8.0 &&
          std::fabs(y - lastCurveY_) < 8.0;
      lastCurveNode_ = ni;
      lastCurveTime_ = nowMs;
      lastCurveX_ = x;
      lastCurveY_ = y;
      if (second) {
        const Controls c = controlsFrom(shared);
        std::vector<CurveNode> nodes;
        buildCurveNodes(c, nodes);
        if (ni < static_cast<int>(nodes.size())) {
          resetCurveNode(shared, nodes[static_cast<size_t>(ni)]);
        }
        selectedNode_ = ni;
        dragNode_ = -1;
        lastCurveNode_ = -1;
        state.presetDirty = true;
        return true;
      }
      selectedNode_ = ni;
      dragNode_ = ni;
      dragWidget_ = -1;
      dragPreset_ = false;
      state.presetDirty = true;
      return true;
    }
  }
  const int idx = hitWidget(x, y);
  if (idx < 0) return false;
  const Widget& w = widgets_[static_cast<size_t>(idx)];
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const double nowMs = static_cast<double>(now) / 1.0e6;
  const bool second = (lastClickWidget_ == idx) && (nowMs - lastClickTime_ < 380.0);
  lastClickWidget_ = idx;
  lastClickTime_ = nowMs;

  switch (w.kind) {
    case Kind::Tab:
      shared.set(P_MODEL, w.value);
      state.presetIndex = -1;
      state.presetDirty = true;
      selectedNode_ = -1;
      lastCurveNode_ = -1;
      buildLayout(shared);
      return true;
    case Kind::Power:
      shared.set(P_ENABLED, shared.get(P_ENABLED) > 0.5 ? 0.0 : 1.0);
      state.presetDirty = true;
      return true;
    case Kind::Pill:
      if (second) {
        resetWidget(shared, w.param);
      } else {
        cycleWidget(shared, state, w, 1);
      }
      state.presetDirty = true;
      return true;
    case Kind::Button:
      if (w.param < P_COUNT) {
        shared.set(w.param, w.value);
        state.presetDirty = true;
      }
      return true;
    case Kind::Concentric: {
      const int ring = hitConcentric(w, x, y);
      if (ring < 0) return true;
      if (second) {
        resetWidget(shared, ring == 1 ? w.param2 : w.param);
        state.presetDirty = true;
        return true;
      }
      dragWidget_ = idx;
      dragConcentricInner_ = ring == 1;
      dragParam_ = static_cast<int>(ring == 1 ? w.param2 : w.param);
      dragStartY_ = y;
      dragStartValue_ = shared.get(static_cast<uint32_t>(dragParam_));
      return true;
    }
    case Kind::Knob:
    case Kind::Slider: {
      if (second) {
        resetWidget(shared, w.param);
        state.presetDirty = true;
        return true;
      }
      dragWidget_ = idx;
      dragParam_ = static_cast<int>(w.param);
      dragStartY_ = y;
      dragStartValue_ = shared.get(w.param);
      if (w.kind == Kind::Slider) {
        // Jump immediately to the clicked height.
        const double top = w.y + 8.0, bottom = w.y + w.h - 18.0;
        const double frac = 1.0 - std::min(std::max((y - top) / (bottom - top), 0.0), 1.0);
        const ParamSpec& spec = kParamSpecs[w.param];
        const double v = spec.min + frac * (spec.max - spec.min);
        shared.set(w.param, v);
        dragStartValue_ = shared.get(w.param);
        dragStartY_ = y;
        state.presetDirty = true;
      }
      return true;
    }
  }
  return false;
}

void Panel::resetWidget(Shared& shared, uint32_t param) {
  shared.set(param, presetResetValue(PanelState{}, param));
}

bool Panel::pointerMove(Shared& shared, PanelState& state, double x, double y,
                        bool fine) {
  if (dragPreset_) return false;
  if (dragNode_ >= 0) {
    const CurveBox r = curveBox();
    const Controls c = controlsFrom(shared);
    std::vector<CurveNode> nodes;
    buildCurveNodes(c, nodes);
    if (dragNode_ < static_cast<int>(nodes.size())) {
      const CurveNode n = nodes[static_cast<size_t>(dragNode_)];
      if (n.freqEditable && n.freqParam != 0xffffffffu) {
        setNodeFreq(shared, n.freqParam, curveFreqAt(x, r));
      }
      if (n.gainParam != 0xffffffffu) {
        setNodeGain(shared, n.gainParam, n.modeParam, curveDbAt(y, r));
      }
    }
    state.presetDirty = true;
    return true;
  }
  if (dragWidget_ < 0 || dragWidget_ >= static_cast<int>(widgets_.size())) {
    return false;
  }
  const Widget& w = widgets_[static_cast<size_t>(dragWidget_)];
  const uint32_t param = dragConcentricInner_ ? w.param2 : w.param;
  const ParamSpec& spec = kParamSpecs[param];
  if (w.kind == Kind::Slider) {
    const double top = w.y + 8.0, bottom = w.y + w.h - 18.0;
    const double frac = 1.0 - std::min(std::max((y - top) / (bottom - top), 0.0), 1.0);
    const double v = spec.min + frac * (spec.max - spec.min);
    shared.set(param, v);
  } else if (w.kind == Kind::Knob || w.kind == Kind::Concentric) {
    const double sens = fine ? 0.25 : 1.0;
    const double dy = (dragStartY_ - y) * sens;
    if (spec.stepped) {
      const double stepSize = (param >= P_560_31 && param <= P_560_16K) ? 2.0 : 1.0;
      const double step = std::round(dy / 16.0) * stepSize;
      shared.set(param, dragStartValue_ + step);
    } else {
      const double perPixel = (spec.max - spec.min) / 180.0;
      shared.set(param, dragStartValue_ + dy * perPixel);
    }
  }
  state.presetDirty = true;
  return true;
}

void Panel::pointerUp() {
  dragWidget_ = -1;
  dragNode_ = -1;
  dragConcentricInner_ = false;
  dragPreset_ = false;
}

bool Panel::wheel(Shared& shared, PanelState& state, double x, double y,
                  double dy) {
  if (state.presetOpen) {
    const int visible = static_cast<int>(
        std::min<double>(kPopupVisible, static_cast<double>(presetCount(state))));
    const int total = presetCount(state);
    state.presetScroll = std::max(
        0, std::min(state.presetScroll - (dy > 0 ? 1 : -1),
                    std::max(0, total - visible)));
    return true;
  }
  // Wheel over a curve node adjusts Q / bandwidth where the model has one.
  {
    const int ni = hitCurveNode(shared, x, y);
    if (ni >= 0) {
      const Controls c = controlsFrom(shared);
      std::vector<CurveNode> nodes;
      buildCurveNodes(c, nodes);
      if (ni < static_cast<int>(nodes.size())) {
        const CurveNode& n = nodes[static_cast<size_t>(ni)];
        selectedNode_ = ni;
        if (n.qEditable && n.qParam != 0xffffffffu) {
          adjustNodeQ(shared, n.qParam, dy);
          state.presetDirty = true;
          return true;
        }
      }
    }
  }
  const int idx = hitWidget(x, y);
  if (idx < 0) return false;
  const Widget& w = widgets_[static_cast<size_t>(idx)];
  if (w.kind == Kind::Knob || w.kind == Kind::Slider || w.kind == Kind::Pill ||
      w.kind == Kind::Concentric) {
    uint32_t param = w.param;
    if (w.kind == Kind::Concentric && hitConcentric(w, x, y) == 1) {
      param = w.param2;
    }
    const ParamSpec& spec = kParamSpecs[param];
    if (spec.stepped) {
      const double stepSize = (param >= P_560_31 && param <= P_560_16K) ? 2.0 : 1.0;
      shared.set(param, shared.get(param) + (dy > 0 ? stepSize : -stepSize));
    } else {
      const double step = (spec.max - spec.min) * 0.02;
      shared.set(param, shared.get(param) + (dy > 0 ? step : -step));
    }
    state.presetDirty = true;
    return true;
  }
  return false;
}

void Panel::beginTextEntry(Shared& shared, PanelState& state, double x,
                           double y) {
  if (editPreset_) {
    // Keep entering the preset name.
    editing_ = true;
    return;
  }
  if (state.savePreset || state.renamePreset) {
    editPreset_ = true;
    editing_ = true;
    editText_ = state.presetText;
    state.presetTextFresh = true;
    return;
  }
  const int idx = hitWidget(x, y);
  if (idx < 0) return;
  const Widget& w = widgets_[static_cast<size_t>(idx)];
  if (w.kind != Kind::Knob && w.kind != Kind::Slider &&
      w.kind != Kind::Concentric) {
    return;
  }
  uint32_t param = w.param;
  if (w.kind == Kind::Concentric && hitConcentric(w, x, y) == 1) {
    param = w.param2;
  }
  editing_ = true;
  editPreset_ = false;
  editParam_ = param;
  editText_ = formatEditValue(shared, param, shared.get(param));
  editBoxX_ = std::min(std::max(x - 70.0, 10.0), kPanelWidth - 160.0);
  editBoxY_ = std::min(std::max(y - 40.0, 70.0), kPanelHeight - 40.0);
  editBoxW_ = 150.0;
  editBoxH_ = 30.0;
}

bool Panel::textKey(Shared& shared, PanelState& state, int key, char ch) {
  if (!editing_) return false;
  if (key == kTextEnter) {
    if (editPreset_) {
      state.presetText = editText_;
      const bool ok = commitPresetName(shared, state);
      if (ok || state.presetTextFresh) {
        // If overwrite confirmation was requested keep the editor open.
        if (ok || !state.presetOverwriteConfirm) {
          editing_ = false;
          editPreset_ = false;
        } else {
          state.presetTextFresh = false;
          editText_ = state.presetText;
        }
      }
    } else {
      double v = 0.0;
      if (parseParamValue(shared, editParam_, editText_.c_str(), &v)) {
        shared.set(editParam_, v);
        state.presetDirty = true;
      }
      editing_ = false;
    }
    return true;
  }
  if (key == kTextEscape) {
    editing_ = false;
    editPreset_ = false;
    state.savePreset = false;
    state.renamePreset = false;
    state.presetTextFresh = false;
    return true;
  }
  if (key == kTextBackspace) {
    if (!editText_.empty()) editText_.pop_back();
    return true;
  }
  if (ch >= 32 && ch < 127) {
    const bool fresh = editPreset_ && state.presetTextFresh && !state.presetOverwriteConfirm;
    if (fresh) {
      editText_.clear();
      state.presetTextFresh = false;
    }
    if (editText_.size() < 60) editText_.push_back(ch);
    return true;
  }
  return false;
}

void Panel::setWidgetValue(Shared& shared, PanelState& state, const Widget& w,
                           double value) {
  shared.set(w.param, value);
  state.presetDirty = true;
}

void Panel::cycleWidget(Shared& shared, PanelState& state, const Widget& w,
                        int dir) {
  const ParamSpec& spec = kParamSpecs[w.param];
  if (spec.toggled) {
    shared.set(w.param, shared.get(w.param) > 0.5 ? 0.0 : 1.0);
  } else if (spec.stepped) {
    const bool is560 = w.param >= P_560_31 && w.param <= P_560_16K;
    const double step = is560 ? 2.0 : 1.0;
    const double lo = spec.min;
    const double hi = spec.max;
    double cur = std::round(shared.get(w.param) / step) * step;
    cur += dir * step;
    if (cur > hi) cur = lo;
    if (cur < lo) cur = hi;
    shared.set(w.param, cur);
  } else {
    shared.set(w.param, shared.get(w.param) + dir * 0.05 * (spec.max - spec.min));
  }
  state.presetDirty = true;
}

void Panel::tick(const Shared& shared, PanelState& state) {
  state.inL = shared.inPeakLDb.load(std::memory_order_relaxed);
  state.inR = shared.inPeakRDb.load(std::memory_order_relaxed);
  state.outL = shared.outPeakLDb.load(std::memory_order_relaxed);
  state.outR = shared.outPeakRDb.load(std::memory_order_relaxed);
  state.outPeakHold = std::max(state.outPeakHold - 0.25f, std::max(state.outL, state.outR));
}

std::vector<Panel::WidgetRect> Panel::widgetRects() const {
  std::vector<WidgetRect> out;
  for (const Widget& w : widgets_) {
    WidgetRect r;
    r.param = w.param;
    r.x = w.x;
    r.y = w.y;
    r.w = w.w;
    r.h = w.h;
    r.r = w.r;
    r.label = w.label ? w.label : "";
    r.knob = w.kind == Kind::Knob || w.kind == Kind::Concentric;
    r.toggle = w.kind == Kind::Pill || w.kind == Kind::Power;
    out.push_back(r);
  }
  return out;
}

} // namespace eqs
