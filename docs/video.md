# Video: recorded files

katana can look at a video file that is already on disk. A decoder plugin turns the file into still pictures; everything else is C code in `src/video/`: container
headers, scene cuts, motion, choice of frames, timeline, and questions answered by the vision model in batches. Linux only.

**Only finished recordings.** There is no screen capture, camera, network address or live mode, and none is planned here. A file that another program has open for
writing, or whose size is still changing, is refused.

It is the module `video`: `katana module off video` takes away the tool, the command and `Read` of a video.

## Using it

- **`Read` of a video** returns one line of metadata, the timeline and, with a vision model, up to 6 small frames (about 100 tokens each).
- **`Video`** is called by name (in the prompt it is one short entry in the list of direct calls; `ToolSearch` has the full declaration):

| Argument | Meaning |
|---|---|
| `file_path` | the video |
| `question` | what to find out; without it, the same answer as `Read` |
| `from`, `to` | the part to look at: `90`, `1:30`, `1:02:03.5` |
| `frames` | at most this many frames (default 36, 16 with `detail=high`, limit 96) |
| `detail` | `low` (384 pixels on the longer side), `normal` (512), `high` (1024, for small text) |

- **Command line**, no model needed for the first two:

```
katana video info FILE
katana video timeline FILE [--from T] [--to T] [--frames N] [--box PIXELS] [--out FOLDER]     # --out writes the chosen frames as PNG
tools/heavy.sh ./katana video ask MODEL.gguf FILE "question" [--from T] [--to T] [--frames N] [--box PIXELS]
```

## How it works

1. **Metadata** (`meta.c`). MP4/MOV, Matroska/WebM and AVI headers are read directly. MPEG-TS, MPEG-PS, FLV, Ogg and ASF are recognized and probed by the plugin.
   A playlist or any other content under a video extension is refused.
2. **Samples** (`decode.c`, `scan.c`). The part is decoded once at up to 128 pixels and 4 samples per second (8 under 8 seconds; fewer when more than about 20
   minutes would pass 4950 samples). Above 20 minutes only the file's own key pictures are decoded, and the timeline says so. The last scan is kept in memory, so a
   second question about the same part does not decode it again.
3. **Scenes.** Each sample keeps 16x9 block colors, a histogram and the share of pixels that changed. A cut is a jump in both blocks and histogram well above its
   neighborhood; a one-sample flash is not a cut; a short run of small changes between two calm and different pictures is a gradual transition.
4. **Key frames.** One still frame per scene first, then the sample most different from those already chosen, with a small preference for uncovered stretches of
   time. A small strong change (a line of text, a card, a dialog) counts as much as a global one. A frame equal to a chosen one is never added, so a static screen
   costs one frame however long it is.
5. **Questions** (`ask.c`). The conversation is set aside with the mechanism the sub-agent uses. Frames go to the model in groups that fit a clean context (about 2600
   tokens of pictures at a time, less when the context is small), each frame after its time; every group becomes a note of at most 120 words; a last pass answers from the
   notes, which are shortened on the way if they grow too long. Only the answer enters the conversation, followed by how many frames were seen. The frames are dropped
   from memory after each group and are not written to disk.

Without a vision model, inside a sub-agent, or with the external teacher, there is no separate pass: the tool returns the timeline and, where pictures can be shown, up to 8 frames.

## The decoder plugin

A plugin is a folder in `~/.katana/plugins/<name>/` or in `plugins/<name>/` next to the executable, with a file named `video` and an executable `run`. The
repository has `plugins/ffmpeg`, which needs `ffmpeg` installed on the machine. It is called without a shell:

| Call | Output |
|---|---|
| `run doctor` | one line with the version |
| `run probe FILE` | `key=value` lines: `duration`, `width`, `height`, `rotation`, `avg_frame_rate`, `video_codec`, `audio_codec`, `sample_rate`, `channels` |
| `run frames FILE FROM TO FPS W H [keys]` | binary PPM pictures; picture i is what is on screen at FROM + i/FPS, inside W x H, never enlarged |
| `run frame FILE T W H` | one PPM: the first picture at or after T |

Errors go to standard error with a non-zero exit code. Without a plugin, metadata still works for the containers katana reads itself.

## Recorded poker sessions

For reviewing the user's own session **after it is over**. When the question or the file name is about poker:

- the file must have been written at least 30 minutes ago; otherwise the tool refuses and tells the model not to advise on a hand in progress;
- the model is told to refer to players only by seat, not to write names, nicknames or avatars, and to write "not readable" instead of guessing a card;
- nothing is stored: there is no player database and no link between one recording and another.

Whatever `docs/poker.md` offers for the statistics of a hand can take the cards, stacks and actions of such a review, by seat and for that session only. The file date
can be altered, and a file or question that does not mention poker is not recognized as such: these are guards against misuse, not proof.

## Limits

- Between two chosen frames nothing is seen. Fast actions, counting repetitions and anything shorter than a quarter of a second can be missed; ask again with `from` and `to`.
- Cut thresholds were set on generated clips, not on a labeled collection. Handheld footage and heavy effects may give extra or missing scenes.
- Each chosen frame is decoded by its own seek; high resolutions make this slower. The decoder runs at low priority on the CPU.
- Vision needs a model with a projector (`docs/vision.md`); quality on real video has not been measured, and no real model was run while writing this.
- Fragmented or damaged MP4 files without a length are refused if the plugin cannot find it either.

## Sound: what is missing to transcribe it

Not implemented; the timeline only reports the audio track. What exists: the plugin can already open the file, and the engine has general matrix kernels, attention
and, in `src/render/`, convolutions and cross-attention. What is missing, in order:

1. **Audio out of the plugin**: a verb `audio FILE FROM TO` that writes 16 kHz mono samples. Small.
2. **Front end**: windowed Fourier transform and mel filter bank, checked against reference values. Small.
3. **Speech detection**: skip silence and cut long audio at pauses, so windows of about 30 seconds do not split words. An energy rule first, a small network later.
4. **A speech model**: open weights, multilingual with good Portuguese, a license compatible with the catalog, and size to share the machine with the language model. To be chosen; this is the owner's decision.
5. **The architecture in the engine**: an audio encoder (1-D convolutions and attention) and a decoder with cross-attention, its tokenizer, conversion to GGUF, and a test against an independent implementation as in `tools/visiontest/oracle.py`. The largest part.
6. **Decoding rules**: time marks, language choice, and protection against repeated or invented text in silence and music.
7. **Joining it with the pictures**: put sentences in the timeline and in the notes of each group by time, and a transcript that is read in parts so it does not fill the context.
8. **Who is speaking** is a separate problem and would stay out: it identifies people by voice.

A cheap step before all this: read subtitles that already exist, inside the container or in a `.srt`/`.vtt` file next to it.

## Tests

`nice -n 19 sh tools/tooltest/video.sh ./katana` generates short clips (cuts, repeated scene, still screen with small changes, flash, dissolve, rotation, damaged and hostile files)
and runs the questions on a tiny random model with a fake projector: it checks the plumbing, not the quality of the answers.
