# EQ Suite

**Version 1.0.0** · GPL-3.0-or-later · [Releases](https://github.com/tylorismusic-commits/eq-suite/releases)

Eight classic equaliser models in one CLAP + LV2 plugin for Linux, built on
the same Suite foundations as Comp Suite: a shared hearth-dsp oversampled
engine, hardware-styled faceplates, REAPER embedded mixer strips, Ardour
mixer-strip curve displays, LV2 presets and Suite peer-bus v6 remote control.

![EQ Suite — Passive Program](docs/eq-pultec.png)

EQ Suite is deliberately **not** Common Sense EQ: there is no 8-band dynamic
channel EQ, no analyzer and no Q-Couple here.  These are fixed, characterful
classic/console equalisers with model-specific filter topologies.

## Models

| Tab | Module | Core |
|---|---|---|
| **GRAPHIC** | Graphic 10 | 31 Hz–16 kHz octave bands, ±12 dB in real 2 dB detents, per-centre proportional Q, 2520-style asymmetric output stage |
| **PASSIVE** | Passive Program | Exact passive boost/cut network solved as a WDF: 20/30/60/100 Hz low boost + low cut share one circuit with offset turnovers (the classic resonant low trick), 3–16 kHz resonant high boost with Bandwidth, independent 5/10/20 kHz high cut, transformer colour |
| **CONSOLE G** | Console G | 4 bands: 30–450 Hz LF shelf/bell, 200–2500 Hz LMF bell, 600–7000 Hz HMF bell, 1.5–16 kHz HF shelf/bell; LMF/3 and HMFx3; Q 0.1–3.5 with Q-dependent mid gain; 18 dB/oct HPF, 12 dB/oct LPF |
| **CLASSIC** | Classic 3-Band | 12 kHz high shelf ±16 dB, 6-point 360 Hz–7.2 kHz mid bell ±18 dB with fixed Q rising with frequency and gain, 4-point low shelf ±16 dB, 18 dB/oct HPF; optional input transformer saturation |
| **AIR EQ** | AIR EQ | Fixed 10/40/160/650/2500 Hz bands with the asymmetric +15/−4.5 dB law, plus boost-only AIR BAND high shelf at 2.5/5/10/20/40 kHz up to +20 dB |
| **4-BAND** | Console 4-Band | 4-band parametric: LF 33–440 Hz and HF 1.5–18 kHz bell/shelf with hi-Q, LMF 120–2000 Hz and HMF 800–9000 Hz Q 0.3–7, ±20 dB; 12 dB/oct HPF/LPF |
| **STEPPED** | Stepped 3-Band | 3 stepped bands, 7 frequencies each, ±12 dB in the hardware's steps (0/2/4/6/9/12), proportional Q, LF/HF peak/shelf switches, 50 Hz–15 kHz band-pass, 2520-style saturation |
| **PARALLEL** | Parallel Passive | 4 true-parallel passive bands, per-band Boost/Out/Cut, Bell/Shelf, 11 switched frequencies, Bandwidth with passive gain/Q interaction and resonant shelves; 18 dB/oct HPF and 18/24/60 dB/oct LPF |

Each page draws the hardware-accurate control layout (stepped selectors where
the hardware switches, continuous knobs where it sweeps) in the same panel
material, screw, tab and LED language as Comp Suite.  The strip under the
faceplate is the live analytic response curve of the selected model.

## DSP notes

All models share one 1×/2×/4× oversampling engine (default **4×**, reporting
45 samples of latency; Off reports 0, 2× reports 30).  The analytic response
functions use the same analogue prototypes as the audio path, so the drawn
curve matches the measured one.

**Auto Gain** (global footer toggle, default On) estimates the active model's
broadband level change from its log-spaced 20 Hz–20 kHz magnitude response and
applies the opposite output correction, so boosts and cuts stay level-consistent
with pink/log-spaced programme material.  The applied compensation appears in
the response strip and in the published peer curve; the Output knob remains a
manual trim on top.  Turn Auto Gain **Off** to bypass compensation and let the
EQ curve (and Output trim) raise or lower overall volume.

- **Graphic 10** — ten peaking SVF bands with per-frequency base/full Q tables and
  proportional Q; the 2520-style output shaper is an ADAA asymmetric tanh whose
  drive follows the largest selected band gain (real ±12 dB range).
- **Passive Program** — an exact wave-digital-filter port of the passive
  boost/cut schematic (5 reactive states per channel), not generic shelves.
  Low boost/cut share one RC network with offset turnover so simultaneous
  boost + cut yields the resonant lift-and-dip curve; high boost is a resonant
  LC bell whose maximum gain follows Bandwidth; high cut is an independent
  shelf.  Both the audio path and the analytic curve come from the same
  state-space system.  A light asymmetric transformer stage adds colour.
- **Console G** — G-series rather than E-series: mid Q 0.1–3.5, mid full-scale
  gain scaling from ±15 dB at Q 0.1 to ±20 dB at Q 3.5, LMF/3 and HMFx3
  extenders, 3rd-order Butterworth HPF and 2nd-order LPF, light line-stage
  colour.
- **Classic 3-Band** — published frequency tables, fixed mid Q rising with
  centre frequency (0.72 at 360 Hz to 1.85 at 7.2 kHz) and narrowing up to 18%
  with gain, 3rd-order HPF.  The optional input transformer is an ADAA
  transformer shaper ahead of the EQ with a Drive control (off by default).
- **AIR EQ** — asymmetric gain map, broad fixed bands, and a low-Q (0.5) high
  shelf evaluated at its true 2.5–40 kHz corner.  The 40 kHz AIR position is
  fully realised at the 4× internal rate and its analytic response extends
  beyond 20 kHz (and past 48 kHz Nyquist), matching published
  transitional-slope behaviour.  Linear/clean model, no saturation stage.
- **Console 4-Band** — overlapping 88RS-style ranges, full parametric mids with
  Q 0.3–7, outer band bell Q 0.7/1.8 and shelf Q 0.707/1.35, 12 dB/oct
  filters, very light class-A line-stage colour.
- **Stepped 3-Band** — stepped switch tables, proportional Q narrowing from
  broad at ±2 dB to narrow at ±12 dB, shelf/bell switching, 50 Hz–15 kHz
  band-pass, and a 2520-style ADAA output stage driven by the maximum band
  gain.
- **Parallel Passive** — every band filter reads the same input and its delta
  is summed with dry (never chained), with a passive-network normaliser that
  caps the summed response at ±20 dB so equal-frequency boosts do not stack to
  +40 dB.  Shelf Bandwidth introduces the reverse resonant bell at the labelled
  frequency; LPF slopes are 18 dB/oct (6/7.5/9 kHz), 24 dB/oct (12 kHz) and
  60 dB/oct (18 kHz).  Light tube/line-amp saturation follows the bands.

See [`docs/MODEL_REFERENCES.md`](docs/MODEL_REFERENCES.md) for the references,
curve-validation method and per-model coloration notes.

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

- **57 factory presets** (seven or eight per model, banked by use: Vocals, Drums, Bass,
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
  reference checks, Passive Program simultaneous boost+cut and WDF response,
  Console G mid laws, Classic 3-Band transformer harmonics, AIR EQ extended
  response, Parallel Passive non-stacking and filter slopes, oversampling latency/unity/L-R separation,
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
