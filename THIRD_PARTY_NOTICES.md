# Third-party notices

EQ Suite is GPL-3.0-or-later.

## hearth-dsp

The shared DSP modules under `third_party/hearth-dsp` (ADAA saturation,
oversampling, biquad/envelope helpers and related primitives) are part of
hearth-dsp, GPL-3.0-or-later.  See `third_party/hearth-dsp/THIRD_PARTY_NOTICES.md`
and `third_party/hearth-dsp/LICENSE` for algorithm provenance.

## CLAP

`third_party/clap` contains the CLAP headers, MIT licensed (see
`third_party/clap/LICENSE.md`).

## Fonts

`assets/fonts/Jost-ExtraBold.ttf` is Jost, licensed under the SIL Open Font
License 1.1.  The licence text ships beside it as `assets/fonts/OFL.txt`.

## clap-wrapper

macOS VST3/AUv2 projections use clap-wrapper (MIT) as a submodule when built
on macOS.

## Passive program circuit reference

The component values, passive topology and simulation response tables used to
build and validate the **Passive Program** WDF model are taken from the
open-source *EQP-WDF-1A* project by Alberto Barrera (Music Technology Group,
Universitat Pompeu Fabra), GPL-3.0-or-later:
<https://github.com/ABSounds/EQP-WDF-1A>.  The WDF primitives and state-space
code in this repository are an independent C++ implementation.

Product names (API, Pultec, SSL, Neve, Maag, Manley) are trademarks of their
owners and are used only to identify the classic circuits modelled here.  EQ
Suite is an original implementation and is not affiliated with or endorsed by
those manufacturers.  UI module labels are intentionally descriptive rather
than brand names.
