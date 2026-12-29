---
for: sound effects and instrumental music as .wav
ask: "som de passos no cascalho", "música tensa para o chefe"
words: som musica trilha barulho ruido sound music
group: sound and effects
---
When: a game needs steps, hits, engines, animals, ambience, menu sounds or a music loop.
Not: singing, speech or a known song: not available.
>> StudioSound {"kind": "sound_step", "type": "gravel", "out": "sounds/step.wav"}
>> StudioSound {"kind": "music", "type": "calm", "out": "sounds/calm.wav"}
- `kind`: sound_step, sound_hit, sound_fx, sound_ui, sound_animal, sound_engine, sound_ambience, music, tune (your notes in `tracks`), sound_scene.
- `type`: the variant: gravel, wood; explosion, coin; dog; car; rain; calm, combat.
- `variant`: another take: use 3 or 4 for steps.
- `seconds`, `room`: length; hall, cave, forest.
Back: the .wav with its length and whether it loops.
Time: at once to seconds.
Error: a wrong `type` is answered with the list.
Limit: made by calculation; nobody has judged it by ear. Let the user listen.
