# Stadiumz

![Stadiumz](docs/screenshots/stadiumz.png)

**GreasyCratez** · effect for Akai MPC standalones (and the MPC desktop software) · version 0.1.0 · MIT

The '80s belt-clip headphone amp, rebuilt from its own 1986 patent: a sustain compressor that holds
every note up, an LED distortion behind a mid band-pass, the "complex filter" speaker voicing with its 500 Hz hump,
then the wide stereo doubler and a six-tap bucket-brigade chamber echo. Four modes (Dist, Edge, Cln 1, Cln 2) and the
effects switch (Echo Off, Normal, Chorus Off, plus our Dry), with the knobs the original never had.

## Signal flow

```
in (L+R) -> Input -> Gate -> shelf high-pass (lows down, mids/highs up; Dist lowers the knee)
         -> sustain compressor (FET-style, ~30x at idle, fixed output level; Edge adds a treble boost that fades as
            the note gets louder)
         -> Dist : mid band-pass 800 Hz-5 kHz -> two-LED hard clip (2x oversampled) -> speaker filter
            Edge : 2k/4k lift -> the same clipper, driven less (cleans up when you roll the guitar volume back)
            Cln 1: 2k/4k lift -> speaker filter (the mid-boosted clean)
            Cln 2: low boost, no speaker filter (the bright, wide clean for keys, vocals, acoustic)
         -> doubler (BBD ~20 ms, triangle LFO 1.7 Hz) + chamber echo (6-tap BBD + output chip, fed back)
         -> stereo: right = main + a little doubler, left = doubler + a little main (the box's own offset mix)
         -> Width -> Mix (against the dry input) -> Level
```

## Controls (AMP page, Q-Links in four vertical columns)

| Column | Controls |
|---|---|
| PANEL | **Input** (dB into the compressor: more = more squash), **Mode** (Dist / Edge / Cln 1 / Cln 2), **Effects** (Echo Off / Normal / Chorus Off / Dry), **Level** |
| AMP (ours) | **Sustain** (compressor idle gain, 4x-200x; ~30x is stock), **Treble** (the low-level treble boost in front of the dirt: stock in Edge, added to the other modes above 50 %), **Cab** (speaker filter top, 2.5-6.5 kHz, 4 kHz stock), **Gate** (noise gate in front of the compressor, Off or -90..-40 dB) |
| DOUBLER (ours) | **Rate**, **Depth** (sweep in ms), **Delay** (centre), **Width** (100 % = the box's hard-panned spread, 0 = mono) |
| ECHO (ours) | **Echo** (level), **Time** (BBD clock: tap times x0.5..x2, darker when longer), **Regen** (recirculation), **Mix** |

The two sliders on the drawn box (effects and mode) are live too: drag them or tap for the menu.

**BENT** page (inert while BEND is down; Bend Off is bit-identical): Clock (slow the BBD clock: longer, darker, grittier
wet), Starve (dying AA cells: lower, lopsided clipping), Pump (the FET breathes), Howl (echo runaway), Fold (the LEDs
fold), Warble (wobbly doubler clock), Voice LED / Diode (the 1982 four-diode soft clip) / Fuzz, Bend.

MPC Sample Knob FX: Input / Mode / Mix, SHIFT: FX / Sustain / Echo.

## Programs

Init (the box as shipped: Dist, Normal), Arena Lead, Feeling Clean, Edge Rhythm, Clean Sparkle, Studio Clean 2,
Tuning Position, Dry Sustainer, Long Chorus, Big Chamber, Keys Wash, Drum Crunch, Dark Cab Lead, Mono Bedroom, and five
Bent programs (Dying Batteries, Slow Clock, Breather, Runaway Room, Folded Diodes).

## Honest status

- Built and tested offline on 2026-12-17: DSP tests (levels per mode, every program, all knobs live, bends inert when
  off, 60 s feedback runs, block sizes, 44.1/96 kHz), host_sim PASS (~1.6 % of a desktop core per block),
  preset_report_check PASS, validator 0 warnings, level_check and wet_check (0 FAIL) from the GreasyCratez handbook.
- Tested on the MPC Key 61 (MPC OS 3.11.0.12), see `tested.json`. Not tested on other MPC models or on the MPC Sample. CPU on the MPC's ARM core not measured (expect a few percent: one mono amp
  with a 2x oversampled clipper, two delay lines).
- The output does not follow the input level: the compressor holds it near a fixed level, so quiet playing comes up
  ~18 dB. That is the sound; lower Sustain for less.
- The drawn VOL and ON/OFF sliders are print only. Level is the live output control.
- Corners come from the 1986 patent; gains and time constants it does not print are our reading (a patent is the only source; no design notes ship).

## Install

Copy `GreasyCratez - VST - Stadiumz` into `VST2 Plugins` on an MPC drive. Needs MPC OS 3.10.1 or later with
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support. It is an effect, so it also runs
on the MPC Sample as Knob FX (firmware 1.4.0+, MIDI Config > Dev Enhancements (Beta) > Custom Plug-In Support).

Build: `python tools/build_all.py` from this folder (inside `<sdk>/plugins/`).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Changes

* **0.1.0** (2026-12-18): first release.

## Licence

Code MIT, fonts OFL (Barlow, Sedgwick Ave). No code or artwork from the original hardware or its maker.
