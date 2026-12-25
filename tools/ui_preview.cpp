// EQ Suite — faceplate preview renderer (docs images)
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   eq_ui_preview [outdir] [preset index per model?]
// Writes eq-api560.png .. eq-massive.png and eq-ui.png (contact sheet).
#include <cairo.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "params.hpp"
#include "presets.hpp"
#include "ui/panel.hpp"

using namespace eqs;

static void applyFactory(Shared& shared, int index) {
  std::vector<double> values(P_COUNT);
  for (uint32_t i = 0; i < P_COUNT; ++i) values[i] = kParamSpecs[i].def;
  values[P_MODEL] = static_cast<double>(kPresets[index].model);
  for (const PresetValue& v : kPresets[index].values) {
    if (v.param < 0) break;
    values[static_cast<size_t>(v.param)] = v.value;
  }
  for (uint32_t i = 0; i < P_COUNT; ++i) shared.setFromHost(i, values[i]);
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "docs";
  Panel panel;
  panel.loadFont("assets/fonts");
  const char* names[8] = {"eq-api560", "eq-pultec", "eq-ssl",
                          "eq-neve1073", "eq-maag", "eq-neve88r",
                          "eq-api550a", "eq-massive"};
  for (int model = 0; model < 8; ++model) {
    Shared shared;
    shared.setFromHost(P_MODEL, static_cast<double>(model));
    // Choose a nice preset for each model (first factory preset of that model).
    for (int i = 0; i < kPresetCount; ++i) {
      if (kPresets[i].model == model) {
        applyFactory(shared, i);
        break;
      }
    }
    PanelState state;
    cairo_surface_t* surf =
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, kPanelWidth, kPanelHeight);
    cairo_t* cr = cairo_create(surf);
    panel.draw(cr, shared, state);
    char path[256];
    std::snprintf(path, sizeof(path), "%s/%s.png", dir.c_str(), names[model]);
    cairo_surface_write_to_png(surf, path);
    std::printf("wrote %s\n", path);
    cairo_destroy(cr);
    cairo_surface_destroy(surf);
  }
  return 0;
}
