# ffmpeg plugin: video decoding for katana

katana has no video decoder of its own. This folder is the bridge to the `ffmpeg` of the machine: `run` turns a recorded
file into still pictures on its standard output, and everything else (scene cuts, choice of frames, timeline, questions)
is C code inside katana. See `docs/video.md` for the contract; another decoder can take its place by providing the same verbs.

- Found next to the katana executable (`plugins/ffmpeg`) or in `~/.katana/plugins/ffmpeg`, which wins.
- Needs `ffmpeg` and, for containers katana does not read itself, `ffprobe`. `KATANA_FFMPEG` and `KATANA_FFPROBE` name others. Nothing is installed or bundled.
- Only regular local files: no network protocol, capture device or playlist is passed to the decoder.

Check it: `plugins/ffmpeg/run doctor`, then `katana video info FILE`.
