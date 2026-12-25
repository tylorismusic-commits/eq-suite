# EQ Suite

**Version 1.0.0** · GPL-3.0-or-later · [Releases](https://github.com/tylorismusic-commits/eq-suite/releases)

Eight classic equaliser models in one CLAP + LV2 plugin for Linux, built on
the same Suite foundations as Comp Suite: a shared hearth-dsp oversampled
engine, hardware-styled faceplates, REAPER embedded mixer strips, Ardour
mixer-strip curve displays, LV2 presets and Suite peer-bus v6 remote control.

![EQ Suite — Pultec EQP-1A](docs/eq-pultec.png)

EQ Suite is deliberately **not** Common Sense EQ: there is no 8-band dynamic
channel EQ, no analyzer and no Q-Couple here.  These are fixed, characterful
classic/console equalisers with model-specific filter topologies.

## Models

| Tab | Model | Core |
|---|---|---|
| **API 560** | 10-band graphic | 31 Hz–16 kHz octave bands, 2 dB steps to ±16 dB, per-centre proportional Q, 2520 asymmetric output stage |
| **PULTEC** | Pultec EQP-1A | Passive boost/cut branches running simultaneously; 20/30/60/100 Hz low shelf pair with offset turnovers, 3–16 kHz resonant high boost with Bandwidth, independent 5/10/20 kHz high cut, transformer colour |
| **SSL G** | SSL 4000 G channel EQ | 4 bands: 30–450 Hz LF shelf/bell, 200–2500 Hz LMF bell, 600–7000 Hz HMF bell, 1.5–16 kHz HF shelf/bell; LMF/3 and HMFx3; Q 0.1–3.5 with Q-dependent mid gain; 18 dB/oct HPF, 12 dB/oct LPF |
| **NEVE 1073** | Neve 1073 | 12 kHz high shelf ±16 dB, 6-point 360 Hz–7.2 kHz mid bell ±18 dB with fixed Q rising with frequency and gain, 4-point low shelf ±16 dB, 18 dB/oct HPF; optional input transformer saturation |
| **MAAG EQ4** | Maag EQ4 | Fixed 10/40/160/650/2500 Hz bands with the asymmetric +15/−4.5 dB law, plus boost-only AIR BAND high shelf at 2.5/5/10/20/40 kHz up to +20 dB |
| **NEVE 88R** | Neve 88R (88RS) | 4-band parametric: LF 33–440 Hz and HF 1.5–18 kHz bell/shelf with hi-Q, LMF 120–2000 Hz and HMF 800–9000 Hz Q 0.3–7, ±20 dB; 12 dB/oct HPF/LPF |
| **API 550A** | API 550A | 3 stepped bands, 7 frequencies each, ±12 dB in the hardware's steps (0/2/4/6/9/12), proportional Q, LF/HF peak/shelf switches, 50 Hz–15 kHz band-pass, 2520 saturation |
| **MASSIVE** | Manley Massive Passive | 4 true-parallel passive bands, per-band Boost/Out/Cut, Bell/Shelf, 11 switched frequencies, Bandwidth with the passive gain/Q interaction and resonant shelves; 18 dB/oct HPF and 18/24/60 dB/oct LPF |

Each page draws the hardware-accurate control layout (stepped selectors where
the hardware switches, continuous knobs where it sweeps) in the same panel
material, screw, tab and LED language as Comp Suite.  The strip under the
faceplate is the live analytic response curve of the selected model.

## DSP notes

All models share one 1×/2×/4× oversampling engine (default **4×**, reporting
45 samples of latency; Off reports 0, 2× reports 30).  The analytic response
functions use the same analogue prototypes as the audio path, so the drawn
curve matches the measured one.

- **API 560** — ten peaking SVF bands with per-frequency base/full Q tables and
  proportional Q; the 2520 output shaper is an ADAA asymmetric tanh whose drive
  follows the largest selected band gain.
- **Pultec EQP-1A** — four parallel branch filters (low boost shelf, low cut
  shelf with a ~7% higher turnover, high boost bell, high cut shelf) summed
  as deltas over dry.  The low turnover offset is what lets simultaneous boost
  and cut make the classic resonant shelf instead of cancelling.  High boost
  maximum gain follows Bandwidth (18 dB sharp → 9 dB broad) and its Q runs
  4.0 → 0.6.  A light transformer shaper adds colour.
- **SSL 4000 G** — G-series rather than E-series: mid Q 0.1–3.5, mid full-scale
  gain scaling from ±15 dB at Q 0.1 to ±20 dB at Q 3.5, LMF/3 and HMFx3
  extenders, 3rd-order Butterworth HPF and 2nd-order LPF.
- **Neve 1073** — published frequency tables, fixed mid Q rising with centre
  frequency (0.72 at 360 Hz to 1.85 at 7.2 kHz) and narrowing up to 18% with
  gain, 3rd-order HPF.  The optional input transformer is an ADAA transformer
  shaper ahead of the EQ with a Drive control.
- **Maag EQ4** — asymmetric gain map, broad fixed bands, and a low-Q (0.5)
  high shelf evaluated at its true 2.5–40 kHz corner.  The 40 kHz AIR position
  is fully realised at the 4× internal rate and its analytic response extends
  beyond 20 kHz (and past 48 kHz Nyquist), matching Mäag's published
  transitional-slope behaviour.  The fixed 2.5 kHz band uses the hardware's
  published shelf shape; the other four fixed bands are bells.
- **Neve 88R** — overlapping 88RS ranges, 1081-style full parametric mids with
  Q 0.3–7, outer band bell Q 0.7/1.8 and shelf Q 0.707/1.35, 12 dB/oct filters.
- **API 550A** — stepped switch tables, proportional Q narrowing from broad at
  ±2 dB to narrow at ±12 dB, RBJ shelf/bell switching, 50 Hz–15 kHz band-pass,
  and a 2520 ADAA output stage driven by the maximum band gain.
- **Manley Massive Passive** — every band filter reads the same input and its
  delta is summed with dry (never chained), with a passive-network normaliser
  that caps the summed response at ±20 dB so equal-frequency boosts do not
  stack to +40 dB.  Shelf Bandwidth introduces the reverse resonant bell at the
  labelled frequency; LPF slopes are 18 dB/oct (6/7.5/9 kHz), 24 dB/oct (12 kHz)
  and 60 dB/oct (18 kHz).

## Formats

| Format | Bundle | Host |
|---|---|---|
| CLAP | `EqSuite.clap` + `EqSuite.resources/` | REAPER, Bitwig, Qtractor, etc. |
| LV2 | `eq-suite.lv2/` (plugin + X11 UI) | Ardour, Carla, Jalv |
| VST3 / AUv2 | `EqSuite.vst3`, `EqSuite.component` (macOS) | clap-wrapper projections of the CLAP |

Plugin URI: `https://github.com/tylorismusic-commits/eq-suite` — this URI is
part of saved sessions and is never renamed.  CLAP id:
`com.tylorismusic.eqsuite`.

## REAPER embedded mixer strip

EQ Suite implements `cockos.reaper_embedui` like Comp Suite, Vocal Suite and
Suite Channel: the TCP/MCP strip exposes the **full control set** of the active
model as knobs, faders and buttons, skinned with that model's faceplate
colours, plus a draggable response curve.

- Wide TCP/grid layout: three-column control grid with global/model/output
  sections and a curved response cell.
- Narrow MCP strip: single-column scrollable control strip with the same
  controls, response curve and model skin.
- Curve interaction: drag a node horizontally for frequency (where the model
  has selectable/swept frequency) and vertically for gain; wheel over a node
  changes Q/bandwidth where the model has one; double-click a node resets the
  band; double-click the background opens the full editor.
- Power, Model and Oversample pills switch modules directly in the strip.

## Ardour mixer-strip display

The LV2 build exports Harrison's `inlinedisplay#interface` and
`inlinedisplay#queue_draw`.  The strip renders the active model's response
curve and band nodes with a dependency-free ARGB rasteriser, refreshed from
the audio thread's live snapshot (so it follows automation and model switches)
and redraws about twice a second while processing.

## Presets

- **56 factory presets** (seven per model, banked by use: Vocals, Drums, Bass,
  Guitars, Mix Bus, Mastering, Live) are generated from the same table that
  drives the DSP and LV2 preset metadata.
- **User bank** lives in `~/.config/EQSuite/presets` (`.eq-suite` files).
  Save, rename, duplicate, delete, export to `~/Documents/EQ Suite Presets`,
  and drag-and-drop import are available from the preset bar.  Presets store
  the complete parameter state, including the model.

## Suite integration (peer bus v6)

EQ Suite registers on the Linux Suite peer bus with protocol v6 (same header
as Suite Control):

- one metadata record per parameter symbol/name/group/range/default/scale
  labels; short name `EQ`;
- all parameters mirrored both ways for remote strip display and automation;
- the formatted readout for the generic insert page;
- the 96-point 20 Hz–20 kHz response curve (`publishCurve`);
- input/output meters;
- LINK bus/channel/slot adoption, saved in the plugin's own CLAP/LV2 state;
- `hasGr` is false (an EQ does not publish gain reduction).

`bundle.json` in `suite-bundle` pins EQ Suite as a component and the bundle
installer places `eq-suite.lv2` and `EqSuite.clap` + `EqSuite.resources`
alongside the existing Suite components.

## Build

Requirements (Ubuntu/Debian names): `cmake` ≥ 3.16, a C++20 compiler,
`pkg-config`, `libcairo2-dev`, `libfreetype6-dev`, `libx11-dev`, `lv2-dev`,
optional `liblilv-dev`, `libxtst-dev`, `xvfb`.  hearth-dsp is a submodule.

```sh
git clone --recurse-submodules https://github.com/tylorismusic-commits/eq-suite
cd eq-suite
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

Install per-user (LV2 + CLAP):

```sh
cmake --install build --prefix "$HOME/.local" \
  -DCLAP_DIR="$HOME/.clap" -DLV2_DIR="$HOME/.lv2"
```

The `dist` target creates `build/dist/eq-suite-1.0.0-linux-x86_64.tar.gz`.
On macOS the CMake build also embeds the CLAP in VST3 and AUv2 bundles via
clap-wrapper.

## Tests

- `eq_dsp` — analytic vs measured response for every model, steeped/table
  reference checks, Pultec simultaneous boost+cut, SSL G mid laws, Neve
  transformer harmonics, Maag extended AIR response, Massive parallel
  non-stacking and filter slopes, oversampling latency/unity/L-R separation,
  the 4× alias regression at 13 kHz (< −97 dB), and robustness.
- `eq_layout` / `eq_panel` — all controls stay on the faceplate and do not
  overlap; tabs, sliders, knobs, wheel, reset and preset UX work.
- `eq_presets` — factory bank sizing and user save/load/rename/delete paths in
  `~/.config/EQSuite/presets`.
- `eq_ttl` — regenerated LV2 metadata is up to date.
- `eq_clap_host`, `eq_peer_insert`, `eq_lv2_host`, `eq_lv2_ui_host`,
  `eq_tcp_embed` — CLAP/LV2 host round trips, peer v6 registration and remote
  control, embedded REAPER strip painting and X11 UI lifecycle.

## Licence

GPL-3.0-or-later.  See `LICENSE` and `THIRD_PARTY_NOTICES.md`.
