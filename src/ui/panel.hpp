// EQ Suite — panel.hpp
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cairo.h>

#include <string>
#include <vector>

#include "params.hpp"
#include "user_presets.hpp"

namespace eqs {

constexpr int kPanelWidth = 1120;
constexpr int kPanelHeight = 720;

constexpr double kPlateX = 16.0;
constexpr double kPlateY = 64.0;
constexpr double kPlateW = 1088.0;
constexpr double kPlateH = 456.0;

// UI-only state.  None of this is saved with the host session except through
// the user preset files.
struct PanelState {
  int presetIndex = -1;
  bool presetDirty = false;
  int presetOpen = 0;
  int presetScroll = 0;
  bool savePreset = false;
  bool renamePreset = false;
  bool deletePresetConfirm = false;
  bool presetOverwriteConfirm = false;
  std::string presetText;
  bool presetTextFresh = false;
  std::string presetError;
  std::string presetNotice;
  double presetNoticeUntil = 0.0;
  std::vector<UserPreset> userPresets;
  float inL = -120.0f, inR = -120.0f, outL = -120.0f, outR = -120.0f;
  float outPeakHold = -120.0f;
};

// Drawing and hit-testing for the whole faceplate.  The layout depends on the
// selected model, and only that model's controls are live.
class Panel {
public:
  Panel();
  ~Panel();
  Panel(const Panel&) = delete;
  Panel& operator=(const Panel&) = delete;

  void loadFont(const std::string& dir);
  void tick(const Shared& shared, PanelState& state);
  void draw(cairo_t* cr, const Shared& shared, const PanelState& state);

  bool pointerDown(Shared& shared, PanelState& state, double x, double y,
                   bool fine);
  bool pointerMove(Shared& shared, PanelState& state, double x, double y,
                   bool fine);
  void pointerUp();
  bool wheel(Shared& shared, PanelState& state, double x, double y,
             double dy);
  bool dragging() const {
    return dragWidget_ >= 0 || dragNode_ >= 0 || dragPreset_;
  }

  // Preset browser / user bank.
  bool handlePresetClick(Shared& shared, PanelState& state, double x, double y);
  void applyPreset(Shared& shared, PanelState& state, int index);
  void drawPresetBar(cairo_t* cr, const Shared& shared,
                     const PanelState& state) const;
  void drawPresetList(cairo_t* cr, const Shared& shared,
                      const PanelState& state) const;
  int presetCount(const PanelState& state) const;
  const char* presetName(const PanelState& state, int index) const;
  const char* presetCategory(const PanelState& state, int index) const;
  int presetModel(const PanelState& state, int index) const;
  std::vector<int> presetOrder(const PanelState& state) const;
  void reloadUserPresets(PanelState& state);
  void rescanUserPresets(PanelState& state);
  void setPresetNotice(PanelState& state, const std::string& text) const;
  void duplicatePreset(Shared& shared, PanelState& state);
  void exportPreset(const Shared& shared, PanelState& state) const;
  bool importPresetFile(Shared& shared, PanelState& state,
                        const std::string& path);
  bool importDroppedFile(Shared& shared, PanelState& state,
                         const std::string& path);
  bool commitPresetName(Shared& shared, PanelState& state);
  double presetResetValue(const PanelState& state, uint32_t param) const;

  // Text entry (double-click / right-click on a value, or preset naming).
  void beginTextEntry(Shared& shared, PanelState& state, double x, double y);
  static constexpr int kTextEnter = 1;
  static constexpr int kTextEscape = 2;
  static constexpr int kTextBackspace = 3;
  bool textKey(Shared& shared, PanelState& state, int key, char ch);

  struct WidgetRect {
    uint32_t param = 0;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0, r = 0.0;
    const char* label = "";
    bool knob = false;
    bool toggle = false;
  };
  std::vector<WidgetRect> widgetRects() const;

private:
  enum class Kind {
    Knob,      // continuous or stepped rotary
    Slider,    // API 560 fader
    Pill,      // toggle / 3-way cycle button
    Concentric,// API 550A outer frequency + inner gain
    Tab,       // model selector tab
    Power,
    Button,    // footer preset buttons (value field optional)
  };

  struct Widget {
    Kind kind = Kind::Knob;
    uint32_t param = 0;
    uint32_t param2 = 0;  // concentric inner gain
    double value = 0.0;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0, r = 0.0;
    int steps = 0;
    const char* label = "";
    int accent = -1;       // -1 skin default, 0..3 band colour
    int scaleLabels = 0;   // custom scale label count
    const char* const* scale = nullptr;
  };

  void buildLayout(const Shared& shared);
  void drawHeader(cairo_t* cr, const Shared& shared,
                  const PanelState& state) const;
  void drawPlate(cairo_t* cr, const Shared& shared, int model) const;
  void drawCurveStrip(cairo_t* cr, const Shared& shared, int model) const;
  void drawFooter(cairo_t* cr, const Shared& shared,
                  const PanelState& state) const;
  void drawWidget(cairo_t* cr, const Widget& w, const Shared& shared,
                  const PanelState& state) const;
  void drawKnob(cairo_t* cr, double cx, double cy, double r, double value,
                double minV, double maxV, bool stepped, int tickCount,
                int accent, uint32_t param, const char* label,
                const char* valueText) const;
  void drawSlider(cairo_t* cr, const Widget& w, double value,
                  const Shared& shared) const;
  void drawPill(cairo_t* cr, const Widget& w, const Shared& shared) const;
  void drawConcentric(cairo_t* cr, const Widget& w, const Shared& shared) const;
  void drawTextEntry(cairo_t* cr, const Shared& shared, const PanelState& state) const;

  int hitWidget(double x, double y) const;
  int hitConcentric(const Widget& w, double x, double y) const;
  int hitCurveNode(const Shared& shared, double x, double y) const;
  Widget* widgetAt(double x, double y);
  void setWidgetValue(Shared& shared, PanelState& state, const Widget& w,
                      double value);
  void cycleWidget(Shared& shared, PanelState& state, const Widget& w,
                   int dir);
  void resetWidget(Shared& shared, uint32_t param);
  void applyPresetValues(Shared& shared, const std::vector<double>& values) const;

  void layout();
  void text(cairo_t* cr, const char* s, double x, double y, double size,
            int align, double r, double g, double b, double a = 1.0) const;
  double textWidth(cairo_t* cr, const char* s, double size) const;

  std::vector<Widget> widgets_;
  int layoutModel_ = -1;

  int dragWidget_ = -1;
  int dragNode_ = -1;
  int selectedNode_ = -1;
  int lastCurveNode_ = -1;
  double lastCurveTime_ = 0.0;
  double lastCurveX_ = 0.0, lastCurveY_ = 0.0;
  bool dragConcentricInner_ = false;
  double dragStartY_ = 0.0;
  double dragStartValue_ = 0.0;
  int dragParam_ = -1;

  int lastClickWidget_ = -1;
  double lastClickTime_ = 0.0;

  // Preset dragging / popup state.
  bool dragPreset_ = false;
  int presetPressIndex_ = -1;

  // Text entry can target either a parameter or the preset name.
  bool editing_ = false;
  bool editPreset_ = false;
  uint32_t editParam_ = 0;
  std::string editText_;
  double editBoxX_ = 0.0, editBoxY_ = 0.0, editBoxW_ = 0.0, editBoxH_ = 0.0;

  void* ft_ = nullptr;
  void* ftFace_ = nullptr;
  cairo_font_face_t* font_ = nullptr;
  cairo_font_face_t* fallback_ = nullptr;
};

} // namespace eqs
