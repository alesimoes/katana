# Vision: images in the conversation

Models with a vision projector (`mmproj-*.gguf` next to the model file) can look at images: Qwen4-35B-A3B (the reference
model) and Qwen3.6-35B-A3B. For Qwen4, `katana pull qwen4-vision` downloads the projector (899 MB) as
`models/mmproj-Qwen4-35B-A3B-F16.gguf`; `katana setup` offers it when a Qwen4 model is in the folder. The projector is matched
to the model by its `general.basename` (or `general.name`), so several projectors can share the folder. Without one, every
image request gets a message that says which file is missing and how to get it; nothing crashes.

Image input is the module `vision` (`docs/modules.md`): while it is off, images are refused and nothing of them stays in memory.

## Formats and photos

- JPEG (baseline and progressive), PNG, WebP (lossy, lossless, alpha; first frame of an animation) and BMP, decoded by our own
  code. TIFF, HEIC and AVIF are recognized and answered with a hint to convert.
- EXIF orientation is applied for JPEG, PNG and WebP: the model sees the photo upright.
- Up to 32768 pixels a side. PNG, WebP and BMP up to 64 million pixels; JPEG up to 220 million (above 50.5 million it is
  decoded at 1/2 or 1/4). Every image is then resized to fit `KATANA_IMAGE_TOKENS`.

## Positions with Qwen4

Image vectors use three-axis positions (time, row, column). In Qwen4 the sparse attention indexer uses them too (a block key
takes the position of the first token of its block), and the n-gram tables see the image token id for every image vector. Both
run on the CPU and on the card (`q4_ang` in `src/engine/qwen4exp.c`, `q4g_angles` in `src/engine/vk_qwen4exp.c`).
Speculative generation on the card is off while the conversation holds an image.

## Showing an image in any message

Write `@image(PATH)` anywhere in a user message, in the terminal REPL (`agent` and `chat`) and in the desktop line protocol
(a normal user line). Several images per message are fine: `compare @image(a.png) with @image(~/b.jpg)`.

- PATH may be absolute, relative to the working folder, or start with `~/`. Quotes and spaces around it are ignored.
  A path with `)` goes between quotes: `@image("/photos/beach (2).jpg")`.
- A message sent while the agent works (STEER) accepts `@image(PATH)` too: the picture enters with the next tool result.
- Each use is replaced before tokenization by `[image /abs/path: WxH pixels, N tokens]` plus the image mark, so the model
  sees the path, the size and the picture, in the place where you wrote it. The image costs at most
  `KATANA_IMAGE_TOKENS` tokens (default 1000) and counts in the `TOKENS` line like any text.
- A file that is missing, unreadable, too large, or not a supported format is not attached: the message
  keeps `[image PATH not attached: reason]` (the model is told) and the same line goes to stderr. The turn still runs.
  An empty `@image()` or one without a closing `)` stays plain text.
- `--image FILE` at startup still works; those images go in front of the first message.
- The Read tool also attaches an image file when vision is on, so "look at this file" works without the syntax. Without a
  projector Read says the model has no vision input.

## Later turns and compaction

An image stays in the conversation for the following turns. When the history is summarized to free context, the last two images
the user sent stay as pictures and up to eight others stay as path lines, which the model can open again with Read.

## Sessions, prefix cache, regrow

The session stores the text (path, size, mark with the SHA-256 of the file), never pixels. The original file is copied into
`~/.katana/cache/img-HASH.bin` (the most recently used are kept, up to 1000 files and 1 GB), so resuming a session re-encodes the picture even if the
original moved. If the copy is gone too, the mark is dropped and the `[image PATH: ...]` line stays as a note. The prefix
cache keys on the file hash, and `agent_regrow` reloads the same history, so both behave as before.

Tests without the 22 GB model: `sh tools/visiontest/run.sh ./katana` (the unit part covers the `@image` resolution; `oracle.py`
compares the decoders with Pillow, WebP and rotated photos included). `sh tools/tinymodel/qwen4exp_test.sh` checks image
positions on a tiny Qwen4 against the Python reference, CPU and card. `katana compacttest` covers images across a summary.
