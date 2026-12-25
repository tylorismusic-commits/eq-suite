# Changelog

## Unreleased

- Auto Gain mode: output level is compensated automatically from the active
  model's log-spaced 20 Hz-20 kHz magnitude response so boosts and cuts stay
  level-consistent.  Turn Auto Gain off to bypass compensation and let the EQ
  (plus the manual Output trim) change overall volume.  Added as a global
  footer pill in the editor, the embedded REAPER strip and Suite Control
  metadata; the response graph/peer curve include the applied correction.
- Full editor response graph is now interactive like the REAPER embedded
  strip: drag nodes horizontally for frequency and vertically for gain, wheel
  over a node for Q / Bandwidth, and double-click a node to reset its band.
- Header power control now uses the same top-left circular power button as
  Comp Suite across the series.
- Passive Program (Pultec-style) EQ rewritten as a wave-digital-filter port
  of the passive boost/cut schematic with 5 reactive states per channel;
  analytic response is solved from the same state-space system.  Fixed boost
  range and reference curve checks added.
- Graphic 10 gain range corrected to real hardware ±12 dB in 2 dB detents
  (was ±16 dB).
- Documentation: added `docs/MODEL_REFERENCES.md` with curve sources and
  per-model coloration notes.
- UI: neutral descriptive module labels (no brand names), hardware-matching
  faceplate/knob palettes, readable high-contrast pills and legends, removed
  static knob highlight "balls"/value arcs and horizontal overlay lines, and
  fixed overlapping labels on concentric controls and the embedded MCP strip.
- Embedded REAPER strip: improved pill/fader/knob layout, wrapping/pill
  spacing, model label truncation and output meter placement.
- 57 factory presets renamed to neutral module names.

## 1.0.0

- New plugin: eight classic EQ models in one CLAP/LV2 plugin — API 560,
  Pultec EQP-1A, SSL 4000 G, Neve 1073, Maag EQ4, Neve 88R, API 550A and
  Manley Massive Passive.
- Model-specific DSP topologies, proportional Q laws, stepped switch tables,
  transformer/op-amp colour stages, parallel passive normalisation, and
  18/24/60 dB per octave filters.
- Shared 1×/2×/4× oversampling engine (default 4×, 45 samples reported
  latency), with the 4× 13 kHz alias regression below −97 dB.
- Hardware-styled per-model faceplate pages with live analytic response strip.
- REAPER embedded TCP/MCP strip with full controls for the selected model,
  model-coloured skinning and interactive response nodes (drag, wheel, reset).
- Ardour LV2 mixer-strip inline display curve.
- 56 factory presets (7 per model) and user preset bank in
  `~/.config/EQSuite/presets` with save/rename/duplicate/delete/export/drop
  import.
- Suite peer bus protocol v6 registration with metadata, parameter mirror,
  formatted readouts, response curve, meters and LINK persistence.
