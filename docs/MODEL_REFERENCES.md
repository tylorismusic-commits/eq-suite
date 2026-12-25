# Modelling references and coloration

This note records what was used to derive each model's curve shape, filter
laws and controls, and exactly where nonlinear coloration enters the audio
path.  Nothing here was copied from a commercial emulation's code, binaries or
impulse responses.  Commercial plugins (including UAD and IK Multimedia
Pultec-style processors) were used only as a sanity check on the *shape* of the
published/measured hardware curves.

## How the curves were established

| UI module | Hardware reference | What was looked at for the curve | Nonlinear coloration in this model |
|---|---|---|---|
| **Graphic 10** | 10-band graphic console EQ (API 560 style) | Published front-panel band centres (31 Hz–16 kHz, one octave apart), ±12 dB range in 2 dB detents, and the hardware's proportional-Q behaviour (broad at small moves, narrower toward maximum boost/cut).  The per-band Q endpoints were fitted so centre gain and curve width follow published response graphs. | Always-on light 2520-style asymmetric soft saturation after the ten SVF bands.  Drive rises with the largest selected band gain, so the unit is nearly clean at flat/low gain and gains H3/H2 colour when pushed. |
| **Passive Program** | Passive program equaliser (Pultec EQP-1A style) | Published passive schematic and component values (as compiled and validated in the open EQP-WDF-1A reference: circuit simulation, WDF Python prototype and LTSpice response tables).  Also cross-checked against public hardware measurements and the published 13.5 dB low boost / 17.5 dB low cut / 18 dB high boost / 16 dB high cut extremes.  The exact 5-reactive-element passive network is solved directly for every response point, so the low boost + low cut "trick" (resonant lift with a dip above it) and the separate high-cut turnover come from the circuit itself. | Always-on light transformer/tube-flavoured asymmetric stage after the linear WDF network (the passive network itself is linear: it colours by phase/amplitude, not by adding harmonics). |
| **Console G** | Large-format G-series console channel EQ (SSL 4000 G style, "pink knob" 292 module) | Published channel-EQ frequency ranges (LF 30–450 Hz, LMF 200–2500 Hz, HMF 600–7000 Hz, HF 1.5–16 kHz), ±17 dB outer bands, mid Q 0.1–3.5, LMF/3 and HMF×3 extenders, mid gain scaling with Q, bell/shelf switches and the 18 dB/oct HPF / 12 dB/oct LPF slopes.  Outer-band bell Q narrows with gain as on the hardware. | Always-on light asymmetric console line-stage soft clip (gentle, fixed drive). |
| **Classic 3-Band** | 3-band inductor mic-pre/EQ (Neve 1073 style) | Published AMS Neve frequency tables: 12 kHz fixed high shelf ±16 dB, six-point 360 Hz–7.2 kHz mid bell ±18 dB with fixed Q rising with frequency and narrowing with gain, four-point 35–220 Hz low shelf ±16 dB, 18 dB/oct high-pass at 50/80/160/300 Hz.  Curve widths checked against published response graphs. | The EQ itself is linear/clean.  Optional **Input Transformer** switch engages an asymmetric transformer saturation stage ahead of the EQ with a Drive control; off = no added harmonics. |
| **AIR EQ** | Fixed-band "air" EQ (Maag EQ4 style) | Published band layout (10/40/160/650/2500 Hz), asymmetric +15 dB boost / −4.5 dB cut law, 2.5 kHz shelf, and the boost-only AIR band at 2.5/5/10/20/40 kHz up to +20 dB.  The AIR filter is a low-Q shelf evaluated at its true corner, including above 20 kHz / above 48 kHz Nyquist at the internal oversampled rate, matching published extended-AIR response graphs. | None — this model is linear/clean (no saturation stage). |
| **Console 4-Band** | Large-format 4-band parametric console EQ (Neve 88RS style) | Published 88RS ranges: LF 33–440 Hz and HF 1.5–18 kHz with bell/shelf and hi-Q, LMF 120–2000 Hz and HMF 800–9000 Hz with Q 0.3–7, ±20 dB per band, 1081-style fully parametric mid curves, and 12 dB/oct HPF/LPF ranges. | Always-on very light class-A line-stage asymmetric colour; deliberately subtle at normal levels. |
| **Stepped 3-Band** | 3-band stepped console EQ (API 550A style) | Published switch tables (7 frequencies per band, 0/±2/±4/±6/±9/±12 dB detents), peak/shelf switching on LF/HF, proportional-Q family (broad at ±2 dB, narrow at ±12 dB), 50 Hz–15 kHz band-pass and 2520 output stage. | Always-on 2520-style asymmetric soft saturation after the filters, with drive following the largest selected band gain. |
| **Parallel Passive** | 4-band parallel passive tube EQ (Manley Massive Passive style) | Published layout: four parallel passive bands with Boost/Out/Cut, Bell/Shelf, 11 switched frequencies per band, Bandwidth with passive gain/bandwidth interaction and resonant shelf dip/bell, ±20 dB effective ceiling, 18 dB/oct HPF and 18/24/60 dB/oct LPF positions.  Parallel non-stacking was verified against the passive topology description and published response curves. | Always-on light tube/line-amp asymmetric saturation at the output; the parallel band network itself is linear. |

## Notes on interpreting the curves

- The response curve shown in the editor and embedded strips is the *linear
  small-signal response* of the filter network.  Coloration stages are
  level-dependent nonlinearities and are not drawn as extra frequency-response
  deviation, which is why a clean small-signal sweep of e.g. **AIR EQ**
  matches the graph while the saturation-equipped models add harmonics only as
  level rises.
- All models run at 1× / 2× / 4× oversampling (default 4×), so the saturation
  stages and high-frequency filter warping stay well behaved up to 20 kHz.
- The **Passive Program** model reproduces the low boost + cut interaction
  because boost and cut share one passive RC network with slightly different
  turnovers; it is not two shelves subtracted from one another.  Its analytic
  response is computed from the exact 5-state WDF state-space system, so the
  plotted curve and the audio path are the same network.

## Attribution for the passive program reference

The component values, topology and simulation response tables used to
validate **Passive Program** come from the open-source *EQP-WDF-1A* project by
Alberto Barrera (Music Technology Group, Universitat Pompeu Fabra), GPL-3.0.
See `THIRD_PARTY_NOTICES.md`.
