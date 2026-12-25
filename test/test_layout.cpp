// EQ Suite — panel layout test
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include <cairo.h>

#include "params.hpp"
#include "ui/panel.hpp"

using namespace eqs;

namespace {
int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}
bool overlaps(const Panel::WidgetRect& a, const Panel::WidgetRect& b) {
  const double ax2 = a.x + a.w, ay2 = a.y + a.h;
  const double bx2 = b.x + b.w, by2 = b.y + b.h;
  return a.x < bx2 - 0.5 && b.x < ax2 - 0.5 && a.y < by2 - 0.5 &&
         b.y < ay2 - 0.5;
}
} // namespace

int main() {
  cairo_surface_t* surface =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, kPanelWidth, kPanelHeight);
  cairo_t* cr = cairo_create(surface);
  Panel panel;
  Shared shared;
  panel.loadFont("assets/fonts");
  char label[192];
  for (int model = 0; model < 8; ++model) {
    shared.set(P_MODEL, static_cast<double>(model));
    PanelState state;
    panel.draw(cr, shared, state);
    const auto rects = panel.widgetRects();
    bool onPlate = true, inPanel = true;
    for (const auto& r : rects) {
      if (r.x < 0 || r.y < 0 || r.x + r.w > kPanelWidth + 0.5 ||
          r.y + r.h > kPanelHeight + 0.5) {
        inPanel = false;
      }
      if (r.y >= kPlateY - 0.5 && r.y < kPlateY + kPlateH &&
          r.label[0] != '\0') {
        // Controls on the faceplate must stay inside the unit.
        const bool headerFooter = r.y < kPlateY + 1.0;
        if (!headerFooter && (r.x < kPlateX - 0.5 || r.y < kPlateY - 0.5 ||
                              r.x + r.w > kPlateX + kPlateW + 0.5 ||
                              r.y + r.h > kPlateY + kPlateH + 0.5)) {
          std::printf("  model %d: '%s' off plate (%.1f,%.1f %.1fx%.1f)\n",
                      model, r.label, r.x, r.y, r.w, r.h);
          onPlate = false;
        }
      }
    }
    std::snprintf(label, sizeof(label), "model %d widgets stay on the panel", model);
    check(inPanel, label);
    std::snprintf(label, sizeof(label), "model %d plate controls sit on the faceplate", model);
    check(onPlate, label);
    bool clean = true;
    for (size_t i = 0; i < rects.size(); ++i) {
      for (size_t j = i + 1; j < rects.size(); ++j) {
        if (!overlaps(rects[i], rects[j])) continue;
        std::printf("  model %d: '%s' overlaps '%s'\n", model, rects[i].label,
                    rects[j].label);
        clean = false;
      }
    }
    std::snprintf(label, sizeof(label), "model %d controls do not overlap", model);
    check(clean, label);
  }
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
