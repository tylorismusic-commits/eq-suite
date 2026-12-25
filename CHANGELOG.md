# Changelog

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
