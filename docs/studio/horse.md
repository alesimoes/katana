# Horses (`studio_horse`)

A horse made by the engine from one sentence: body, coat, mane, tail, tack, skeleton, skin and every movement, and the movements of a person on that saddle. No model file, no other program.

```
katana studio horse "cavalo preto de guerra, crina longa, manta vermelha" --rider art/hero.glb -o art/knight
katana studio horse "ponei malhado sem sela" --plan      what was understood, without making it
katana studio horse check [clip|all]                     the movements in numbers; with a name, the joint angles too
```

Tool: `StudioHorse(request="...", rider="art/hero.glb")`. The same request goes through the command, the tool and JSON (`@file`).

## The request

| What | Words (Portuguese or English) | Key |
|---|---|---|
| Size and build | pônei, puro-sangue, percheron or tração, árabe, quarto de milha, lusitano, frísio, mustang, cavalo de guerra; pequeno, grande, magro, forte; `1,65 m` | `height` (metres at the withers, 0.9 to 2.0), `bulk` (-1 slender to 1 heavy) |
| Coat | castanho, castanho-escuro, alazão, preto, tordilho, branco, palomino, baio, lobuno, malhado, appaloosa, or any color | `coat` (bay, dark_bay, chestnut, black, gray, white, palomino, buckskin, dun, pinto, appaloosa, `#rrggbb`) |
| Mane and tail | crina longa, curta, aparada, sem crina, crina branca; rabo curto, longo | `mane` (metres), `tail` (1 = common) |
| White marks | estrela, faixa na testa, cara branca, patas brancas | in the words |
| Saddle | sela, sela inglesa, western or cowboy, de guerra or medieval, sem sela | `saddle` (none, english, western, war) |
| Tack | arreios or cabeçada, manta azul, sela de couro preto, armadura | `blanket`, `leather` (colors), `armor` |

A color beside "sela", "manta" or "crina" belongs to that thing, not to the coat. What was asked and cannot be made (braids, wings, a foal) is said in the answer, on the line `not made:`.

## The model

- **Body** (`body.c`, `mesh.c`): a distance field of tubes and muscles placed on the bones, meshed once and simplified. All of it is written for a horse of 1.60 m at the withers and scaled at the end. `bulk` changes the thickness of muscle and bone, not the length of the legs.
- **Skeleton**: 50 bones. Foreleg: scapula, humerus, radius, cannon, pastern, hoof. Hind leg: femur, tibia, hind cannon, hind pastern, hind hoof. Plus four of the neck, head, jaw, ears, six of the tail, four of the mane, forelock, `saddle`, `stirrup_L`, `stirrup_R` and `rein_hold`.
- **Coat** (`coat.c`): color, relief and roughness painted from the anatomy: dark points, dapples, white marks, muzzle, hooves.
- **Hair** (`hair.c`): locks of strands with alpha that fall by gravity and lie on the neck; mane, tail, forelock and the feathers of heavy horses.
- **Tack** (`tack.c`): bridle, bit and reins that reach the hands, blanket, saddle, girth, leathers and stirrups; steel on the head with `armor`.

## The gaits

One pose comes from few controls: the trunk, the neck, and where each hoof is. The rest is the anatomy (`gait.c`):

- The foreleg has no bone joint with the trunk: the scapula slides. The carpus is locked straight while the hoof is on the ground and folds only in the air.
- In the hind leg the stifle and the hock flex together.
- The fetlock sinks with the load.
- A hoof on the ground moves back exactly at the speed of the horse.

| Gait | Beats | Speed at 1.60 m | Cycle |
|---|---|---|---|
| walk | 4: left hind, left fore, right hind, right fore | 1.65 m/s | 1.08 s |
| trot | 2: diagonal pairs | 3.7 m/s | 0.72 s |
| canter | 3, right lead, and a moment in the air | 5.6 m/s | 0.60 s |
| gallop | 4, right lead, and a moment in the air | 11 m/s | 0.46 s |

Speeds grow with the height; the cycle stays. The other clips: back, jump (from the last stride to the first after it), idle, rest, graze, rear, kick, hit and die, which ends lying on its side.

## The rider

The rider has the **same origin as the horse**: put both at the same place, play the same instant, and the hips are on the seat, the balls of the feet on the stirrups and the hands on the reins in every frame, because each frame is solved on the pose of the horse in that frame (`rider.c`). The rider fits one horse: another height or saddle needs its own `rider.glb`.

| Clip | Horse | What |
|---|---|---|
| `ride_idle`, `ride_walk`, `ride_canter`, `ride_back`, `ride_hit` | the same name | seated, the hips follow the back |
| `ride_trot` | trot | posting |
| `ride_gallop` | gallop | off the saddle, weight in the stirrups |
| `ride_rear`, `ride_jump` | rear, jump | to the neck; folded over the jump |
| `mount`, `dismount` | idle | by the left side, from 0.80 m |
| `ride_sword_ready`, `ride_sword_right`, `ride_sword_left` | idle | sword in the right hand, reins in the left |
| `gallop_sword_ready`, `gallop_sword_right`, `gallop_sword_left`, `gallop_sword_charge` | gallop | the same in the gallop; the time is a whole number of strides |
| `ride_bow_ready`, `_nock`, `_draw`, `_aim`, `_release` | idle | both hands off the reins; the arrow points 26 degrees to the left of the horse |
| `canter_bow_ready`, `_draw`, `_aim`, `_release` | canter | the same in the canter |

Facts for the game are in the extras of the root node. Horse: `horse` (seat, stirrups, reins, `gaits` with speeds, `mount` with place and yaw) and `motion`. Rider: `rider` and `motion`, where each clip says the clip of the `horse` it goes with, `upper` when only the trunk and arms differ from the seated clip, `hit` with the path of the blade, and `event` with the instant of the arrow.

## Riding in a game

In a game project ([director.md](director.md)) a horse is a vehicle whose name or look says so, or with `kind` `"horse"`:

```
GameThing {"type": "vehicle", "name": "Relampago", "look": "cavalo alazao com sela e arreios"}
```

- `make` builds the horse with this tool and adds the saddle movements to the player. For that the request takes two more keys: `only` (just the seated clips, on a light horse that is not saved) and `as` (a suffix: the first horse has none, the others have `@id`, because each saddle fits its own horse).
- **Keys**: E mounts, at any side: the player walks round to the left, mounts, and E again dismounts. W trots, Shift gallops, S stops and then goes back, A and D turn, Space jumps when it is moving, G rears when it stands. With a sword the attack button cuts to the side where the enemy is; with a bow the right button aims and the attack one shoots. Other weapons stay put away while riding.
- The gait follows the real speed over the ground, so the hoof does not slide; between two gaits the phase is kept. Height and slope come from the ground under each hoof. In the jump, what is lower than 1 m passes under.
- The rider plays the clip of the horse at its instant; sword and bow go over the trunk and arms only.
- Rules: `horse` in `data/motion/rules.json` or the file with the rules of the game; `horse.js` in the browser and `horse.gd` in Godot are the same rule. A mission step `drive` works with a horse, and the automatic player rides it.
- **Not in Unreal**: there a horse is still a plain vehicle, without mounting. People of the game other than the player do not ride, and a horse is not wounded.

`node tools/horsetest/ride.mjs <web folder> <horse.glb> <player.glb>` and `tools/horsetest/ride.gd` ride without a screen: mount from the far side, gaits, turn, jump, cut, arrow, distance from the hips to the saddle, dismount.

## The check

`katana studio horse check` measures every clip without drawing: hoof that slides, body or hoof under the floor, leg that does not reach, loop that does not close, bone that turns too fast. The rider is measured when it is made: hips against the seat, feet against the stirrups, rein hand against the rein, legs inside the horse, and the limits of a body ([motion.md](motion.md)); a clip outside them is named in the answer.

For development, `sh tools/horsetest/build.sh` builds the horse alone in seconds; `horsetest rider person.glb` prints the check of each rider clip, and `horsetest row` puts frames side by side in one `.glb` to be drawn.
