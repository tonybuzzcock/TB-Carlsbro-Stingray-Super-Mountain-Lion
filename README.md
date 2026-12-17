# TB Carlsbro Stingray Super (Mountain Lion VST)

A model of the **Carlsbro Stingray Super** guitar amplifier (the original 1974 family, solid
state) as a VST 2.4 plugin, 64-bit Intel, for **Mac OS X 10.8.5** (Pro Tools 11 through Blue Cat
PatchWork), playing through **two Carlsbro Powertone 60 12" speakers** in an open-backed cab.
Non-commercial, personal use.

![panel](https://raw.githubusercontent.com/tonybuzzcock/TB-Carlsbro-Stingray-Super-Mountain-Lion/gui-preview/panel_showcase.png)

## Sources

No schematic has been found yet. The model is built from:

- photos of the Stingray Super head's front panel (left to right below);
- the **International Musician & Recording World test of the Super Stingray (April 1975)**,
  which measured the power, the input sensitivities, the tone control ranges and the tremolo;
- the owner's note on the supply: a centre-tapped transformer and a bridge package used as two
  centre-tap full-wave rectifiers, one per rail, each reservoir with its own bleeder.

The 1975 test is of a combo whose fuzz was worked by the Master Volume and whose Channel 2 had
Middle; the head modelled here has its own Suzz section and Treble/Bass only on Channel 2, so
the panel follows the head and the test supplies the measurements.

Everything else is an estimate, named in `Source/DSP/SuperAmp.cpp`. The Suzz uses the circuit
of Carlsbro's Suzz pedal (from TB Suzz), whose name and controls it shares.

## The panel

| Upper band | Channel 1: **Volume, Presence, Treble, Middle, Bass** — Suzz: **Gain, Sustain** — **Reverb**, Tremolo: **Speed, Depth** — Channel 2: **Volume, Treble, Bass** — pilot lamp, **Master Volume** |
|---|---|
| Switch band | **Ch 1 Input** Normal/Bright, **Ch 1** on, **Suzz** footswitch, **Tre/Rev** footswitch, **Ch 2 Input** Normal/Bright, **Ch 2** on |
| Plugin strip | **Speaker** (miked 2x12 or speaker terminals), **Boost** 0 to +24 dB, **Input** ±12 dB, **Output** ±24 dB, 8 nameable presets, readout |

The footswitches replace the two f/switch jacks and glow red when on; every rocker lights up on
its engaged side. Scales are marked as on the amp. The panel is 1380 x 318.

## Matched to the 1975 measurements

The DSP tests check each of these:

| Measurement | IM&RW 1975 | Model |
|---|---|---|
| Ch 1 sensitivity for full power (Bright / Normal) | 38 / 48 mV rms | 39 / 48 mV |
| Ch 2 sensitivity for full power (Bright / Normal) | 54 / 68 mV rms | 55 / 68 mV |
| Bass swing at 50 Hz (Ch 1 / Ch 2) | 15 / 14.3 dB | 15.2 / 14.5 dB |
| Middle swing at 450 Hz | 13 dB | 13.0 dB |
| Treble swing at 10 kHz (Ch 1 / Ch 2) | 30 / 31 dB | 29.6 / 30.6 dB |
| Presence swing at 10 kHz | 9.5 dB | 9.2 dB |
| Tremolo speed | 3.3 – 7.0 Hz | 3.3 – 7.0 Hz |
| Tremolo depth at 3.3 / 7 Hz | 93% / 80% | 93% / 81% |
| Power into 8 ohms at 10% THD | 107 W | about 107 W (41.5 V peak) |
| Current limiting | re-entrant | 4 A into a short, about 10 A at full output |

## BOOST

A clean boost before the amp, 0 to +24 dB, for guitars recorded through a clean line input. Measured
against the owner's takes: a guitar through the Digi 002R's mic preamp at 9 o'clock arrives about 18 dB
hotter (and clips the converter on hard strums); 9 to 12 dB of BOOST on a clean-input take gives the
same crunch through the Suzz, without any converter clipping. At 0 dB it is a straight wire; from
about +6 dB it rounds off smoothly towards 1.5 V (a strong humbucker peaks near 1 V), inside the 4x
oversampling so a hot setting stays free of aliasing. Presets saved before BOOST existed load with it at 0.

## What is modelled (4x oversampled)

- **Input stages**: 100K into a x22 741, 100K bias; the Bright jack's 1n5 across the 100K gives
  the measured +2 dB at 1 kHz, more above.
- **Suzz** (Ch 1): the Suzz pedal's circuit with make-up gain, crossfaded by its footswitch.
- **Volume, then active tone controls** set to the measured swings: Bass (low shelf 150 Hz),
  Middle (450 Hz), Treble (high shelf 3 kHz), Presence (high shelf 5 kHz, Ch 1).
- **Reverb** (Ch 1, estimate): sent from the tone section through a bass cut (350 Hz) and a
  softly saturating driver into three springs (28.7 / 33.1 / 39.4 ms, dispersive allpasses,
  damped above 3.8 kHz, about 2.4 s decay), returned before the recovery stage.
- **Tremolo** (Ch 1): a lopsided sine ("the tremolo waveform could be better") through the
  drive's lag, which is why the depth falls from 93% to 80% as the speed rises.
- The **Tre/Rev footswitch** brings the tremolo and reverb in and out together.
- **Recovery stages** set from the measured sensitivities, **mixer**, **Master Volume**.
- **Power amp**: gain 22, slew, clipping on rails from **two centre-tap full-wave rectifiers**
  (one diode drop per rail, 4700u reservoirs with bleeders, 50 Hz mains, so the rails sag and
  ripple at 100 Hz on their own), **re-entrant current limiting** into the electrical model of
  the **two Powertone 60s**, plus the open-backed cab's voice (metal centre domes keep a little
  more top).

## Build and test

GitHub Actions builds and verifies the bundle on an Intel macOS runner (minimum OS 10.8.5,
only 10.8-era system libraries), loads it in a mini host, drives the panel offscreen and
publishes screenshots to the `gui-preview` branch. Locally on Linux:

    make -C Tests run vst-run      # DSP tests, preset store, plugin in a mini VST host
    make -C Tests asan             # the same under AddressSanitizer + UBSan

## Install

1. Actions → latest run → Artifacts → **TB-Carlsbro-Stingray-Super-mountain-lion-vst** → download.
2. Unzip (twice: the artifact zip holds `TB-Carlsbro-Stingray-Super-mountain-lion-vst.zip`).
3. Copy **TB Carlsbro Stingray Super.vst** to `/Library/Audio/Plug-Ins/VST/`.
4. Rescan in Blue Cat PatchWork.

Presets live in `~/Library/Application Support/TB/TB Carlsbro Stingray Super/Presets.txt`.
