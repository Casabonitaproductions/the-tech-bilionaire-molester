# The tech Bilionaire molester

**A noise-drenched groovebox firmware for the M-VAVE FM-1.**

![The tech Bilionaire molester — main screen](docs/card.png)

The tech Bilionaire molester turns the pocket FM-1 (~67 $) into a noise-drenched industrial machine: a
sample engine loaded with 15 hits and voices, a sub synth, six distortion circuits, four
reverbs, a GLITCH slicer, two LFOs and a step sequencer saved with each of 15 presets.
Push the VIOLENCE macro and the portrait behind the interface rots with it.

- 15 presets (patches carry their own sample, sub level, filter, distortion, verb, LFOs and sequence)
- 16-key piano-style keyboard + two-octave shift, octave and pitch interval controls
- Sample engine with sustain loops baked into the bank (every entry holds a note)
- Sub-oscillator layer (octave below the sample, detuned, short pitch envelope)
- Resonant 24 dB/oct ladder-style filter with envelope and LFO modulation
- Six distortion topologies: RAT, MUFF, TS9, FUZZ, RIOT, CRUSH — level-compensated
- Four reverbs with their own topology: ROOM, PLATE, HALL, SHIMMER (octave-up shimmer)
- GLITCH: buffer slicer (stutter, reverse, 0.5×/1.5×, bit crush, dropouts)
- Two LFOs with 12 destinations, 33 ms to 20 s
- Sequencer up to 128 steps, saved per preset, plus 10 sequence banks
- 240×240 1-bit screen with a three-state portrait that decays with the macros
- SAVE hold-to-write, factory reset, USB-MIDI firmware updates, USB rescue

## Install

The easy way: on [The Firmware Hub](https://thefirmwarehub.com/), find **The tech Bilionaire
molester** and press Install (one click over USB-MIDI; the update loader inside the
package lets you leave it for any other FM-1 firmware).

By hand, from a release:

```bash
python3 tools/fm1_install.py the-tech-bilionaire-molester-9.9.7.fwsc
```

On Linux, the account running the installer must be able to write the ALSA sequencer
(`sudo chown $USER /dev/snd/seq` or `sudo usermod -aG audio $USER`).

## Controls in short

- Buttons switch pages: MAIN (MIX / FX views), FX, ENV, LFO, SEQ, and the settings menu
- The four encoders act on what the bottom line shows (e.g. `SMP / SIN / NOISE / INTV` on MAIN MIX, `VIOLENCE / DISORDER / AWARE / REVERB` on MAIN FX)
- `OCT−` / `OCT+` transpose two octaves either way
- `SAVE` held 3 s writes the patch (release early to cancel); a short press changes nothing
- `PLAY` / `REC` drive the sequencer; the encoder menu holds clean / A.I ME / save / load / BPM

## Build

Requirements: the JieLi PI32v2 toolchain (`tools/get_toolchain.sh`), the AC79 SDK
(AC79NN_SDK_V1.2.1_2023-12-13 from gitee.com) and Python 3 with Pillow.

```bash
sh build.sh                                 # dev build   -> build/dinghy.fwsc (FM-1_1990)
sh build.sh --release 9.9                  # release -> build/dinghy-9.9.fwsc (FM-1_1994)
sh tests/run_tests.sh                       # host tests (run the app on your computer)
sh tests/run_host.sh tests/demo.txt         # render a scripted session to WAV + PNG
```

`JIELI_TOOLCHAIN` and `AC79_SDK` override the default paths.

## Identity

Package identity: **FM-1_1994** (the FM-1 answers to MIDI identity requests with it).
Update loader screen name: MOLESTER. Flash support: Puya P25Q80 (`0x856014`) and
UC25HQ80 (`0xB36014`, units sold since autumn 2026).

## Credits and licence

The tech Bilionaire molester is a fork of [Dinghy](https://github.com/zvenson/dinghy) by zvenson,
itself built on the platform of [Felucca](https://github.com/hugelton/Felucca) by Leo
Kuroshita (Hügelton Instruments) with SLOOP's changes. Those parts stay under
**GPL-3.0-only**; see `LICENSE` and `LICENSING.md` for the full attribution table.

Changes in this fork: the whole application (`firmware/src/dinghy.c`), the graphics,
the sample engine and its bank, the synth, the effects, the sequencer, the portrait,
`tools/mkbank16.py`, `tools/prep_bank.py` and the bank material. All 15 samples are
CC0 public-domain recordings, processed by this repository — see `docs/SOUNDS.md` for the
full provenance table.
