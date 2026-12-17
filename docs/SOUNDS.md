# Sample bank — sources and processing

All 15 samples baked into `firmware/gen/bank.h` derive from **CC0 1.0 (public domain)**
recordings. Each source was cut to length, shaped with a gentle EQ (high-pass at 30 Hz,
+1.5 dB low shelf at 110 Hz, −1.5 dB treble at 5.5 kHz) and a very light early-reflection
reverb (4 taps, 31–113 ms, 9 / 7 / 5 / 3.5 %), then re-encoded as 24-bit / 48 kHz mono FLAC
under its own name before being packed into the 22.05 kHz 16-bit firmware bank.

| # | Bank name | Kind | Source | Author / licence |
|---|---|---|---|---|
| 1 | TITAN | metal | Gong, very strong — bigsoundbank.com/gong-very-strong-s1485.html | Joseph SARDIN, BigSoundBank — CC0 |
| 2 | ANVIL | metal | Anvil #1 — bigsoundbank.com/anvil-1-s3589.html | Joseph SARDIN, BigSoundBank — CC0 |
| 3 | BELL | metal | Church Bell — bigsoundbank.com/church-bell-s0135.html | Joseph SARDIN, BigSoundBank — CC0 |
| 4 | IRON | metal | `bing1.wav` from "Metal Impact Sounds" — opengameart.org/content/metal-impact-sounds | BMacZero — CC0 |
| 5 | SHEET | metal | `metal_sheet_03.ogg` from "100 CC0 metal and wood SFX" — opengameart.org/content/100-cc0-metal-and-wood-sfx | Barina — CC0 |
| 6 | SLAM | perc | `metal_slam_01.ogg`, same pack | Barina — CC0 |
| 7 | CLAP | perc | `PF_SnareClapSpecialist_Clap_01_Crisp.wav` — phaseforge.com.co/free/snares-claps.html (original: freesound.org/people/Frederik_Sunne/sounds/438968) | Frederik_Sunne / PhaseForge — CC0 |
| 8 | CHOIR | voice | `zodik_-_deep_choir.mp3` — opengameart.org/content/zodik-deep-choir | Zodik — CC0 |
| 9 | MONSTER | voice | `monster_04.ogg` from "80 CC0 creature SFX" — opengameart.org/content/80-cc0-creature-sfx | Chasersgaming — CC0 |
| 10 | SCREAM | voice | `female_scream_1.ogg` — opengameart.org/content/female-scream-1 | mightydinosaurcol — CC0 |
| 11 | HOWL | voice | `female_hurt_grunts_groans_1.ogg` — opengameart.org/content/female-hurt-grunts-groans | Nocturnal_Vanguard — CC0 |
| 12 | YELL | voice | `3yell13.wav` from "Male Grunt/Yelling sounds" — opengameart.org/content/male-gruntyelling-sounds | HaelDB — CC0 |
| 13 | RADIO | voice | `TargetAcquired.wav` from "Robot Voice Pack" — opengameart.org/content/robot-voice-pack | Cough-E — CC0 |
| 14 | WEIRD | voice | `alien_03.ogg`, from "80 CC0 creature SFX" | Chasersgaming — CC0 |
| 15 | GROAN | voice | `zombieYell3.wav` from "Zombie / Skeleton / Monster Voice Effects" — opengameart.org/content/zombie-skeleton-monster-voice-effects | Snabisch — CC0 |

Other embedded sounds:

- `firmware/gen/voice.h` and `dont_touch.h` — recorded by the author (own voice).
- `firmware/gen/face.h` — three 1-bit 240×240 portraits derived from a royalty-free
  photo, aged and degraded procedurally by the author.
- `firmware/gen/felucca_font.h` — Terminus font (SIL OFL 1.1, see `assets/fonts/`).

Rebuild the bank from the raw files (layout: each source under `tools/bank_src/` as in the
table paths) with:

```bash
python3 tools/prep_bank.py build/bank_src      # EQ + reverb, 24-bit/48 kHz FLAC
BANK_SRC=build/bank_src python3 tools/mkbank16.py
```
