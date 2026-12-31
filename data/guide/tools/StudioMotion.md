---
for: movement: a person walks, fights, does capoeira, uses weapons and guns, falls, rides, trains, plays football, dances; gaits of animals; a walk through a scene
ask: "capoeirista com faca, bravo", "anima esse cavalo que tenho", "jogador chutando a bola", "policial com pistola", "dá para andar por essa casa toda?"
acts: anima|anime|animar|animate|capoeira|andar|lutar|dancar|chutar|atirar|cair|treinar+personagem|homem|mulher|pessoa|cavalo|cachorro|animal|glb|character|horse
group: people
---
When: a person needs more than idle, walk and run; an animal has a skeleton and no movement; or you must prove that a place can be walked.
Not: to see one animation use StudioAnimation.
Not: in a game project the movements are put on by GameProject; do not call this for them.
> StudioMotion {"file": "people/joao/joao.glb", "request": "capoeirista com faca, bravo", "sheet": "moves.png"}
> StudioMotion {"op": "animate", "file": "art/horse.glb", "clips": ["idle", "walk", "gallop"], "out": "parts/horse.glb"}
>> StudioMotion {"op": "walk", "file": "places/shop.glb", "out": "walk.png"}
- `op`: life (default, a person), animate (an animal), walk (test a scene).
- `request`: how the person fights, moves and feels, in the words of the user.
- `style`, `weapon`: only to correct: boxing, kick, capoeira, mix; sword, katana, machete, knife, axe, bat, spear, staff, shield, bow, crossbow, pistol, revolver, rifle, shotgun, machinegun.
- `moves`: only these movements, by name or in words; "tudo" is all of them. Groups that come only when the request names them: ride, gym, football, sport, dance ("jogador de futebol", "academia", "anda de moto").
- `to`: walk: places that must be reached, each "x,y,z".
Back: life: <file>-live.glb with one animation per movement, weapons beside it, hit times and reach in the file. animate: what was measured in the feet. walk: m2 of floor reached, and NOT reached for each place in `to` that is not.
Answer: what the person holds stays in place in every movement; repeat every line `NOT DONE` to the user.
Time: seconds to a few minutes, more with many movements.
Error: "has no skeleton": a person file goes first through StudioModel with kind person; an animal needs a file with bones.
Limit: movements are made by code, not motion capture. Weapons, guns, the barbell and the racket are models; motorcycle, bicycle, skateboard, balls, rope, bag, bench, high bar and treadmill come animated in gear/ beside the person, with the same movement names. The car and the tennis ball do not. In FiveM the thing goes as an object, without the animation.
