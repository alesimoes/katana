# Game studio: sound and music

**State on 2026-12-27: built and checked by calculation. Nobody has listened to any of it.** Code: `src/studio/audio/`. It follows the maker contract of [architecture.md](architecture.md): one request, one `.wav`, no new tool or command. No library, no samples, no model: everything is computed, and the same request with the same seed gives the same bytes on the same build.

## 1. Kinds

`type` picks the variant and always works. The second key in the table is a natural name for the same thing. A wrong value is refused with the whole list; a value that contains a known one is accepted (`"wet gravel"` is `gravel`).

| `kind` | Other key | Variants | Own keys (default, range) |
|---|---|---|---|
| `sound_step` | `surface` | concrete wood metal tile gravel sand snow grass leaves mud water carpet | `weight` (1, 0.2-5), `speed` (1, 0.4-3) |
| `sound_hit` | `material` | wood metal glass stone plastic flesh ceramic dirt | `size_factor` (1, 0.1-10), `force` (1, 0.1-3), `break` (0, 0-1) |
| `sound_fx` | `effect` | whoosh sword arrow punch gunshot explosion laser magic heal jump land coin door door_open chest lock lever splash thunder rockfall armor cloth heartbeat teleport | `size_factor` (1, 0.3-4), `seconds` |
| `sound_ui` | `name` | click hover confirm cancel error open close notify levelup gameover pause tick | `semitones` (0, -24 to 24) |
| `sound_animal` | `animal` | dog dog_growl wolf cat cat_hiss horse horse_snort cow sheep pig lion rooster crow owl bird duck frog hoof_walk hoof_gallop | `size_factor` (1, 0.3-4), `repeat`; hooves: `surface`, `seconds` |
| `sound_engine` | `engine` | car sports truck motorcycle boat helicopter jet electric generator | `rpm`, `load` (0.4, 0-1), `seconds` (3) |
| `sound_ambience` | `place` | wind rain storm sea stream fire forest night city cave underwater swamp desert factory space | `intensity` (0.5, 0-1), `seconds` (14, 4-120), `channels` |
| `music` | `mood` | explore calm village mystery tension combat boss chase sad victory menu horror desert space winter | section 2 |
| `tune` | | notes written by the model | section 3 |
| `sound_scene` | | several sounds placed in space | section 4 |

Keys of every kind except `sound_scene`: `variant` (another take of the same sound: use 3 or 4 for footsteps), `gain_db`, `room` (room bathroom hall cathedral cave corridor tunnel forest canyon dungeon), `wet` (0-1), `distance` in metres and `muffled` (0-1, behind a wall). `distance` and `muffled` only change the tone; the volume is left to the game, which knows where the player is.

`sound_engine` and `sound_ambience` loop, `music` and `tune` loop unless told otherwise, the rest play once. A loop carries the WAV `smpl` chunk.

```json
{"kind": "sound_step", "type": "gravel", "variant": 2, "speed": 1.6}
{"kind": "sound_hit", "material": "glass", "break": 1, "room": "hall"}
{"kind": "sound_engine", "type": "car", "rpm": 3500, "load": 0.8}
```

For a vehicle, ask for 3 or 4 values of `rpm` (for example 900, 2000, 3500, 5500); the game changes the playback speed by `current / file rpm` and crossfades between neighbours.

## 2. Adaptive music

Instrumental only (the owner discarded singing). `{"kind":"music","mood":"explore"}` gives a loop. Keys: `key` ("D"), `bpm`, `bars` (8, 2-32), `layer`, `intensity` (0.7), `channels`.

**Layers.** `layer` is `pad`, `bass`, `melody`, `drums`, `intense`, `mix` (all of them at `intensity`) or `stinger` (a short hit on the resting chord). With the same mood, key, bpm, bars, channels and seed, the five layers have exactly the same number of samples and one common gain. The game starts all of them together and only moves their volumes:

| Layer | Starts to enter at intensity | Full at |
|---|---|---|
| `pad` | 0 | 0 |
| `bass` | 0.15 | 0.27 |
| `melody` | 0.35 | 0.47 |
| `drums` | 0.55 | 0.67 |
| `intense` | 0.78 | 0.90 |

Gain of a layer: `sin(clamp((intensity - start) / 0.12, 0, 1) * pi / 2)`. Move the intensity at most 0.5 per second. All layers at full volume stay below -1 dBFS.

**Changing mood.** Use the same `key` for both, change at the next bar line, play the new mood's `stinger`, crossfade for half a second. A `curve` renders that behaviour to one file, which is also the reference for a player: `{"kind":"music","curve":[[0,0.2],[8,0.6],[16,1,"combat"],[30,0.2,"calm"]]}`.

**How it is composed.** Each mood is a row in a table: scale, tempo, chord family, instruments, drum pattern, note density. Chords move with the nearest voice leading; the last bar asks for the first. The melody is one two-bar motif in an AABA form; strong beats land on chord notes. The beat is a whole number of samples and note tails wrap around to the start, so the loop point is exact, reverberation included.

## 3. Tunes written by the model

```json
{"kind": "tune", "bpm": 120, "loop": true, "tracks": {
  "lead": {"instrument": "piano", "notes": "C4:1 E4:.5 G4:.5 [C4 E4 G4]:2 r:1", "gain_db": -3},
  "beat": {"instrument": "drums", "notes": "kick:1 snare:1 kick:1 snare:1"}}}
```

A note is a name with octave (`F#3`, `Bb4`), `[...]` a chord, `r` a rest, and the number after `:` the length in beats. Instruments: pad strings pluck piano flute brass bell bass marimba chip organ drums. Drums: kick snare hat open tom taiko shaker crash rim. Tracks take `pan`, `start` (beats) and `gain_db`. An unreadable note is refused with its text.

## 4. Scenes: mixing and 3D position

For a cutscene, a trailer or an ambience with events in fixed places. In a running game the engine's own 3D audio does this work.

```json
{"kind": "sound_scene", "seconds": 8, "room": "cave", "listener": [0, 1.6, 0], "facing": 0, "sounds": {
  "steps": {"kind": "sound_step", "type": "gravel", "every": 0.5, "pos": [-4, 0, 2], "to": [4, 0, 2]},
  "drips": {"kind": "sound_ambience", "type": "cave", "gain_db": -8},
  "theme": {"kind": "music", "mood": "tension", "gain_db": -6}}}
```

`at` is a time or a list, `every` repeats (each of the first 8 takes is different), `to` moves the source during the scene. Without `pos` the sound is not placed. Axes are those of the studio: with `facing` 0 the listener looks at +Z and has the right hand at -X. Music goes down by `duck_db` (6) while effects sound, and a look-ahead limiter closes the mix.

**Channels.** The studio's format is mono, so mono is the default everywhere. In mono a placed sound keeps distance, air absorption and Doppler, but has no direction. `"channels": 2` gives binaural stereo for headphones. It is **outside the common format**: only for uses that accept stereo.

## 5. Methods

- **Bodies that ring** (hits, wood and metal floors): sums of damped modes. Material gives the ratios, damping and contact time; a harder or faster hit excites more treble.
- **Grains** (gravel, snow, leaves, armor): random small collisions whose rate follows the force of the foot, heel then sole.
- **Water**: bubbles, with the frequency given by the radius (Minnaert) and a rising pitch.
- **Animals**: a vocal source with tremor and roughness through three moving throat resonances. Birds and owls are nearly pure tones.
- **Engines**: one pressure pulse per cylinder, through an exhaust pipe with an inverted reflection. The loop holds a whole number of cycles and is rendered twice, keeping the second pass.
- **Ambience**: filtered noise with slow random movement plus loose events. The two ends are merged with constant power.
- **Reverberation**: image sources up to order 2 for the first reflections, then a network of 8 delays with losses set by the decay time.
- **Direction**: the structural head model of Brown and Duda (delay and shadow per ear) with ear echoes that change with height. It is a generic head, not the listener's.

Levels: effects peak at -3 dBFS, engine and ambience loops at -23 LUFS, music at -16 LUFS or lower, never above -1 dBFS between samples.

**No OGG.** Writing a Vorbis encoder from scratch is not worth it here. WAV is large: about 5 MB per minute. A user who has `ffmpeg` can convert, but MP3 adds silence at the ends and breaks loops; use OGG for them.

## 6. Checks

`snd_check_file(path, why, cap)` judges a WAV and can be called by whoever validates parts; the maker does not approve its own work. It fails on: not a number, a rate other than 44100, silence, clipping, true peak above -0.9 dBFS, average away from zero, a one-shot that starts or ends abruptly, and **a loop that clicks**. The click test compares the bend of the wave at the seam with the largest bend in the 30 ms on each side; above 2.5 times and -60 dB it fails.

`sh tools/studio/audiotest/build.sh && tools/studio/audiotest/audiotest` checks the instruments of measure against known signals, that broken sounds are refused, the decay time of each room, ear delay and side, Doppler, engine frequency, tuning of the instruments, musical key, layer sizes and sum, equal bytes, bad requests, memory, and every variant of every kind. `audiotest set <folder>` writes one file of each variant to listen to; `audiotest make <file> '<json>' [seed]` makes one.

## 7. Not known

- **How it sounds.** The checks see defects, not realism, beauty or fatigue. The voices of animals and the melodies are the most likely to disappoint.
- Whether a player can tell the direction with the binaural mode.
- Import of the `smpl` loop into Godot or Unreal was not tried.
- The browser player of the studio is not part of this module: until it implements section 2, the layers are only files.
- No language model has written one of these requests.
