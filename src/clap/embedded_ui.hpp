// EQ Suite — REAPER TCP/MCP embedded strip
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Full control surface for the mixer strip: the same model-specific knobs,
// faders and switches as the editor, skinned with the selected module's
// faceplate colours, plus an interactive response curve whose nodes can be
// dragged, wheeled for Q and double-clicked to reset.  Narrow MCP strips
// scroll; wide TCP strips use a three-column grid.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <cairo.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "clap/embedded_layout.hpp"
#include "clap/reaper_embed.hpp"
#include "dsp/curve_nodes.hpp"
#include "dsp/response.hpp"
#include "params.hpp"
#include "ui/skin.hpp"
#include "value_text.hpp"

namespace eqs {
namespace embed_detail {

using eqs::Rgb;
using eqs::Skin;
using eqs::skinFor;

inline void setRgb(cairo_t* cr, Rgb c, double a = 1.0) {
  cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

inline double clamp01(double v) {
  return std::max(0.0, std::min(1.0, v));
}

inline double knobAngle(double f) {
  constexpr double kPi = 3.14159265358979323846;
  return (135.0 + 270.0 * clamp01(f)) * kPi / 180.0;
}

inline void roundRect(cairo_t* cr, double x, double y, double w, double h,
                      double r) {
  constexpr double kPi = 3.14159265358979323846;
  r = std::min(r, std::min(w, h) * 0.5);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -kPi / 2, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, kPi / 2);
  cairo_arc(cr, x + r, y + h - r, r, kPi / 2, kPi);
  cairo_arc(cr, x + r, y + r, r, kPi, 3 * kPi / 2);
  cairo_close_path(cr);
}

inline bool isToggleParam(uint32_t p) {
  return kParamSpecs[p].toggled;
}

inline int modelOf(const Shared& shared) {
  return std::clamp(static_cast<int>(shared.get(P_MODEL) + 0.5), 0, 7);
}

inline std::string pillLabel(uint32_t param, const char* label,
                             const Shared& shared) {
  if (param == P_MODEL) {
    return kModelLabels[modelOf(shared)];
  }
  if (param == P_OVERSAMPLE) {
    return "OS " + formatParamValue(shared, param, shared.get(param));
  }
  return formatParamValue(shared, param, shared.get(param));
}

inline bool pillLit(uint32_t param, const Shared& shared) {
  const ParamSpec& spec = kParamSpecs[param];
  if (param == P_MODEL) return true;
  if (spec.toggled) return shared.get(param) > 0.5;
  if (spec.stepped && spec.labels.count > 0) {
    return std::fabs(shared.get(param) - spec.def) > 0.25;
  }
  return shared.get(param) > 0.001;
}

inline bool cellContains(const embed::Cell& c, double x, double y) {
  return x >= c.x && x <= c.x + c.w && y >= c.y && y <= c.y + c.h;
}

inline double clampRange(double v, double lo, double hi) {
  return std::max(lo, std::min(v, hi));
}

inline double faderValueAt(const embed::Cell& c, double y) {
  const double thumbH = clampRange(c.h * 0.16, 22.0, 44.0);
  const double inset = thumbH * 0.5 + 2.0;
  const double top = c.y + inset;
  const double bottom = c.y + c.h - inset;
  if (bottom <= top) return 0.0;
  return clamp01((bottom - y) / (bottom - top));
}

// Curve geometry shared by drawing and interaction.
struct CurveRect {
  double x, y, w, h;
};
inline CurveRect curveRect(const embed::Cell& c) {
  return {c.x + 4.0, c.y + 16.0, c.w - 8.0, c.h - 22.0};
}
inline double curveFreqX(double hz, const CurveRect& r) {
  const double t = std::log(std::max(hz, 20.0) / 20.0) / std::log(1000.0);
  return r.x + clamp01(t) * r.w;
}
inline double curveDbY(double db, const CurveRect& r) {
  return r.y + clamp01((24.0 - db) / 48.0) * r.h;
}
inline float curveFreqAt(double x, const CurveRect& r) {
  const double t = clamp01((x - r.x) / std::max(1.0, r.w));
  return static_cast<float>(20.0 * std::pow(1000.0, t));
}
inline float curveDbAt(double y, const CurveRect& r) {
  const double t = clamp01((y - r.y) / std::max(1.0, r.h));
  return static_cast<float>(24.0 - t * 48.0);
}

} // namespace embed_detail

using embed::Cell;
using embed::Kind;
using eqs::Rgb;
using eqs::Skin;
using embed_detail::clamp01;
using embed_detail::clampRange;
using embed_detail::cellContains;
using embed_detail::curveDbAt;
using embed_detail::curveDbY;
using embed_detail::curveFreqAt;
using embed_detail::curveFreqX;
using embed_detail::curveRect;
using embed_detail::CurveRect;
using embed_detail::faderValueAt;
using embed_detail::isToggleParam;
using embed_detail::knobAngle;
using embed_detail::modelOf;
using embed_detail::pillLabel;
using embed_detail::pillLit;
using embed_detail::roundRect;
using embed_detail::setRgb;
using embed_detail::skinFor;

class EmbeddedPanel {
public:
  EmbeddedPanel() = default;
  ~EmbeddedPanel() { releaseFont(); }
  EmbeddedPanel(const EmbeddedPanel&) = delete;
  EmbeddedPanel& operator=(const EmbeddedPanel&) = delete;

  void setResourceDir(std::string dir) { resourceDir_ = std::move(dir); }

  bool consumeOpenUi() {
    const bool v = openRequested_;
    openRequested_ = false;
    return v;
  }

  void reset() {
    cellsLayout_.width = 0.0;
    cellsLayout_.height = 0.0;
    viewW_ = viewH_ = 0.0;
    layoutModel_ = -1;
    scrollY_ = 0.0;
    scrollDrag_ = false;
    dragParam_ = -1;
    dragCell_ = -1;
    dragFader_ = false;
    dragNode_ = -1;
    openRequested_ = false;
    lastDownValid_ = false;
    cacheValid_ = false;
    selectedBand_ = -1;
  }

  reaper::INT_PTR handle(Shared& shared, int msg, void* p1, void* p2) {
    switch (msg) {
      case reaper::WM_IS_SUPPORTED: return 1;
      case reaper::WM_NOBORDER: return 1;
      case reaper::WM_CREATE: ensureFont(); return 0;
      case reaper::WM_DESTROY: reset(); releaseFont(); return 0;
      case reaper::WM_HITTEST: return 0;
      case reaper::WM_GETMINMAXINFO: return sizeHints(p2);
      case reaper::WM_PAINT: return paint(shared, p1, p2);
      case reaper::WM_SETCURSOR: return 0;
      default: break;
    }
    if (msg >= reaper::WM_MOUSEMOVE && msg <= reaper::WM_MOUSEWHEEL) {
      return mouse(shared, msg, p2);
    }
    return 0;
  }

private:
  void ensureFont() {
    if (font_) return;
    fallbackFont_ = cairo_toy_font_face_create(
        "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    font_ = fallbackFont_;
    FT_Library lib = nullptr;
    if (FT_Init_FreeType(&lib) != 0) return;
    FT_Face face = nullptr;
    const std::string path = resourceDir_ + "/Jost-ExtraBold.ttf";
    if (FT_New_Face(lib, path.c_str(), 0, &face) != 0) {
      FT_Done_FreeType(lib);
      return;
    }
    cairo_font_face_t* cf = cairo_ft_font_face_create_for_ft_face(face, 0);
    ft_ = lib;
    ftFace_ = face;
    font_ = cf;
  }

  void releaseFont() {
    if (font_ && font_ != fallbackFont_) cairo_font_face_destroy(font_);
    if (fallbackFont_) cairo_font_face_destroy(fallbackFont_);
    font_ = nullptr;
    fallbackFont_ = nullptr;
    if (ftFace_) {
      FT_Done_Face(static_cast<FT_Face>(ftFace_));
      ftFace_ = nullptr;
    }
    if (ft_) {
      FT_Done_FreeType(static_cast<FT_Library>(ft_));
      ft_ = nullptr;
    }
  }

  reaper::INT_PTR sizeHints(void* p2) const {
    auto* hints = static_cast<reaper::SizeHints*>(p2);
    if (!hints) return 0;
    const int context = hints->flags & 15;
    if (context == 2) { // MCP: tall narrow strip
      hints->preferred_aspect = 5461;  // 1:12
      hints->minimum_aspect = 3277;    // 1:20
    } else if (context == 1) { // TCP
      hints->preferred_aspect = 16384; // 1:4
      hints->minimum_aspect = 10922;   // 1:6
    } else {
      hints->preferred_aspect = 13107; // 1:5
      hints->minimum_aspect = 9362;    // 1:7
    }
    hints->min_width = 40;
    hints->min_height = 20;
    hints->max_width = 420;
    hints->max_height = 1600;
    return 1;
  }

  double maxScroll() const {
    return std::max(0.0, cellsLayout_.height - viewH_);
  }
  bool scrollNeeded() const { return cellsLayout_.height > viewH_ + 0.5; }
  double scrollbarW() const { return clampRange(viewW_ * 0.10, 8.0, 12.0); }
  embed::Rect scrollTrack() const {
    const double w = scrollbarW();
    return {viewW_ - w - 1.0, 3.0, w, std::max(1.0, viewH_ - 6.0)};
  }
  embed::Rect scrollThumb() const {
    embed::Rect t = scrollTrack();
    const double total = std::max(cellsLayout_.height, viewH_);
    const double th = std::max(24.0, t.h * (viewH_ / std::max(1.0, total)));
    const double maxY = std::max(0.0, t.h - th);
    const double my = maxScroll() > 0.0 ? maxScroll() : 1.0;
    const double ty = t.y + maxY * clamp01(scrollY_ / my);
    return {t.x, ty, t.w, std::min(th, t.h)};
  }

  void syncView(Shared& shared, double W, double H) {
    const int model = modelOf(shared);
    if (viewW_ == W && viewH_ == H && cellsLayout_.width == W &&
        layoutModel_ == model) {
      return;
    }
    viewW_ = W;
    viewH_ = H;
    layoutModel_ = model;
    cellsLayout_ = embed::buildLayout(W, H, model);
    scrollY_ = std::max(0.0, std::min(scrollY_, maxScroll()));
    dragParam_ = -1;
    dragCell_ = -1;
    dragFader_ = false;
    dragNode_ = -1;
    scrollDrag_ = false;
    cacheValid_ = false;
    selectedBand_ = -1;
  }

  void drawScrollbar(cairo_t* cr, double W, double H) {
    if (!scrollNeeded()) return;
    const embed::Rect t = scrollTrack();
    const embed::Rect th = scrollThumb();
    roundRect(cr, t.x, t.y, t.w, t.h, t.w * 0.5);
    cairo_set_source_rgba(cr, 0.02, 0.025, 0.035, 0.85);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.10);
    roundRect(cr, t.x + 0.5, t.y + 0.5, t.w - 1.0, t.h - 1.0, t.w * 0.5);
    cairo_stroke(cr);
    roundRect(cr, th.x, th.y, th.w, th.h, th.w * 0.5);
    setRgb(cr, {0.58, 0.62, 0.68}, 0.92);
    cairo_fill(cr);
    (void)W;
    (void)H;
  }

  void text(cairo_t* cr, const std::string& s, double x, double y, double size,
            int align, Rgb col, double alpha = 1.0) {
    if (!font_ || s.empty()) return;
    cairo_set_font_face(cr, font_);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, s.c_str(), &ext);
    double tx = x;
    if (align == 1) tx -= ext.width * 0.5 + ext.x_bearing;
    else if (align == 2) tx -= ext.width + ext.x_bearing;
    setRgb(cr, col, alpha);
    cairo_move_to(cr, tx, y);
    cairo_show_text(cr, s.c_str());
    cairo_new_path(cr);
  }

  double fitSize(cairo_t* cr, const std::string& s, double maxW,
                 double start, double minSize) {
    double size = start;
    if (!font_) return size;
    cairo_set_font_face(cr, font_);
    while (size > minSize) {
      cairo_set_font_size(cr, size);
      cairo_text_extents_t ext;
      cairo_text_extents(cr, s.c_str(), &ext);
      if (ext.width <= maxW) break;
      size -= 0.25;
    }
    return std::max(size, minSize);
  }

  void tick(Shared& shared) {
    inL_ = shared.inPeakLDb.load(std::memory_order_relaxed);
    inR_ = shared.inPeakRDb.load(std::memory_order_relaxed);
    outL_ = shared.outPeakLDb.load(std::memory_order_relaxed);
    outR_ = shared.outPeakRDb.load(std::memory_order_relaxed);
    outPeakHold_ = std::max(outPeakHold_ - 0.25f, std::max(outL_, outR_));
  }

  bool unchanged(const Shared& shared) const {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      if (shared.get(p) != cachedValues_[p]) return false;
    }
    return inL_ == cachedInL_ && inR_ == cachedInR_ &&
           outL_ == cachedOutL_ && outR_ == cachedOutR_ &&
           outPeakHold_ == cachedOutPeakHold_;
  }

  void remember(const Shared& shared) {
    for (uint32_t p = 0; p < P_COUNT; ++p) cachedValues_[p] = shared.get(p);
    cachedInL_ = inL_;
    cachedInR_ = inR_;
    cachedOutL_ = outL_;
    cachedOutR_ = outR_;
    cachedOutPeakHold_ = outPeakHold_;
    cacheValid_ = true;
  }

  reaper::INT_PTR paint(Shared& shared, void* p1, void* p2) {
    auto* bitmap = static_cast<reaper::IBitmap*>(p1);
    auto* info = static_cast<reaper::DrawInfo*>(p2);
    if (!bitmap || !info) return 0;
    const int bw = bitmap->getWidth();
    const int bh = bitmap->getHeight();
    if (bw <= 0 || bh <= 0) return 0;
    ensureFont();
    syncView(shared, static_cast<double>(bw), static_cast<double>(bh));
    tick(shared);
    const bool optional = (info->flags & reaper::kDrawInfoPaintOptional) != 0;
    if (optional && cacheValid_ && unchanged(shared)) return 0;

    std::vector<uint32_t> pixels(static_cast<size_t>(bw) * bh, 0xff000000u);
    cairo_surface_t* surface = cairo_image_surface_create_for_data(
        reinterpret_cast<unsigned char*>(pixels.data()), CAIRO_FORMAT_ARGB32,
        bw, bh, bw * 4);
    if (!surface || cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
      if (surface) cairo_surface_destroy(surface);
      return 0;
    }
    cairo_t* cr = cairo_create(surface);
    if (!cr) {
      cairo_surface_destroy(surface);
      return 0;
    }
    drawView(cr, shared);
    unsigned int* bits = bitmap->getBits();
    if (!bits) {
      cairo_destroy(cr);
      cairo_surface_destroy(surface);
      return 0;
    }
    const int rowSpan = bitmap->getRowSpan();
    const bool flipped = bitmap->isFlipped();
    for (int y = 0; y < bh; ++y) {
      const int src = flipped ? (bh - 1 - y) : y;
      std::memcpy(bits + static_cast<size_t>(y) * rowSpan,
                  pixels.data() + static_cast<size_t>(src) * bw,
                  static_cast<size_t>(bw) * sizeof(uint32_t));
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    remember(shared);
    return 1;
  }

  // -------------------------------------------------------------------------
  // Painting
  // -------------------------------------------------------------------------
  void drawView(cairo_t* cr, const Shared& shared) {
    cairo_save(cr);
    cairo_rectangle(cr, 0.0, 0.0, viewW_, viewH_);
    cairo_clip(cr);
    cairo_translate(cr, 0.0, -scrollY_);
    drawContent(cr, shared);
    cairo_restore(cr);
    drawScrollbar(cr, viewW_, viewH_);
    if (dragParam_ >= 0 && dragParam_ < static_cast<int>(P_COUNT)) {
      drawValueBubble(cr, static_cast<uint32_t>(dragParam_), shared, viewW_);
    }
  }

  void drawContent(cairo_t* cr, const Shared& shared) {
    const auto& L = cellsLayout_;
    const double W = L.width;
    const double H = L.height;
    const Skin skin = skinFor(modelOf(shared));

    cairo_pattern_t* bg = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, skin.bodyTop.r, skin.bodyTop.g,
                                     skin.bodyTop.b);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, skin.bodyBottom.r,
                                     skin.bodyBottom.g, skin.bodyBottom.b);
    cairo_set_source(cr, bg);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    cairo_pattern_destroy(bg);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
    cairo_rectangle(cr, 0.5, 0.5, W - 1.0, H - 1.0);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
    cairo_rectangle(cr, 1.0, 1.0, W - 2.0, H - 2.0);
    cairo_stroke(cr);

    drawHeader(cr, shared, skin);

    const Rgb panelFill = mix(skin.bodyTop, skin.bodyBottom, 0.48);
    for (const auto& s : L.sections) {
      roundRect(cr, s.x, s.y, s.w, s.h, 4);
      setRgb(cr, panelFill, 0.82);
      cairo_fill(cr);
      cairo_set_line_width(cr, 1.0);
      setRgb(cr, skin.legendDim, 0.28);
      roundRect(cr, s.x + 0.5, s.y + 0.5, s.w - 1.0, s.h - 1.0, 4);
      cairo_stroke(cr);
      const double hfs = std::clamp(W * 0.052, 7.5, 10.5);
      text(cr, s.title, s.x + 5.0, s.y + hfs + 1.5, hfs, 0, skin.legendDim);
      setRgb(cr, skin.legendDim, 0.22);
      cairo_move_to(cr, s.x + 5.0, s.y + L.secHeadH - 1.0);
      cairo_line_to(cr, s.x + s.w - 5.0, s.y + L.secHeadH - 1.0);
      cairo_stroke(cr);
    }

    for (const auto& c : L.cells) {
      if (c.kind == Kind::Knob) drawKnob(cr, c, shared, skin);
      else if (c.kind == Kind::Pill) drawPillCell(cr, c, shared, skin);
      else if (c.kind == Kind::Fader) drawFader(cr, c, shared, skin);
      else if (c.kind == Kind::Curve) drawCurveCell(cr, c, shared, skin);
    }
    drawMeters(cr, L.meterRect, shared, skin);
  }

  void drawHeader(cairo_t* cr, const Shared& shared, const Skin& skin) {
    const auto& L = cellsLayout_;
    const double W = L.width;
    const double top = L.headY * 0.5;
    const double barH = L.headY + L.headH + L.headY * 0.5;
    cairo_pattern_t* bar = cairo_pattern_create_linear(0, top, 0, barH);
    cairo_pattern_add_color_stop_rgb(bar, 0.0, skin.headerBg.r * 1.35,
                                     skin.headerBg.g * 1.35,
                                     skin.headerBg.b * 1.35);
    cairo_pattern_add_color_stop_rgb(bar, 1.0, skin.headerBg.r * 0.75,
                                     skin.headerBg.g * 0.75,
                                     skin.headerBg.b * 0.75);
    cairo_rectangle(cr, 0, top, W, barH - top);
    cairo_set_source(cr, bar);
    cairo_fill(cr);
    cairo_pattern_destroy(bar);
    setRgb(cr, skin.tabOn, 0.72);
    cairo_rectangle(cr, 0, barH - 1.5, W, 1.5);
    cairo_fill(cr);

    const bool on = shared.get(P_ENABLED) > 0.5;
    const double pcx = L.powerRect.x + L.powerRect.w * 0.5;
    const double pcy = L.powerRect.y + L.powerRect.h * 0.5;
    const double pr = std::min(L.headH * 0.31, 9.5);
    constexpr double kPi = 3.14159265358979323846;
    cairo_arc(cr, pcx, pcy, pr, 0, 2 * kPi);
    setRgb(cr, mix(skin.headerBg, {0, 0, 0}, 0.4));
    cairo_fill(cr);
    cairo_arc(cr, pcx, pcy, pr - 1.3, 0, 2 * kPi);
    setRgb(cr, on ? skin.tabOn : mix(skin.legendDim, skin.headerBg, 0.5));
    cairo_set_line_width(cr, 1.8);
    cairo_new_path(cr);
    cairo_arc(cr, pcx, pcy, pr * 0.52, -kPi / 2 + 0.6, -kPi / 2 + 2 * kPi - 0.6);
    cairo_stroke(cr);
    cairo_move_to(cr, pcx, pcy - pr * 0.66);
    cairo_line_to(cr, pcx, pcy - 0.5);
    cairo_stroke(cr);

    const double leftEdge = L.powerRect.x + L.powerRect.w + 2.0;
    const double rightEdge = L.innerX + L.innerW - 2.0;
    const std::string title = "EQ SUITE";
    const double maxTitleW = std::max(12.0, rightEdge - leftEdge);
    if (maxTitleW >= 22.0) {
      const double titleSize = fitSize(cr, title, maxTitleW,
                                       std::clamp(L.headH * 0.42, 7.5, 11.5), 5.5);
      text(cr, title, (leftEdge + rightEdge) * 0.5,
           L.headY + L.headH * 0.5 + titleSize * 0.35, titleSize, 1,
           contrastInk(skin.headerBg));
    }
  }

  void drawKnob(cairo_t* cr, const Cell& c, const Shared& shared,
                const Skin& skin) {
    const auto& L = cellsLayout_;
    const double value = shared.get(c.param);
    const ParamSpec& spec = kParamSpecs[c.param];
    const int model = modelOf(shared);
    const double span = spec.max - spec.min;
    const double frac = span > 0.0
                            ? clamp01((std::min(value, spec.max) - spec.min) /
                                      span)
                            : 0.0;
    const bool list = L.listMode;
    double d = 0.0, cx = 0.0, cy = 0.0, labelSize = 0.0;
    if (list) {
      d = std::max(9.0, std::min(c.h - 8.0, c.w * 0.40));
      const double r0 = d * 0.5;
      cx = c.x + r0 + 3.0;
      cy = c.y + c.h * 0.5;
      labelSize = std::clamp(d * 0.30, 6.6, 9.5);
    } else {
      labelSize = std::clamp(std::min(c.w * 0.13, L.knobH * 0.17), 6.0, 8.5);
      const double reserve = labelSize * 2.0 + 4.0;
      const double availH = std::max(6.0, c.h - reserve);
      d = std::min(c.w * 0.60, availH * 0.94);
      d = std::max(d, 6.0);
      cx = c.x + c.w * 0.5;
      cy = c.y + 2.0 + d * 0.5 + std::max(0.0, (availH - d) * 0.5);
    }
    const double r = d * 0.5;
    constexpr double kPi = 3.14159265358979323846;

    // Tick scale.
    setRgb(cr, skin.legendDim, 0.55);
    cairo_set_line_width(cr, 1.0);
    const int ticks = (spec.stepped && spec.labels.count > 0 && spec.labels.count <= 11)
                          ? spec.labels.count
                          : 10;
    for (int i = 0; i <= ticks; ++i) {
      const double a = knobAngle(static_cast<double>(i) / std::max(1, ticks));
      cairo_move_to(cr, cx + std::cos(a) * r * 1.10,
                    cy + std::sin(a) * r * 1.10);
      cairo_line_to(cr, cx + std::cos(a) * r * 1.22,
                    cy + std::sin(a) * r * 1.22);
      cairo_stroke(cr);
    }
    // Body.
    cairo_arc(cr, cx + 0.6, cy + 1.3, r * 1.02, 0, 2 * kPi);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.30);
    cairo_fill(cr);
    cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
    setRgb(cr, skin.knobSkirt);
    cairo_fill(cr);
    Rgb capCol = skin.knobCap;
    if (model == 2) {
      const int accent = c.param >= P_SSL_LF_FREQ && c.param <= P_SSL_LF_BELL ? 0
                         : c.param >= P_SSL_LMF_FREQ && c.param <= P_SSL_LMF_DIV3 ? 1
                         : c.param >= P_SSL_HMF_FREQ && c.param <= P_SSL_HMF_MUL3 ? 2
                         : c.param >= P_SSL_HF_FREQ && c.param <= P_SSL_HF_BELL ? 3
                         : 4;
      capCol = skin.accent[accent];
    } else if (model == 3) {
      const bool band = c.param == P_1073_HIGH_GAIN || c.param == P_1073_MID_GAIN ||
                        c.param == P_1073_LOW_GAIN;
      capCol = band ? skin.knobCap : Rgb{0.12, 0.13, 0.15};
    } else if (model == 4) {
      capCol = c.param == P_MAAG_AIR_GAIN ? skin.accent[0] : skin.knobCap;
    }
    const Rgb hi = mix(capCol, {1, 1, 1}, 0.16);
    const Rgb lo = mix(capCol, {0, 0, 0}, 0.22);
    cairo_pattern_t* cap = cairo_pattern_create_linear(
        cx, cy - r * 0.82, cx, cy + r * 0.82);
    cairo_pattern_add_color_stop_rgb(cap, 0.0, hi.r, hi.g, hi.b);
    cairo_pattern_add_color_stop_rgb(cap, 0.55, capCol.r, capCol.g, capCol.b);
    cairo_pattern_add_color_stop_rgb(cap, 1.0, lo.r, lo.g, lo.b);
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, r * 0.80, 0, 2 * kPi);
    cairo_set_source(cr, cap);
    cairo_fill(cr);
    cairo_pattern_destroy(cap);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.knobEdge, 0.5);
    cairo_arc(cr, cx, cy, r * 0.80, 0, 2 * kPi);
    cairo_stroke(cr);
    const double a = knobAngle(frac);
    cairo_set_line_width(cr, std::max(1.6, r * 0.15));
    setRgb(cr, contrastInk(capCol), 0.95);
    cairo_move_to(cr, cx + std::cos(a) * r * 0.24,
                  cy + std::sin(a) * r * 0.24);
    cairo_line_to(cr, cx + std::cos(a) * r * 0.76,
                  cy + std::sin(a) * r * 0.76);
    cairo_stroke(cr);

    const std::string lab = c.label ? c.label : "";
    const std::string val = formatParamValue(shared, c.param, value);
    const Rgb labelCol = skin.legend;
    const Rgb valueCol = mix(skin.legend, skin.legendDim, 0.25);
    if (list) {
      const double tx = c.x + d + 6.0;
      const double maxW = std::max(8.0, c.x + c.w - tx - 2.0);
      const double ls = fitSize(cr, lab, maxW, labelSize, 5.2);
      text(cr, lab, tx, c.y + c.h * 0.5 - 1.5, ls, 0, labelCol);
      const double vs = fitSize(cr, val, maxW, std::max(6.2, labelSize - 0.4), 5.2);
      text(cr, val, tx, c.y + c.h * 0.5 + vs + 1.5, vs, 0, valueCol);
    } else {
      const double maxW = std::max(8.0, c.w - 4.0);
      const double ls = fitSize(cr, lab, maxW, labelSize, 5.2);
      const double vs = fitSize(cr, val, maxW, std::max(6.0, labelSize - 0.4), 5.2);
      text(cr, lab, cx, c.y + c.h - 10.0, ls, 1, labelCol);
      text(cr, val, cx, c.y + c.h - 1.5, vs, 1, valueCol);
    }
  }

  void drawPillCell(cairo_t* cr, const Cell& c, const Shared& shared,
                    const Skin& skin) {
    const ParamSpec& spec = kParamSpecs[c.param];
    const double value = shared.get(c.param);
    const bool isMppMode = (c.param == P_MPP1_MODE || c.param == P_MPP2_MODE ||
                            c.param == P_MPP3_MODE || c.param == P_MPP4_MODE);
    const bool isOs = c.param == P_OVERSAMPLE;
    const bool isModel = c.param == P_MODEL;
    const bool on = spec.toggled ? value > 0.5
                                 : std::fabs(value - spec.def) > 0.25;
    Rgb fill = on ? skin.btnOn : skin.btnOff;
    if (isMppMode) {
      if (value > 0.5 && value < 1.5) fill = Rgb{0.20, 0.56, 0.32};
      else if (value > 1.5) fill = Rgb{0.74, 0.18, 0.14};
      else fill = skin.btnOff;
    } else if (isOs || isModel) {
      fill = skin.btnOff;
    }
    roundRect(cr, c.x, c.y, c.w, c.h, 3.0);
    setRgb(cr, fill);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, mix(fill, {0, 0, 0}, 0.4), 0.9);
    cairo_stroke(cr);
    const Rgb ink = contrastInk(fill);
    std::string val = pillLabel(c.param, c.label, shared);
    if (isModel && c.w < 64.0) {
      static const char* kShort[8] = {"Graphic", "Passive", "Console G",
                                      "Classic", "AIR EQ", "4-Band",
                                      "Stepped", "Parallel"};
      val = kShort[std::clamp(modelOf(shared), 0, 7)];
    }
    const std::string cap = isMppMode ? "MODE" : (c.label ? c.label : "");
    const double cx = c.x + c.w * 0.5;
    if (isModel || isOs || cap.empty() || c.h < 17.0) {
      const double fs = fitSize(cr, val, c.w - 6.0,
                                std::clamp(c.h * 0.50, 6.5, 10.5), 5.2);
      text(cr, val, cx, c.y + c.h * 0.5 + fs * 0.34, fs, 1, ink);
    } else {
      const bool tight = c.h < 24.0;
      const double fsCap =
          fitSize(cr, cap, c.w - 6.0, tight ? std::min(7.2, c.h * 0.31) : 7.2,
                  5.0);
      text(cr, cap, cx, c.y + (tight ? c.h * 0.43 : 10.5), fsCap, 1, ink,
           0.82);
      const double fsVal = fitSize(cr, val, c.w - 6.0,
                                   tight ? std::min(9.0, c.h * 0.40) : 9.0, 5.5);
      text(cr, val, cx, c.y + c.h - (tight ? 3.5 : 4.0), fsVal, 1, ink, 1.0);
    }
  }

  void drawFader(cairo_t* cr, const Cell& c, const Shared& shared,
                 const Skin& skin) {
    const auto& L = cellsLayout_;
    const ParamSpec& spec = kParamSpecs[c.param];
    const double value = shared.get(c.param);
    const double f = clamp01((value - spec.min) / std::max(1.0e-6, spec.max - spec.min));
    const double thumbH = clampRange(c.h * 0.12, 18.0, 40.0);
    const double thumbW = clampRange(c.w * 0.46, 14.0, 26.0);
    const double inset = thumbH * 0.5 + 2.0;
    const double top = c.y + inset;
    const double bottom = c.y + c.h - inset;
    const bool outFader = c.param == P_OUTPUT;
    const double cx = L.listMode ? c.x + c.w * (outFader ? 0.74 : 0.60)
                                 : c.x + c.w * 0.64;
    const double trackW = clampRange(c.w * 0.10, 6.0, 10.0);
    const double hy = bottom - f * (bottom - top);
    const Rgb labelCol = skin.legend;
    const Rgb valueCol = mix(skin.legend, skin.legendDim, 0.25);
    if (L.listMode) {
      const std::string lab = outFader ? "OUT" : (c.label ? c.label : "");
      const std::string val = formatParamValue(shared, c.param, value);
      const double tx = c.x + 2.0;
      const double maxW = std::max(10.0, (cx - trackW * 0.5 - 6.0) - tx);
      const double ls = fitSize(cr, lab, maxW, 8.6, 5.2);
      const double vs = fitSize(cr, val, maxW, 8.2, 5.2);
      text(cr, lab, tx, c.y + c.h * 0.5 - 1.5, ls, 0, labelCol);
      text(cr, val, tx, c.y + c.h * 0.5 + vs + 1.5, vs, 0, valueCol);
    } else {
      text(cr, c.label ? c.label : "", c.x + c.w * 0.5, c.y + c.h - 10.0, 7.6,
           1, labelCol);
      text(cr, formatParamValue(shared, c.param, value),
           c.x + c.w * 0.5, c.y + c.h - 1.5, 7.4, 1, valueCol);
    }
    setRgb(cr, skin.legendDim, 0.45);
    cairo_set_line_width(cr, 1.0);
    const double sx = L.listMode ? cx - 14.0 : c.x + c.w * 0.16;
    cairo_move_to(cr, sx, top);
    cairo_line_to(cr, sx, bottom);
    cairo_stroke(cr);
    for (int i = 0; i <= 8; ++i) {
      const double frac = i / 8.0;
      const double ty = bottom - frac * (bottom - top);
      const double len = (i == 4) ? 6.0 : 3.0;
      cairo_move_to(cr, sx, ty);
      cairo_line_to(cr, sx + len, ty);
      cairo_stroke(cr);
    }
    roundRect(cr, cx - trackW * 0.5, top, trackW, bottom - top, 4.0);
    setRgb(cr, mix(skin.bodyBottom, {0, 0, 0}, 0.55));
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.legendDim, 0.18);
    cairo_move_to(cr, cx, top + 2.0);
    cairo_line_to(cr, cx, bottom - 2.0);
    cairo_stroke(cr);
    roundRect(cr, cx - thumbW * 0.5, hy - thumbH * 0.5, thumbW, thumbH, 4.0);
    setRgb(cr, outFader ? skin.btnOn : skin.knobCap);
    cairo_fill(cr);
    setRgb(cr, skin.btnTextOn, 0.25);
    roundRect(cr, cx - thumbW * 0.5 + 0.5, hy - thumbH * 0.5 + 0.5,
              thumbW - 1.0, thumbH - 1.0, 4.0);
    cairo_stroke(cr);
    if (!L.listMode && c.w >= 58.0) {
      const double fs = std::clamp(c.w * 0.11, 5.5, 7.0);
      if (outFader) {
        text(cr, "+12", sx - 3.0, top + fs * 0.4, fs, 2, skin.legendDim);
        text(cr, "0", sx - 3.0, (top + bottom) * 0.5 + fs * 0.3, fs, 2, skin.legendDim);
        text(cr, "-12", sx - 3.0, bottom + fs * 0.2, fs, 2, skin.legendDim);
      }
    }
  }

  void drawCurveCell(cairo_t* cr, const Cell& c, const Shared& shared,
                     const Skin& skin) {
    roundRect(cr, c.x, c.y, c.w, c.h, 4.0);
    cairo_set_source_rgb(cr, 0.030, 0.038, 0.050);
    cairo_fill_preserve(cr);
    setRgb(cr, skin.legendDim, 0.35);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    const CurveRect r = curveRect(c);
    // Grid.
    cairo_set_line_width(cr, 1.0);
    for (double f : {30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0,
                     10000.0}) {
      const double x = curveFreqX(f, r);
      cairo_set_source_rgba(cr, 0.22, 0.29, 0.38, 0.32);
      cairo_move_to(cr, x, r.y);
      cairo_line_to(cr, x, r.y + r.h);
      cairo_stroke(cr);
    }
    for (double db : {-24.0, -12.0, 0.0, 12.0, 24.0}) {
      const double y = curveDbY(db, r);
      cairo_set_source_rgba(cr, 0.22, 0.29, 0.38, db == 0.0 ? 0.62 : 0.24);
      cairo_move_to(cr, r.x, y);
      cairo_line_to(cr, r.x + r.w, y);
      cairo_stroke(cr);
    }
    // Curve.
    const Controls ctl = controlsFrom(shared);
    const int model = modelOf(shared);
    const int steps = std::max(24, static_cast<int>(r.w));
    cairo_move_to(cr, r.x, r.y + r.h * 0.5);
    for (int i = 0; i <= steps; ++i) {
      const double t = static_cast<double>(i) / steps;
      const double f = 20.0 * std::pow(1000.0, t);
      const double db = modelResponseDb(model, ctl, static_cast<float>(f));
      const double x = r.x + t * r.w;
      const double y = curveDbY(db, r);
      if (i == 0) cairo_move_to(cr, x, y);
      else cairo_line_to(cr, x, y);
    }
    setRgb(cr, {0.58, 0.94, 0.74}, 0.95);
    cairo_set_line_width(cr, 1.8);
    cairo_stroke(cr);
    // Nodes.
    std::vector<CurveNode> nodes;
    buildCurveNodes(ctl, nodes);
    for (size_t i = 0; i < nodes.size(); ++i) {
      const CurveNode& n = nodes[i];
      const double x = curveFreqX(n.freq, r);
      const double y = curveDbY(n.gainDb, r);
      const bool sel = static_cast<int>(i) == selectedBand_;
      const Rgb col = skin.accent[std::clamp(n.accent, 0, 4)];
      if (sel) {
        cairo_arc(cr, x, y, 6.5, 0, 2 * 3.14159265358979323846);
        cairo_set_source_rgba(cr, 1, 1, 1, 0.85);
        cairo_fill(cr);
      }
      cairo_arc(cr, x, y, sel ? 4.5 : 3.6, 0, 2 * 3.14159265358979323846);
      setRgb(cr, col);
      cairo_fill_preserve(cr);
      cairo_set_source_rgba(cr, 0.05, 0.06, 0.08, 0.9);
      cairo_set_line_width(cr, 1.0);
      cairo_stroke(cr);
    }
  }

  void drawMeters(cairo_t* cr, const embed::Rect& mr, const Shared& shared,
                  const Skin& skin) {
    if (mr.w < 8.0 || mr.h < 8.0) return;
    const double gap = std::max(1.0, mr.w * 0.02);
    const double barW = std::max(4.0, (mr.w - 4.0 * gap) / 3.0);
    const double x0 = mr.x + gap;
    const double x1 = x0 + barW + gap;
    const double x2 = x1 + barW + gap;
    drawLevelBar(cr, x0, mr.y, barW, mr.h, inL_, skin);
    drawLevelBar(cr, x1, mr.y, barW, mr.h, inR_, skin);
    drawLevelBar(cr, x2, mr.y, barW, mr.h, outL_, skin);
    (void)shared;
  }

  void drawLevelBar(cairo_t* cr, double x, double y, double w, double h,
                    double db, const Skin& skin) {
    roundRect(cr, x, y, w, h, 2.0);
    setRgb(cr, mix(skin.bodyBottom, {0, 0, 0}, 0.6));
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, skin.legendDim, 0.30);
    roundRect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, 2.0);
    cairo_stroke(cr);
    const double top = y + 3.0;
    const double bottom = y + h - 3.0;
    const double f = clamp01((db + 60.0) / 66.0);
    const double fill = (bottom - top) * f;
    if (fill > 0.3) {
      const Rgb col = f > 0.93 ? Rgb{1.00, 0.30, 0.24}
                               : (f > 0.80 ? Rgb{0.96, 0.80, 0.28}
                                           : Rgb{0.34, 0.84, 0.45});
      setRgb(cr, col, 0.94);
      cairo_rectangle(cr, x + 2.0, bottom - fill, std::max(1.0, w - 4.0), fill);
      cairo_fill(cr);
    }
  }

  void drawValueBubble(cairo_t* cr, uint32_t param, const Shared& shared,
                       double viewW) {
    const std::string s = formatParamValue(shared, param, shared.get(param));
    const Skin skin = skinFor(modelOf(shared));
    const double fs = 9.0;
    cairo_set_font_face(cr, font_);
    cairo_set_font_size(cr, fs);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, s.c_str(), &ext);
    const double w = std::max(34.0, ext.width + 14.0);
    const double h = 19.0;
    const double x = (viewW - w) * 0.5;
    const double y = 4.0;
    roundRect(cr, x, y, w, h, 5.0);
    setRgb(cr, mix(skin.bodyBottom, {0, 0, 0}, 0.45), 0.97);
    cairo_fill(cr);
    setRgb(cr, skin.tabOn, 0.9);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, 5.0);
    cairo_stroke(cr);
    text(cr, s, x + w * 0.5, y + h * 0.5 + fs * 0.35, fs, 1, skin.legend);
  }

  // -------------------------------------------------------------------------
  // Interaction
  // -------------------------------------------------------------------------
  int hitCell(double x, double y) const {
    const auto& cells = cellsLayout_.cells;
    for (int i = static_cast<int>(cells.size()) - 1; i >= 0; --i) {
      if (cellContains(cells[static_cast<size_t>(i)], x, y)) return i;
    }
    return -1;
  }

  int hitCurveNode(const Cell& cell, const Shared& shared, double x,
                   double y) const {
    const CurveRect r = curveRect(cell);
    const Controls ctl = controlsFrom(shared);
    std::vector<CurveNode> nodes;
    buildCurveNodes(ctl, nodes);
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

  reaper::INT_PTR mouse(Shared& shared, int msg, void* p2) {
    auto* info = static_cast<reaper::DrawInfo*>(p2);
    if (!info || info->width <= 0 || info->height <= 0) return 0;
    ensureFont();
    const double W = static_cast<double>(info->width);
    const double H = static_cast<double>(info->height);
    syncView(shared, W, H);
    const double mx = static_cast<double>(info->mouse_x);
    const double my = static_cast<double>(info->mouse_y);
    const double lx = mx;
    const double ly = my + scrollY_;
    cacheValid_ = false;

    if (msg == reaper::WM_LBUTTONDOWN || msg == reaper::WM_LBUTTONDBLCLK) {
      const auto now = std::chrono::steady_clock::now();
      const bool dblMsg = msg == reaper::WM_LBUTTONDBLCLK;
      const bool second =
          !dblMsg && lastDownValid_ &&
          now - lastDownTime_ < std::chrono::milliseconds(460) &&
          std::fabs(mx - lastDownX_) <= 6.0 &&
          std::fabs(my - lastDownY_) <= 6.0;
      lastDownTime_ = now;
      lastDownX_ = mx;
      lastDownY_ = my;
      lastDownValid_ = true;
      if (dblMsg || second) {
        const int ci = hitCell(lx, ly);
        bool handled = false;
        if (ci >= 0 && ci < static_cast<int>(cellsLayout_.cells.size())) {
          const Cell& c = cellsLayout_.cells[static_cast<size_t>(ci)];
          if (c.kind == Kind::Curve) {
            const int ni = hitCurveNode(c, shared, lx, ly);
            if (ni >= 0) {
              const Controls ctl = controlsFrom(shared);
              std::vector<CurveNode> nodes;
              buildCurveNodes(ctl, nodes);
              resetCurveNode(shared, nodes[static_cast<size_t>(ni)]);
              selectedBand_ = ni;
              handled = true;
            }
          } else if (c.kind == Kind::Knob || c.kind == Kind::Fader) {
            shared.set(c.param, kParamSpecs[c.param].def);
            handled = true;
          }
        }
        if (handled) {
          return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
        }
        openRequested_ = true;
        dragParam_ = -1;
        dragCell_ = -1;
        dragFader_ = false;
        dragNode_ = -1;
        scrollDrag_ = false;
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
    }

    if (msg == reaper::WM_MOUSEMOVE) {
      if (scrollDrag_) {
        const embed::Rect t = scrollTrack();
        const double span = std::max(12.0, t.h * 0.80);
        scrollY_ = std::max(0.0, std::min(maxScroll(),
                                          scrollDragStartScroll_ +
                                              (my - scrollDragStartY_) * maxScroll() / span));
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
      if (dragCell_ < 0 ||
          dragCell_ >= static_cast<int>(cellsLayout_.cells.size())) {
        return 0;
      }
      const Cell& c = cellsLayout_.cells[static_cast<size_t>(dragCell_)];
      if (c.kind == Kind::Curve && dragNode_ >= 0) {
        const CurveRect r = curveRect(c);
        const Controls ctl = controlsFrom(shared);
        std::vector<CurveNode> nodes;
        buildCurveNodes(ctl, nodes);
        if (dragNode_ < static_cast<int>(nodes.size())) {
          const CurveNode& n = nodes[static_cast<size_t>(dragNode_)];
          if (n.freqEditable) setNodeFreq(shared, n.freqParam, curveFreqAt(lx, r));
          if (n.gainParam != 0xffffffffu) {
            setNodeGain(shared, n.gainParam, n.modeParam, curveDbAt(ly, r));
          }
        }
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
      updateDrag(shared, ly);
      return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
    }
    if (msg == reaper::WM_LBUTTONDOWN || msg == reaper::WM_LBUTTONDBLCLK) {
      if (scrollNeeded()) {
        const embed::Rect t = scrollTrack();
        const embed::Rect th = scrollThumb();
        if (my >= t.y && my <= t.y + t.h && mx >= t.x - 3.0 && mx <= viewW_) {
          if (my >= th.y && my <= th.y + th.h) {
            scrollDrag_ = true;
            scrollDragStartY_ = my;
            scrollDragStartScroll_ = scrollY_;
          } else {
            const double travel = std::max(1.0, t.h - th.h);
            const double f = clamp01((my - t.y - th.h * 0.5) / travel);
            scrollY_ = f * maxScroll();
          }
          return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
        }
      }
      const bool handled = mouseDown(shared, lx, ly);
      return handled ? static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE)
                     : 0;
    }
    if (msg == reaper::WM_LBUTTONUP) {
      if (scrollDrag_ || dragParam_ >= 0 || dragNode_ >= 0) {
        scrollDrag_ = false;
        dragParam_ = -1;
        dragCell_ = -1;
        dragFader_ = false;
        dragNode_ = -1;
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
      return 0;
    }
    if (msg == reaper::WM_MOUSEWHEEL) {
      const double steps = info->mousewheel_amt / 120.0;
      if (steps == 0.0) return 0;
      return wheel(shared, lx, ly, steps)
                 ? static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE)
                 : 0;
    }
    return 0;
  }

  bool mouseDown(Shared& shared, double x, double y) {
    const auto& L = cellsLayout_;
    if (pointIn(L.powerRect, x, y)) {
      shared.set(P_ENABLED, shared.get(P_ENABLED) > 0.5 ? 0.0 : 1.0);
      return true;
    }
    const int ci = hitCell(x, y);
    if (ci < 0) return false;
    const Cell& c = L.cells[static_cast<size_t>(ci)];
    if (c.kind == Kind::Curve) {
      const int ni = hitCurveNode(c, shared, x, y);
      if (ni < 0) return false;
      selectedBand_ = ni;
      dragCell_ = ci;
      dragNode_ = ni;
      dragParam_ = -1;
      dragFader_ = false;
      return true;
    }
    if (c.kind == Kind::Pill) {
      if (isToggleParam(c.param)) {
        shared.set(c.param, shared.get(c.param) > 0.5 ? 0.0 : 1.0);
      } else {
        cycleParam(shared, c.param, 1);
      }
      selectedBand_ = -1;
      return true;
    }
    dragParam_ = static_cast<int>(c.param);
    dragCell_ = ci;
    dragFader_ = c.kind == Kind::Fader;
    dragNode_ = -1;
    dragStartY_ = y;
    dragStartValue_ = shared.get(c.param);
    if (dragFader_) shared.set(c.param, faderValueAt(c, y));
    return true;
  }

  void updateDrag(Shared& shared, double y) {
    if (dragCell_ < 0 ||
        dragCell_ >= static_cast<int>(cellsLayout_.cells.size())) {
      return;
    }
    const Cell& c = cellsLayout_.cells[static_cast<size_t>(dragCell_)];
    if (dragFader_) {
      const ParamSpec& spec = kParamSpecs[c.param];
      const double f = faderValueAt(c, y);
      double v = spec.min + f * (spec.max - spec.min);
      if (spec.stepped) v = std::round(v);
      shared.set(c.param, v);
      return;
    }
    const ParamSpec& spec = kParamSpecs[c.param];
    const double perPixel =
        spec.stepped ? 1.0 / 16.0 : (spec.max - spec.min) / 180.0;
    const double v = dragStartValue_ + (dragStartY_ - y) * perPixel;
    shared.set(c.param, v);
  }

  bool wheel(Shared& shared, double x, double y, double steps) {
    const auto& L = cellsLayout_;
    // Wheel over a curve node adjusts Q/bandwidth where the model supports it.
    const int ci = hitCell(x, y);
    if (ci >= 0 && ci < static_cast<int>(L.cells.size()) &&
        L.cells[static_cast<size_t>(ci)].kind == Kind::Curve) {
      const Cell& c = L.cells[static_cast<size_t>(ci)];
      const int ni = hitCurveNode(c, shared, x, y);
      if (ni >= 0) {
        const Controls ctl = controlsFrom(shared);
        std::vector<CurveNode> nodes;
        buildCurveNodes(ctl, nodes);
        if (ni < static_cast<int>(nodes.size())) {
          const CurveNode& n = nodes[static_cast<size_t>(ni)];
          selectedBand_ = ni;
          if (n.qEditable && n.qParam != 0xffffffffu) {
            adjustNodeQ(shared, n.qParam, steps);
            return true;
          }
        }
      }
    }
    if (scrollNeeded() && (L.listMode || x >= scrollTrack().x - 3.0)) {
      const double before = scrollY_;
      const double step = clampRange(viewH_ * 0.20, 24.0, 72.0);
      scrollY_ = std::max(0.0, std::min(maxScroll(), scrollY_ - steps * step));
      return scrollY_ != before;
    }
    if (ci >= 0 && ci < static_cast<int>(L.cells.size())) {
      const Cell& c = L.cells[static_cast<size_t>(ci)];
      if (c.kind == Kind::Knob || c.kind == Kind::Fader) {
        const ParamSpec& spec = kParamSpecs[c.param];
        if (spec.stepped) {
          shared.set(c.param, shared.get(c.param) + (steps > 0.0 ? 1.0 : -1.0));
        } else {
          shared.set(c.param,
                     shared.get(c.param) -
                         steps * (spec.max - spec.min) * 0.01);
        }
        return true;
      }
    }
    if (scrollNeeded()) {
      const double before = scrollY_;
      const double step = clampRange(viewH_ * 0.12, 24.0, 64.0);
      scrollY_ = std::max(0.0, std::min(maxScroll(), scrollY_ - steps * step));
      return scrollY_ != before;
    }
    return false;
  }

  void cycleParam(Shared& shared, uint32_t param, int dir) {
    if (param == P_MODEL) {
      const int cur = modelOf(shared);
      int next = cur + dir;
      if (next > 7) next = 0;
      if (next < 0) next = 7;
      shared.set(param, static_cast<double>(next));
      selectedBand_ = -1;
      return;
    }
    const ParamSpec& spec = kParamSpecs[param];
    if (isToggleParam(param)) {
      shared.set(param, shared.get(param) > 0.5 ? 0.0 : 1.0);
      return;
    }
    const int lo = static_cast<int>(std::lround(spec.min));
    const int hi = static_cast<int>(std::lround(spec.max));
    int cur = static_cast<int>(std::lround(shared.get(param)));
    cur += dir;
    if (cur > hi) cur = lo;
    else if (cur < lo) cur = hi;
    shared.set(param, static_cast<double>(cur));
  }

  static bool pointIn(const embed::Rect& r, double x, double y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
  }

  embed::Layout cellsLayout_;
  std::string resourceDir_;
  void* ft_ = nullptr;
  void* ftFace_ = nullptr;
  cairo_font_face_t* font_ = nullptr;
  cairo_font_face_t* fallbackFont_ = nullptr;

  int dragParam_ = -1;
  int dragCell_ = -1;
  int dragNode_ = -1;
  bool dragFader_ = false;
  double dragStartY_ = 0.0;
  double dragStartValue_ = 0.0;
  int selectedBand_ = -1;

  double viewW_ = 0.0, viewH_ = 0.0;
  int layoutModel_ = -1;
  double scrollY_ = 0.0;
  bool scrollDrag_ = false;
  double scrollDragStartY_ = 0.0;
  double scrollDragStartScroll_ = 0.0;

  bool openRequested_ = false;
  bool lastDownValid_ = false;
  std::chrono::steady_clock::time_point lastDownTime_{};
  double lastDownX_ = 0.0, lastDownY_ = 0.0;
  bool cacheValid_ = false;
  std::array<double, P_COUNT> cachedValues_{};

  float inL_ = -120.0f, inR_ = -120.0f;
  float outL_ = -120.0f, outR_ = -120.0f;
  float outPeakHold_ = -120.0f;
  float cachedInL_ = -120.0f, cachedInR_ = -120.0f;
  float cachedOutL_ = -120.0f, cachedOutR_ = -120.0f;
  float cachedOutPeakHold_ = -120.0f;
};

} // namespace eqs
