/* ---------- studio/audio/tool.c: ferramenta do modulo studio_audio ---------- */
static const char CT_STSOUND_DESC[] =
    "Make a game sound or instrumental music as a .wav. type picks the variant (sound_step: gravel, wood...; sound_fx: explosion, coin...; sound_animal: dog...; sound_engine: car...; sound_ambience: rain...; music: calm, combat...); a wrong one is answered with the list. No voices or singing.";
static const char CT_STSOUND_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"sound_step\", \"sound_hit\", \"sound_fx\", \"sound_ui\", \"sound_animal\", \"sound_engine\", \"sound_ambience\", \"music\", \"tune\", \"sound_scene\"]}, "
    "\"type\": {\"type\": \"string\"}, \"out\": {\"type\": \"string\", \"description\": \".wav to write\"}, \"seconds\": {\"type\": \"number\", \"description\": \"fx, engine, ambience\"}, "
    "\"variant\": {\"type\": \"integer\", \"description\": \"Another take of the same sound\"}, \"room\": {\"type\": \"string\", \"description\": \"room, hall, cave, forest...\"}, "
    "\"tracks\": {\"type\": \"object\", \"description\": \"tune: {\\\"lead\\\":{\\\"instrument\\\":\\\"piano\\\",\\\"notes\\\":\\\"C4:1 E4:.5\\\"}}\"}";
STT_TOOL(ct_stsound, { stt_part(js, end, out, cap, SND_KINDS, "", NULL, "StudioSound(kind=\"sound_step\", type=\"gravel\", out=\"parts/step.wav\")"); })
