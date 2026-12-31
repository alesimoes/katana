---
for: a horse from one sentence, with coat, mane, saddle, armor, gaits, and its rider: mount, gaits, sword and bow on horseback
ask: "cavalo preto de guerra com crina longa e manta vermelha", "pônei malhado sem sela", "quero um cavaleiro montado"
words: cavalo cavalos egua ponei poney garanhao corcel horse pony stallion mare
group: people
---
When: a horse or a pony, alone, or with somebody who rides it.
Not: a horse that exists as a file, with bones, gets gaits with StudioMotion and op animate.
Not: donkeys, unicorns, wings and foals are not made; a cart is an object, StudioMake.
> StudioHorse {"request": "cavalo preto de guerra com crina longa e manta vermelha"}
> StudioHorse {"request": "cavalo alazão com sela", "rider": "art/hero.glb", "out": "art/hero_horse"}
>> StudioHorse {"request": "cavalo de guerra com armadura", "mane": "longa", "tail": "longa", "blanket": "vermelho", "leather": "preto", "armor": true, "bulk": 0.5, "texture": 1024, "triangles": 40000, "seed": 3}
- `request`: the words of the user; size, coat, mane, tail, marks, saddle, blanket, bridle and armor are read from them.
- `rider`: the .glb of a person, made first with StudioCharacter. Without a saddle in the words it brings one; "sem sela" rides bareback.
- `height`, `coat`, `saddle`: only to correct. saddle is none, english, western or war.
More keys: mane, tail (metres, or words), blanket, leather (colors), armor, bulk (-1 slender to 1 heavy), texture, triangles, seed.
Back: <out>/horse.glb with idle, rest, graze, walk, trot, canter, gallop, back, jump, rear, kick, hit and die; with `rider`, rider.glb with mount, dismount, ride_*, gallop_sword_* and canter_bow_*. Both have the same origin: play ride_trot on the rider with trot on the horse, from the same instant.
Time: about a minute with a rider.
Error: a coat or a saddle that is not known is answered with the valid ones.
Limit: one rider fits one horse; another saddle or height needs its own rider.glb. No breeds copied exactly, only their size and build.
