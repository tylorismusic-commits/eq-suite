// EQ Suite — dependency-free ARGB rasteriser for the Ardour inline display
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ardour's mixer-strip inline display calls back into the audio plugin process
// where Cairo is not guaranteed, so the response curve is drawn with plain
// pixels just like Common Sense EQ's inline view.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "dsp/controls.hpp"
#include "dsp/curve_nodes.hpp"
#include "dsp/response.hpp"

namespace eqs {

struct InlineSnapshot {
  Controls controls;
};

inline constexpr uint32_t inlineArgb(int r, int g, int b) {
  return 0xff000000u | (static_cast<uint32_t>(r) << 16) |
         (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

inline float inlineClamp(float v, float lo, float hi) {
  return std::min(std::max(v, lo), hi);
}

inline void inlinePut(uint32_t* px, int w, int h, int stride, int x, int y,
                      uint32_t col, float a) {
  if (x < 0 || y < 0 || x >= w || y >= h) return;
  a = inlineClamp(a, 0.0f, 1.0f);
  uint32_t& d = px[static_cast<size_t>(y) * stride + x];
  const float ia = 1.0f - a;
  const int dr = (d >> 16) & 0xff, dg = (d >> 8) & 0xff, db = d & 0xff;
  const int sr = (col >> 16) & 0xff, sg = (col >> 8) & 0xff,
            sb = col & 0xff;
  d = inlineArgb(static_cast<int>(sr * a + dr * ia),
                 static_cast<int>(sg * a + dg * ia),
                 static_cast<int>(sb * a + db * ia));
}

inline void inlineFill(uint32_t* px, int w, int h, int stride, int x0, int y0,
                       int x1, int y1, uint32_t col, float a) {
  x0 = std::max(x0, 0);
  y0 = std::max(y0, 0);
  x1 = std::min(x1, w);
  y1 = std::min(y1, h);
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) inlinePut(px, w, h, stride, x, y, col, a);
  }
}

inline void inlineLine(uint32_t* px, int w, int h, int stride, float x0,
                       float y0, float x1, float y1, uint32_t col, float a) {
  const float dx = x1 - x0, dy = y1 - y0;
  const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(dx), std::fabs(dy)))));
  for (int i = 0; i <= steps; ++i) {
    const float t = static_cast<float>(i) / steps;
    inlinePut(px, w, h, stride, static_cast<int>(std::lround(x0 + dx * t)),
              static_cast<int>(std::lround(y0 + dy * t)), col, a);
  }
}

inline void inlineCircle(uint32_t* px, int w, int h, int stride, float cx,
                         float cy, float r, uint32_t col, float a) {
  const int x0 = static_cast<int>(std::floor(cx - r));
  const int x1 = static_cast<int>(std::ceil(cx + r));
  const int y0 = static_cast<int>(std::floor(cy - r));
  const int y1 = static_cast<int>(std::ceil(cy + r));
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) {
      const float dx = static_cast<float>(x) + 0.5f - cx;
      const float dy = static_cast<float>(y) + 0.5f - cy;
      if (dx * dx + dy * dy <= r * r) inlinePut(px, w, h, stride, x, y, col, a);
    }
  }
}

inline uint32_t inlineAccent(int idx) {
  static constexpr uint32_t cols[5] = {
      inlineArgb(224, 138, 60), inlineArgb(79, 185, 168),
      inlineArgb(106, 169, 224), inlineArgb(165, 138, 216),
      inlineArgb(216, 201, 74)};
  return cols[std::clamp(idx, 0, 4)];
}

class InlineDisplay {
public:
  struct Surface {
    unsigned char* data = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0;
  };

  Surface* render(const InlineSnapshot& snap, uint32_t width,
                  uint32_t height) {
    if (width < 16 || height < 12) return nullptr;
    width = std::min(width, 2048u);
    height = std::min(height, 512u);
    const size_t count = static_cast<size_t>(width) * height;
    if (pixels_.size() != count) pixels_.assign(count, 0xff0e1420u);
    surface_.data = reinterpret_cast<unsigned char*>(pixels_.data());
    surface_.width = static_cast<int>(width);
    surface_.height = static_cast<int>(height);
    surface_.stride = static_cast<int>(width * 4);
    draw(snap, static_cast<int>(width), static_cast<int>(height),
         pixels_.data(), static_cast<int>(width));
    return &surface_;
  }

  static void draw(const InlineSnapshot& snap, int width, int height,
                   uint32_t* px, int stride) {
    const uint32_t bg = inlineArgb(11, 16, 25);
    const uint32_t border = inlineArgb(58, 74, 100);
    const uint32_t grid = inlineArgb(34, 47, 69);
    const uint32_t zero = inlineArgb(92, 112, 144);
    inlineFill(px, width, height, stride, 0, 0, width, height, bg, 1.0f);
    inlineFill(px, width, height, stride, 0, 0, width, 1, border, 0.9f);
    inlineFill(px, width, height, stride, 0, height - 1, width, height, border, 0.9f);
    inlineFill(px, width, height, stride, 0, 0, 1, height, border, 0.9f);
    inlineFill(px, width, height, stride, width - 1, 0, width, height, border, 0.9f);

    const float inset = 4.0f;
    const float left = inset, right = static_cast<float>(width) - inset;
    const float top = height >= 54 ? 15.0f : inset;
    const float bottom = static_cast<float>(height) - inset;
    auto fx = [&](float hz) {
      const float t = std::log(std::max(hz, 20.0f) / 20.0f) / std::log(1000.0f);
      return left + inlineClamp(t, 0.0f, 1.0f) * (right - left);
    };
    auto fy = [&](float db) {
      const float t = inlineClamp((24.0f - db) / 48.0f, 0.0f, 1.0f);
      return top + t * (bottom - top);
    };
    // Grid.
    for (float f : {30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f,
                    5000.0f, 10000.0f}) {
      const int x = static_cast<int>(std::lround(fx(f)));
      inlineFill(px, width, height, stride, x, static_cast<int>(top), x + 1,
                 static_cast<int>(bottom), grid, 0.6f);
    }
    for (float db : {-24.0f, -12.0f, 12.0f, 24.0f}) {
      const int y = static_cast<int>(std::lround(fy(db)));
      inlineFill(px, width, height, stride, static_cast<int>(left), y,
                 static_cast<int>(right), y + 1, grid, 0.45f);
    }
    const int y0 = static_cast<int>(std::lround(fy(0.0f)));
    inlineFill(px, width, height, stride, static_cast<int>(left), y0,
               static_cast<int>(right), y0 + 1, zero, 0.85f);

    // Fill under curve.
    const int x0 = static_cast<int>(std::ceil(left));
    const int x1 = static_cast<int>(std::floor(right));
    for (int x = x0; x <= x1; ++x) {
      const float t = inlineClamp((static_cast<float>(x) - left) / (right - left),
                                  0.0f, 1.0f);
      const float f = 20.0f * std::pow(1000.0f, t);
      const float db = totalResponseDb(snap.controls, f, 48000.0f);
      const int y = static_cast<int>(std::lround(fy(inlineClamp(db, -24.0f, 24.0f))));
      const int ya = std::min(y, y0), yb = std::max(y, y0);
      const float dist = std::fabs(static_cast<float>(y - y0));
      inlineFill(px, width, height, stride, x, ya, x + 1, yb,
                 inlineArgb(86, 190, 150), 0.10f + 0.10f * std::min(1.0f, dist / 36.0f));
    }
    // Curve.
    bool have = false;
    float prevX = 0, prevY = 0;
    for (int x = x0; x <= x1; ++x) {
      const float t = inlineClamp((static_cast<float>(x) - left) / (right - left),
                                  0.0f, 1.0f);
      const float f = 20.0f * std::pow(1000.0f, t);
      const float db = totalResponseDb(snap.controls, f, 48000.0f);
      const float y = fy(inlineClamp(db, -24.0f, 24.0f));
      if (have) {
        inlineLine(px, width, height, stride, prevX, prevY,
                   static_cast<float>(x), y, inlineArgb(226, 240, 238), 0.95f);
      }
      prevX = static_cast<float>(x);
      prevY = y;
      have = true;
    }
    // Nodes.
    std::vector<CurveNode> nodes;
    buildCurveNodes(snap.controls, nodes);
    for (const CurveNode& n : nodes) {
      const float x = fx(n.freq);
      const float y = fy(inlineClamp(n.gainDb, -24.0f, 24.0f));
      inlineCircle(px, width, height, stride, x, y, 3.4f,
                   inlineArgb(12, 17, 26), 0.95f);
      inlineCircle(px, width, height, stride, x, y, 2.5f,
                   inlineAccent(n.accent), 0.98f);
    }
    // Header text isn't drawn with fonts here; a small strip summarises the
    // model with the skin accent so the strip still identifies the page.
    if (height >= 54 && width >= 90) {
      const uint32_t accent = inlineAccent(snap.controls.model % 5);
      inlineFill(px, width, height, stride, 5, 4, 8, 12, accent, 0.95f);
      for (int i = 0; i < 7; ++i) {
        const int bar = (snap.controls.model + 1) * 3 + i;
        inlineFill(px, width, height, stride, 12 + i * 5, 5,
                   12 + i * 5 + (bar % 3) + 1, 11,
                   inlineArgb(182, 198, 218), 0.82f);
      }
    }
  }

private:
  std::vector<uint32_t> pixels_;
  Surface surface_;
};

} // namespace eqs
