# BASH SEQ

Ten sequencers in one firmware for the M-VAVE FM-1. Eight tracks and two modes:

- **ABLETON**: a sequencer for Live over USB. Live owns tempo, transport, song position and key. The FM-1 is silent.
- **STANDALONE**: the FM-1 plays its own sounds at its own tempo and key. Nothing goes out over USB.

Hold **HOME** to switch, or turn MODE on the GLO page. The mode is remembered at power-on. Going standalone keeps the
tempo and key Live had.

 By Kalabash. MPL-2.0, built on [fm1-base](https://github.com/charlesvestal/fm1-base).

**Status: builds for the FM-1 and passes its simulator tests. Not yet run on a real FM-1.**

## The sounds

ENV, third page, for each track: SOUND, CUTOFF, DECAY, LEVEL. AUTO gives EUCLID and DRUMS the drum kit (laid out as
General MIDI), ACID and STEP the acid saw, and the rest the triangle. Slides glide. The LFO page sweeps the filter when
MOD CC is on. MASTER is the volume.

## Setting up Live (ABLETON mode)

1. Settings > Link, Tempo & MIDI. On the FM-1's **output** port turn on **Sync** and **Track**. On its **input** port
   turn on **Track** only. Leave Sync off there: Live is the master.
2. Key: put **BASH SEQ Key Link.amxd** on an empty MIDI track, set that track's MIDI To to the FM-1 and MIDI From to
   No Input. It needs Max for Live and Live 12. The key on the FM-1's screen turns green.
3. For each FM-1 track, make a MIDI track with MIDI From set to the FM-1 and Ch. 1 to 8, and Monitor set to In.
4. If notes sit early or late, adjust MIDI Clock Sync Delay on the output port.

Green on the screen means locked to Live. Amber means the FM-1's own setting.

## The sequencers (ALGORITHM)

| | |
|---|---|
| STEP | 64 steps with accent, slide, gate, ratchets, chance and 1:2-style conditions |
| ACID | BASH!'s generative engine: two acid types, counterpoint, arp, bass, jazz chords. Same seed, same notes |
| ORBIT | Torso T-1 style: pulses round a ring, phrases, harmony, voicing, repeats with pace and ramp |
| SERIA | Eventide Misha style: a row of intervals, played prime, retrograde, inverted or cycled, in key or 12-tone |
| EUCLID | Eight Euclidean drum lanes, each its own length |
| DRUMS | BASH!'s Groove: a kit that fills in as density rises |
| METRO | Eight stages with pulse counts, holds and slides, in the style of the RYK M-185 and Metropolis |
| CARTES | A 4 x 4 grid read on two clocks, in the style of Make Noise René |
| TURING | A looping shift register that slowly rewrites itself |
| ARP | Arpeggiator with Euclidean rhythm, from the keys or a Live clip |

## Controls

| | |
|---|---|
| SELECT / ALGORITHM / PRESETS | page / sequencer / seed (STEP: which 16 steps) |
| KNOB 1-4 | the four values on screen |
| HOME | all tracks. Hold: switch between ABLETON and STANDALONE |
| EDIT, ENV, LFO, GLO | the sequencer, track settings and sound, an LFO, mode with tempo and key |
| SEL | tap: next track. Hold + white 1-8: choose one, 9-16: mute one |
| SEQ | white keys are steps, or notes. Hold a step and turn: K1 note, K2 velocity, K3 gate, K4 condition, ALGORITHM ratchet, PRESETS accent and slide |
| REC | keys go into the pattern (STEP), or their intervals into the row (SERIA) |
| ARP | hold the chord |
| FX | tap: a new pattern. Hold: roll the dice on the knobs too |
| SAVE | tap: save. Hold + white 1-4: save to that project, 9-12: load it. While Live plays, the save waits for stop |
| PLAY | STANDALONE: start and stop. ABLETON: output on or off, as Live starts and stops the sequencers |
| OCT | key octave, or the page of steps |

In SERIA the white keys play intervals: key 8 repeats the last note, each key to the right is one scale step further up.

## Installing

The latest `bashseq.fwsc` is on the [build-output branch](https://github.com/joesmallpond-boop/BASH-Fm1/tree/build-output). Load it with
[M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/). **Back up the whole flash first**: saving a project writes over
some of what M-VAVE's firmware keeps there.

## Building

GitHub builds every change to `app/`. By hand:

`FM1_BASE=... ./build.sh` makes `app/build/bashseq.fwsc`. Tests: `FM1_BASE=... BASH_REPO=... sh tests/run.sh`.
The key link device: `python3 live/make_keylink.py live`. Browser preview: `FM1_BASE=... sh web/build.sh`, then open `web/index.html`. In Chrome on a computer it can play a real
MIDI port.
