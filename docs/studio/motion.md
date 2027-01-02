# Movement and fighting of people

Module `studio_motion` (`src/modules/studio_motion.c`, code in `src/studio/motion/`). It puts every movement of a person on a skeleton, with the times, reach and damage that a game needs, and carries the fight into the game project. Gaits of animals and the walk through a scene are the other half of the module: [engines.md](../body/engines.md), section 7.

`katana module off studio_motion` turns it off: nothing in the core or in the other modules needs it. The game project then goes back to its simple people.

## Use

One request is enough. In a game project not even that: `GameProject(op="build")` calls it for each character.

```
StudioMotion(file="art/hero.glb", request="capoeirista com faca, bravo")
```

```
katana studio life hero.glb --request "arqueiro velho e cansado"      writes hero-live.glb
katana studio life hero.glb --style boxing --weapon "espada, arco" --mood proud --sheet moves.png
katana studio life hero.glb --moves "andar, correr, voadora"           only these
katana studio life list [words]                                        the movements, with damage and time
katana studio life weapon espada -o sword.glb                          one weapon ready for the hand
katana studio life library UAL1.glb UAL2.glb                           installs animations you already have
katana studio life game hero-live.glb <godot folder> hero              the fight in a Godot game
```

| Key | Values |
|---|---|
| `style` | `boxing`, `kick`, `capoeira`, `mix` (default). Words in Portuguese or English: "boxeador", "muay thai", "briga de rua" |
| `weapon` | one or more: `sword`, `katana`, `machete`, `knife`, `axe`, `bat`, `spear`, `staff`, `shield`, `bow`, `crossbow`, `pistol`, `revolver`, `rifle`, `shotgun`, `machinegun` |
| `mood` | `calm`, `happy`, `sad`, `angry`, `tired`, `proud`, `scared`, `drunk` |
| `weight`, `age` | default: read from the body (`extras.body` of the root and the volume of the mesh) |
| `moves` | default: everything of the style and of the weapons, without the groups of the next section that wait to be asked; `tudo` = all |
| `add` | a `.json` with movements, styles or weapons of yours |

The answer says what was made, by code or from the library, and what was measured in the written file: distance of the joints from what was calculated, sliding of planted feet, feet under the floor.

**What comes out.** The same `.glb`, with the skin, bones and textures it had, plus one animation per movement and, in `extras` of the root, `motion` (one entry per movement) and `life` (the person, the style and the weapons). Models of the weapons are in `weapons/` beside it. Movements that travel (roll, flying kick, dodge) are written **in place**; the path is in `extras.motion.<name>.travel`, and the game moves the body.

## The movements

329 in all; 69 of them wait in the groups below until somebody asks. The files are `data/motion/moves.json` and one per group in `data/motion/extra/`.

- **Life**: idle (breathes, shifts the weight, looks around), talk.
- **Moving**: walk (forward, back, sides), run, sprint, turn, crouch, crouch walk, jump, fall, land, roll, get up.
- **Boxing**: jab, cross, hook, uppercut, overhand; slips to both sides.
- **Kicks**: front, side, roundhouse, low, flying kick (voadora).
- **Capoeira**: ginga, au, meia-lua de frente (`half_moon`), meia-lua de compasso (`compasso`), martelo, armada, rasteira (`sweep`), cocorinha, esquiva, negativa.
- **Defence and pain**: block, dodges, hit on the head, body and leg, broken guard.
- **Deaths** (`die*`, `knockdown*`, `knockout`): one for each cause and side: shot in the head, chest or by a burst, blade from the front or the back, blow, fall. The knees give way first, the trunk follows, the arms and the head come late and loose.
- **Impacts and falls**: hit by a car (front, side, back, over the hood), thrown from a motorcycle, a bicycle and a skateboard, shot in the chest, belly or leg, wounded on the ground, heavy blow, dizzy, fall from a height, slip, trip, push, explosion, burning, electric shock, and ways to get up.
- **Everyday**: sit, lie, sleep, eat, drink, phone, wave, clap, cry, surrender, carry, push, drag, open a door, limp, ladder, stairs, vault, climb a wall, hang, crawl, swim, dive.
- **Each weapon**: draw, put away, ready, walk armed, block and attacks; bow: nock, draw, hold, release, lower; crossbow: span the string with the foot in the stirrup, raise, aim, shoot, lower; knife and spear are also thrown. Guns: draw, put away, ready, walk, run, raise, aim, walk aiming, shoot, reload, lower; pistol and rifle also crouched and prone.

These groups enter only when the request, the style or `moves` names them, so that a common person does not carry them (`set` of the movement):

| Group | Movements | Models |
|---|---|---|
| `ride` | motorcycle, bicycle, skateboard, steering wheel; getting on and off | motorcycle, bicycle, skateboard; not the car |
| `gym` | bench press, squat, deadlift, curl, shoulder press, row; push up, plank, sit up, pull up, treadmill, jumping jack, lunge, stretch | barbell, weight bench, pull up bar, treadmill |
| `football` | run with the ball, dribble, step over, pass, shots, header, chest, juggling, tackle, throw-in, keeper, celebration | the ball, in the movements that touch it; `event` is the moment of the touch |
| `sport` | basketball, volleyball, tennis, punching bag, skipping rope | volleyball, basketball, punching bag, skipping rope, racket; not the tennis ball |
| `dance` | party, samba, hip hop, funk, slow | |
| `hands` | open and close the hands | |
| `flight` | take off, hover, fly lying flat, fly with a fist ahead, landing | |

### Things

A movement that uses a motorcycle, a bicycle, a skateboard, a ball, a rope, a bag, a bench, a bar or a treadmill comes with it. `gear/<thing>.glb` is written beside the person's file, with one bone per moving part (wheels, fork, crank, pedals, bag, 36 pieces of rope), the places of hands, feet and seat in `extras.gear.sockets`, and one animation per movement **with the same name and length as the person's**. Any engine shows both together: put the thing where the person is and play the same name at the same time. `motion[clip].gear` names the thing of a movement and `life.gear` lists them.

- The thing has its real size and the person goes to it: the hip moves until the skin touches the seat, soles go to pegs and pedals, palms to the grips. A person whose legs differ more than 12% from an adult's gets a thing of her size.
- Wheels turn with the speed of the movement, the crank follows the feet, the bag is a damped pendulum pushed by each punch, the rope keeps its length and passes under the feet at the top of the jump, a ball in the air falls with real gravity and touches the skin at the moment of the hit.
- `data/motion/gear.json` says which movement uses what: windows of contact in seconds (`hands`, `footL`, `seat`: 1 = always, or `[from, to]`), `speed`, `lean`, `hits` of the bag and the keys of the ball `[time, where, how]` (where: `palms`, `palmL`, `footR`, `toeR`, `sideR`, `head`, `chest`, `arms`, `rest`, `under`, or a point; how: `h` held, `f` flies, `r` rolls, `s` still).
- `katana studio life check` prints, for these movements, the distance between each limb and its place and fails above 12 mm.
- Shapes: `src/studio/object/gear.c`, finished once in `~/.katana/motion/things/` (`katana studio life thing <name> -o f.glb`). `StudioMake("bicicleta")` makes the same thing alone, as `<name>_rig.glb` with parts and sockets.
- In a game the thing is visible only while its movement plays. Godot, web and Unreal copy it to `assets/gear/<person>/`. FiveM receives the thing as an object, not the animation: katana does not write animations for FiveM.

### Quiver

`katana studio life person.glb --quiver quiver.glb` puts a standing quiver (mouth up, front to +Z) on the back of the person (`src/studio/motion/quiver.c`). The place is measured on the body: the mouth behind the right shoulder, where the hand of `bow_nock` looks for the arrow, the foot towards the left hip, the lean that follows the back best, touching the part that stands out most (a fur collar, armor) without entering it. The quiver stays a piece of its own: `gear/quiver.glb`, scaled to the height of the person, with its bone and place in `life.worn` (`name`, `bone`, `at`: position and quaternion in the space of the bone). `<out>_held.glb` shows it in place. Hair and cape that swing go around it, and weapons kept on the back sit outside it. The answer says how far the quiver is from the back and how deep the trunk, the hair and the limbs enter the tube or the feathers over all the movements. Its strap is a second piece of the 3D network, a straight standing strip with a buckle (`quiver_strap.glb` beside the quiver, or `--strap`), which `src/studio/motion/strap.c` bends around the trunk: from the mouth of the tube over the right shoulder, across the chest, around the left waist and up the back to the tube. The path is the taut line (convex hull) of two upright cuts of the trunk, front and back, each measured on five parallel planes, so it enters nothing and lies flat over its whole width; the plain part of the piece repeats mirrored and the buckle sits on the chest. Each row follows the skin under it, the ends follow the chest bone like the quiver, and the strap is lifted where the clothes push against it in the movements. It is the part `quiver_strap` of the figure (`life.worn[].strap` gives its name, so that a game hides both together). Without the piece, or without a way around the trunk, the answer says that the quiver has no strap.

### By code and from a library

| Source | What |
|---|---|
| Code (default) | **all of them**. Nothing has to be installed |
| Library, if installed | `talk`, `sprint`, `knockdown`, `die`, `get_up` use a clip when it fits this body; if its feet slide or enter the floor, the version by code is used |

Fighting stays by code even with a library, because the hit times, the reach and the combos are tied to the poses. No movement here is motion capture: poses were drawn by hand as data and judged by eye on frame sheets. "By code" means good balance, timing and contact with the floor, not the detail of a real athlete.

## How it is made

1. **Controls, not bones** (`human.c`). A movement says where the hip, feet and hands are, where the trunk and head turn and where the weapon points. Lengths are in legs and arms of the person, so a child and a tall man need no version of their own. Inverse kinematics finds the bones, and what is written is the difference from the rest pose. So one movement serves our skeleton and the names of Unreal, Mixamo and VRM.
2. **Keys** (`keys.c`). The curve between two keys does not pass the written value (monotone cubic), and a `hit` key arrives with speed.
3. **Gaits** come from period, speed and the share of time with the foot down. A planted foot goes back exactly at the speed of the body. The leg in the air follows the angles of hip and knee of human walking and running (published averages, rounded), corrected to leave and land where the planted foot is. The hip keeps one smooth curve, as high as the longest reach of the leg allows. Gaits are written at 60 keys per second, an even number per cycle, so the right leg does exactly what the left one does half a cycle later.
   A pose of guard has one foot ahead. In a gait both feet return to the same line (`even` of the gait, 1 by default when walking forward or back; 0 keeps the pose), otherwise the person limps. The arms and the weapon stay where the pose puts them.
4. **Variation** (`frames.c`). Weight, age and mood change the pace, stride, sway, arms, stoop and lift. In a strike they enter only in part: the posture changes, the aim does not.
5. **Library clips** are transferred by the direction of each limb, then their feet are planted again.
6. **Weapons** (`arms.c`). Grip at the origin, tip at +Y, edge at +Z. The main hand obeys the direction of the weapon and the other hand goes to the handle, or to the string. The grip is measured on the skin of this hand (`grip.c`): the handle, a cylinder of `thick` metres of radius, rests on the palm and crosses it 70% of the way from the wrist to the knuckles; the three joints of each finger are searched together until the skin of every phalanx touches the handle with the tip in front of it, and the thumb closes last, over the other fingers. It is solved once for each handle. Hands without skin on the fingers (a mitten, a sparse mesh) and the hands on a gun close by the bones, and on a gun the index stays on the trigger.
7. **Loose bodies** (`ground.c`). In falls and deaths `limp` hands the arms to gravity and `mvg_rest` settles the body on the floor by its own skin. When a movement ends lifeless, `mvg_lay` lowers the trunk and finds, for each leg, the lowest pose that enters neither the floor nor the other leg. An arm that has to change sides during a fall crosses over in the time an arm takes (`mvg_cross`), and a loose arm does not twist past the shoulder nor stay under the floor (`mvg_slack`). The lower arm of a body that falls on its side comes out in front of it; face down, both arms come out at the sides, and elbows without life drop to the floor.
8. **Weight between the keys** (`mv_mass`, `mv_breathe`). Trunk, head and arms follow with a small delay, the chest after the hips; standing loops breathe and shift the weight, more so with a weapon in the hand.
9. **Elbow and wrist** (`mv_swivel`, `mv_wrist`). The elbow is chosen over the whole movement, not frame by frame: away from the clothes, below the hand, without sudden turns, and never towards the middle of the body: a loose arm has its elbow out or back (`mv_inward`). A two-handed handle, a rifle and a hand that carries the body are allowed more. The wrist keeps the range of a wrist (roll, side, bend); when the weapon asks for more, the weapon gives way.
10. **Dressed body** (`mvg_wall`, `mvg_clear`). The torso is measured from the mesh with its clothes, and a hand or forearm that would enter it is pushed out, a little before and a little after. A two-handed weapon is moved at most 5 cm, so that the strike stays where it was written.
11. **Hands that touch** (`mvg_meet`, `mvg_skull`). Two free hands that face each other get parallel palms and meet without one going through the other. A hand never enters the head. A hand planted on a wall, a seat or the floor stays where it landed until the key that lifts it.
12. **Skin of the limbs** (`twist.c`). Plain skinning thins an elbow that bends while the forearm rolls. Helper bones are added to the person when the movements are made: `shoulder_twist`, `upper_arm_twist_1`, `upper_arm_twist_2`, `elbow_twist`, `forearm_twist_1`, `forearm_twist_2` and `knee_twist`, on each side. The forearm bone only bends, in one plane, and the roll of the palm is spread along the forearm. The helpers are ordinary bones with ordinary rotation tracks inside the `.glb`, so an engine needs no script for them. The FiveM conversion gives their weight back to the parent bone.
13. **The arm works from the shoulder to the fingers** (`mv_arm`, `mv_trail`). The clavicle only helps when the hand goes above the shoulder, to the end of its reach, across the chest or behind. The hand lags behind the body, the elbow bends in the middle of a swing, the wrist drags behind the forearm and the fingers come last. This is quiet at a hit, at both ends of a movement, in a planted hand and in a lifeless body. `"firm": 1` in a movement turns it off, for a hand that carries or touches a thing.
14. **Fit to the body** (`fit.c`). The keys are the same for everybody, but a short arm, a long leg or a big hand can take the solution where a body does not go. The finished movement is measured on this person with the limits of `life check`, and only what goes past them is done again: the elbow turns around the line from shoulder to hand, for the whole movement at once and with the hand where it was; a wrist that turns too fast shares the turn with its neighbours; an arm or a body inside the floor comes out of it. A loose arm is pulled back whole, a body that stands on its hands comes down until the hand touches the floor (`mvf_land`), and on a vehicle a short arm makes the trunk lean (`gu_bow`). With two hands on a handle no single weight works for every body, so the movement is made again with other weights until it passes the check (`MV_MIX`). The fingers on a gun open joint by joint until their own skin rests on the handle (`mv_unsink`). There are no numbers per character.
15. **Behind the shoulder** (`mv_armuse`). A hand that goes to the quiver or to a weapon on the back passes over the front of the shoulder, with the elbow forward and up, and returns the same way. The shoulder limit depends on the height: with the arm low the elbow goes 60 degrees behind the back, level 35, and raised, or with the hand above and behind the shoulder, only 8; raised it also stops at the head instead of crossing it. A weapon stowed head down on the back has its handle behind the shoulder that draws it (`mva_rest`), and it changes between back and hand while the fingers close. Its head follows a little later, behind the back and over the shoulder, so that it does not come out through the chest.

Transitions are made in the game, by blending (0.08 to 0.2 s) with the state machine below.

## In the game

The rules below are the same in Godot, in the browser and in Unreal, and their numbers are in `data/motion/rules.json` ([targets.md](targets.md)). The file names are those of Godot.

`GameProject(op="build")` gives this to each character that has a model. Characters accept `style`, `weapon` and `mood`; an enemy with nothing written fights with the hands. Civilians and friends without a weapon only get the everyday movements. A weapon found as an `item` of `kind` weapon goes to the hand.

| Keys | |
|---|---|
| left button, right shoulder of a pad | attack; again during the strike continues the combo. With a bow or crossbow: shoot |
| right button, left trigger | block, or aim |
| Q | heavy strike |
| Alt | dodge; running, it is a roll |
| C | crouch |
| Tab | next weapon, then free hands |
| G | throw the knife or spear |
| M | map |

The first time a weapon reaches the hand the screen says which button does what, and again in front of an enemy until the first strike. The menu (Esc) lists every key.

The small map turns with the camera: the player stays in the centre, what is ahead is up, an N runs along the edge, and a target out of range stays on the edge with a tip pointing at it. The large map (M) has north up. Unreal does not have these two yet.

`scripts/life.gd` is the state machine: `free`, `act`, `block`, `aim`, `stun`, `down`, `dead`.

- **A hit is geometry.** The path of the fist, foot or blade was measured in the animation. During the hit window it is swept against the feet, hip and head of the other body where they are at that moment: a duck goes under a hook, and a sweep only takes who is on the floor.
- **Block** stops most of the damage from the front and spends stamina; a block raised just before the hit is a parry and opens the attacker. No stamina: the guard breaks. An empty bar also stops heavy strikes.
- **Dodge and roll** have a short time in which nothing hits.
- **Combos**: each strike says which ones may follow and from when.
- **Arrow, bolt, knife, spear** (`life_shot.gd`) fly with gravity and drag, stay in what they hit, and stop at walls. The aim corrects the drop.
- **Enemies** come close, keep the distance of their weapon, take turns when they are many, block, dodge and flank. Archers look for a clear line and step back.
- **On the skeleton** (`life_touch.gd`): feet follow steps and slopes, the trunk aims up and down, the head looks at who is in front, and the arms can do one thing while the legs do another.
- People of the same side do not hit each other. Without a screen the fight is the same, because the numbers come from `data/motion/<id>.json`.

To use a person in another Godot game: `katana studio life game`, then a `CharacterBody3D` with `life.gd` as a child, `setup(body, id, model)`, and `tick()` in each physics step. The copies for distance beside the person go to `assets/<id>_lodN.glb`, and `setup` makes them swap by themselves (`scripts/far.gd`). `scripts/mover.gd` of a built game is the example.

## Data: a new strike, style or weapon

`data/motion/moves.json` and `data/motion/weapons.json` are the source. Yours go in `~/.katana/motion/moves.json` and `weapons.json`, or in `add`. A repeated name replaces, and `from` starts from an existing one.

```json
{"moves": [{"name": "elbow", "words": "cotovelada", "group": "punch", "style": "kick mix", "base": "guard", "time": 0.5,
  "keys": [[0.10, {"+pelvis.yaw": -8}],
           [0.18, {"reachR": [0.02, 0.10, 0.62], "elbowR": 80, "pelvis.yaw": 22}, "hit"],
           [0.36, {"+reachR": [0, 0, 0.04]}]],
  "hit": {"at": [0.15, 0.22], "part": "handR", "damage": 11, "level": "high", "push": 0.8, "stun": 0.3, "cancel": 0.28, "cost": 7, "next": ["low_kick"]}}]}
```

- `keys`: `[seconds, {control: value}, "hit"]`. Controls: `hip` (from the standing hip), `pelvis`, `chest`, `head` (yaw, pitch, roll in degrees), `foot`, `turn`, `knee`, `air` (1 = the leg obeys `kick`), `kick` (yaw, elevation, extension), `ankle`, `hand` (from the shoulder), `free` (1 = the hand obeys `reach`), `reach` (from the base of the neck; a key that writes `reach` sets `free` to 1 and one that writes `hand` sets it to 0, unless the key says otherwise), `floor` and `ground` (hand on the ground), `elbow`, `palm`, `grip`, `blade` (yaw, elevation), `armed`, `two`, `draw`, `string`, `arrow`, `true`, `anchor`, `loose`, `ammo`, `tip` (see Archery below), `go`, `limp` (1 = loose arms), `high` (height in metres of a fixed bar or rung held by that hand), `rise` (the body goes up in the world). Those with a side end in `L` or `R`. `+` adds to the base pose. What is not named stays.
- `side`: degrees that turn the whole movement (90 = to the left): the side rolls are the front roll with `side`.
- `base` is a pose of `poses`; without `end` the movement goes back to it.
- Other fields of a movement: `loop`, `keep` (the end does not go back), `fly` (both feet in the air, from and to), `event` (the moment of the touch or of the shot), `rest` (settles on the floor), `mirror` (the same for the other side), `set` (group that waits to be asked), `speed`.
- `hit`: `at` (window in seconds), `part` (`handL`, `handR`, `footL`, `footR`, `weapon`), `level` (`high`, `mid`, `low`), `cancel` (from when the next one may start), `next`.
- `styles`: `stance`, `walk`, `light`, `heavy`, `air`, `block`, `dodge` are names of movements.
- `weapons`: `kind` (`melee`, `shield`, `bow`, `crossbow`, `gun`), `hand`, `hands`, `tilt` (of the handle in the hand), `second` (metres to the other hand), `holster` (bone, place, direction of the tip), a movement for each action, `attacks`, `projectile` (`speed`, `gravity`, `drag`, `damage`, `spin`), `ammo`, `thick` and `thick2` (radius of the handle, metres), `string` (the nock in the frame of the weapon, at rest and at full draw), `rest` (where the arrow touches the bow), `bar` (-1 = both hands over a bar), for guns `rounds`, `rate` (seconds between shots, 0 = one for each press) and `pellets`, `model` (a `.glb` of yours in the frame of item 6 above).

**Firearms** use the states of the crossbow with rounds in the magazine: `kind: "gun"`. The person keeps aiming after a shot, reloads when it is empty and goes on shooting while the button is held if `rate` is given. There is no muzzle flash and no shell. The shapes (`src/studio/object/guns.c`) are generic, of no brand. `tools/movetest/fight.gd` checks each gun in a game without a screen: it hits, spends its rounds, stops when the trigger is let go and reloads. Nobody has played with one yet.

**Archery.** The bow obeys the arrow, not the forearm. Controls:

- `true` (1 = the bow obeys `arrow`), `arrow` (yaw and elevation of the arrow in the world, lean of the upper limb towards the hand of the string, degrees).
- `anchor` (1 = the bow hand goes where the full draw ends at the corner of the mouth), `draw` (0 = string at rest, 1 = at the mouth of this person), `string` (1 = the fingers are on the string).
- `ammo` (0 = no arrow, 1 = arrow in the hand or on the string, above 1 = metres flown + 1), `tip` (yaw and elevation, from the chest, of an arrow that is only in the fingers), `loose` (1 = the string left the fingers).

What a shot must satisfy, measured at full draw by `life check`:

| What | Limit |
|---|---|
| fingers to the string, whenever `string` is 1 | 12 mm |
| nock to its place beside the jaw, just under the corner of the mouth | 20 mm |
| lean of the bow | 15 degrees |
| arrow against where the face looks | 12 degrees (the neck turns about 72 from the chest; the eyes do the rest) |
| bend of the elbow of the bow arm | 25 degrees |
| forearm that draws against the arrow | 22 degrees |
| line of the shoulders against the arrow | 30 degrees |
| draw, of the length of the bow | at least 85% |

The gestures follow the usual teaching of archery: side to the target, arrow from the quiver on the back, nock, raise, draw with the back to the corner of the mouth, aim, open the fingers, and the bow arm stays on the target while the other hand goes back past the ear.

`<out>_held.glb` shows the same: the string moves by the morph target `draw` of the bow, the arrow has its own bone (`prop_arrow`, child of the bow) and disappears when it is not in use.

**Models of weapons** are made by code (`src/studio/object/shape.c`, `arms.c`) and finished once in `~/.katana/motion/weapons/`; delete that folder to have them made again. Bow, crossbow, arrow and bolt take the textures of wood, horn, leather and cord from the image network (`mat/`), when it is installed, and are remade when the string points change. The same shapes answer `StudioMake("espada")` ([make-object.md](make-object.md)).

## Skeleton: what a person must bring

- Names of katana (`pelvis`, `spine_1`, `spine_2`, `chest`, `clavicle_L`, `upper_arm_L`, `forearm_L`, `hand_L`, `neck_1`, `head`, `thigh_L`, `shin_L`, `foot_L`, `toes_L`, fingers `index_1_L`..), Unreal, Mixamo or VRM. Toes are required; fingers are optional, and without them the hand does not close.
- Metres, Y up, facing +Z, left at +X, standing on y = 0, legs straight, at most 400 bones. T pose or A pose.
- `extras.body` `{species, sex, age, height}` on the root is used for the variation; without it, 30 years.
- Bones that hang from other helper bones (sleeves and skirts of some VRM) do not follow the arm by themselves.
- The cape and the skirt of a person made here have their own bones (`cape_c_e`, `skirt_c_e`; [wardrobe.md](../body/wardrobe.md)). `motion/swing.c` runs them as a net of points with weight, air and
  inertia over each finished movement, keeps them outside the legs, the torso and the floor, closes the loop, and writes the result as ordinary joint rotations: any engine that plays the clip shows the swing.
- Hair (`hair_c_e`) does not use those capsules: it slides over samples of the real outer surface (one every 1.6 cm, skinned with the body, without the head, forearms and hands), at the thickness of the braid, also between two joints. A fur collar or a shoulder pad that rises with the arm pushes the braid instead of swallowing it. The part of a braid that lies on the clothes at rest stays with the chest when the head turns. Each point only feels cloth that faces the side it rests on: the inner face of a collar used to push the braid across the throat. No link turns more than 70 degrees away from its rest direction; the two at the root get 40 and 50, and more as the head turns.
- In a game project that baked swing is only the fallback, for people far away. Near the camera the cloth runs in real time (next section).

### Cape, skirt and long hair in real time

The same net of points runs in the three engines, after the animation of the frame and before it is drawn: `data/motion/godot/sway.gd`, `data/director/web/js/sway.js`, `data/director/unreal/Source/Katana/Rules/KSway.h`.
Chains: `cape_c_e` (from the chest), `skirt_c_e` (from the pelvis), `hair_c_e` (from the head; only hair that passes the chin has it). Any model whose bones have these names swings, also one not made here.

- Every step (120 a second, at most 4 per frame): weight, drag against the air (which is how running, stopping, turning, falling and wind get in), a pull towards the animated pose, distances along and across the net, no folding in half (`fold`), body, floor.
- Braids and long hair of a person that went through `studio life` slide over the clothes, not over capsules: `life.sway` in the file (and in `data/motion/<id>.json`) has samples of the real outer surface near the braid, one every 2.4 cm with up to 3 bones each, the thickness of the braid at each joint, and the quiver if there is one. The rules are those of the baked swing, with fewer steps: neck and head stop each joint and the middle of each link, no link leaves its cone, the lower part follows the chest when the head turns, any number of links. The cloth near each link is chosen once per frame and turned into a plane once per step. The two braids are not tied to each other. Numbers: `braid` in `rules.json` (`shape` at the root, `tail` at the tip, `calm` how fast it takes the speed of the head, `top`, `turns` rounds per step, `slide` friction on the cloth).
- For the cape, the skirt and hair without `life.sway`, the body is capsules on the head, trunk, arms and legs. Each point of the cloth stops at the capsule, or where it already was in the rest pose if that was closer, so cloth does not start inside it. No capsule joins the two shoulders: hair came to rest on it and stayed up. The skirt is kept outside the outline of both legs seen from above.
- In the baked clips a braid also stops at the neck and the head, each joint and the middle of each link, whatever the clothes push: in a fall the throat went through it faster than the cloth could carry it.
- The person moving more than `jump` metres in a frame carries the cloth along; a person seen again starts from the animation.
- Numbers are in `rules.json`, `sway`: `shape` is the pull to the animated pose (more = stiffer), `top` the speed limit of the cloth against the body, `wide` how far the columns may open, `calm` how fast neighbouring points take the same speed (less flutter), `fold` how far a chain may bend back on itself (0.7 of two links), `wind` the wind of each weather in m/s, `far` and `people` how far from the camera and for how many people it runs. `"on": false` leaves the baked swing.
- What is between two bones is skinned and not simulated, garments do not collide with each other, and the wind has no obstacles.

`tools/movetest/sway.mjs person.glb trace.json` stands, runs, stops, turns, falls and gets wind, and prints how far the hem goes and how deep it enters a capsule; `sway.gd` and `sway.cpp` compare the other two engines with that trace.

Measured on 2026-12-30 with a woman in a long dress, a cape and long hair, at 60 frames a second, on that one trace:

| | Cape | Skirt | Hair |
|---|---|---|---|
| Farthest the hem goes from the pose: standing | 11 cm | 7 cm | 4 cm |
| running at 5.2 m/s | 80 cm | 46 cm | 35 cm |
| stopping | 63 cm | 38 cm | 30 cm |
| at the end, seconds after the last wind and turn | 8 cm | 6 cm | 7 cm |
| Deepest point inside a capsule, whole trace | 6 mm | 0 | 11 mm |

Measured on 2027-01-02 with a woman with two braids, a fur collar and shoulder pads, all 175 animations played at 60 frames a second (`node tools/movetest/sway.mjs person-live.glb clips`), how far the braid goes into the clothes beyond what it does in the rest pose:

| | Baked swing | Real time, capsules | Real time, clothes |
|---|---|---|---|
| Points of the braid more than 5 mm inside the clothes | 1.3% | 47% | 0.55% |
| Deepest, in any movement | 80 mm | 113 mm | 72 mm (`flying_kick`, for an instant) |
| Deepest inside the neck and head capsules | 38 mm | 108 mm | 19 mm |

On the trace of that person C++ and Godot stay within 0.5 mm of the JavaScript, and one person costs 1.7 ms a frame in Godot, 1.3 in JavaScript and 0.08 in C++.

The C++ stays within 0.01 mm of the JavaScript, and Godot, in 32 bits, within 1 mm. One person costs about 2.3 ms a frame in Godot, 1.7 in JavaScript and 0.06 in C++ on this laptop, with the processor hot, which is why `people` is 4.
The capsules are the body, not the clothes: hair without `life.sway` can still pass through a cape that lifts, and a cape through a skirt. Seen in the Godot frames: a lock at the front showed through the dress over the chest after a turn and a fall. In the Unreal project only the rules were compiled and compared; the engine never ran them.

A generator of people only has to keep these names and the rest pose. Extra bones are kept still relative to their parent.

## FiveM

Movements of your own need a `.ycd` file. **katana does not write it**: there is no real `.ycd` on this machine to read back and compare, and a file that nobody can check would be a guess. What the resource does (`data/director/fivem/client.lua`):

- people of the story use the walk and the fight of the game itself;
- `weapon` becomes the nearest weapon of the game: machete, knife, hatchet, bat, pool cue for a staff. Bow, crossbow, spear and shield do not exist there: those people fight with the hands;
- who speaks makes a gesture of the game, by name, only if the dictionary exists.

The names were written from memory and never tried on a real server; the test uses a stand-in for the game.

## Animations on this machine and worth downloading

| Pack | Licence | Where |
|---|---|---|
| Universal Animation Library 1 and 2 (Quaternius), `UAL1.glb`, `UAL2.glb`, 7.6 and 8.1 MB, 65 bones with Unreal names | CC0 1.0, text beside the files | already here, outside the repository. Install with `studio life library` |
| VRM sample (pixiv, `VRM1_Constraint_Twist_Sample`) | the file itself allows use, change and redistribution, credit not needed | a person, no animation; used to test the VRM names |

Nothing was downloaded and nothing of these is in the repository. To decide (sizes and terms from memory, **to be confirmed on the page of each one**):

| Pack | Licence, as remembered | Why |
|---|---|---|
| Universal Animation Library, complete versions | CC0; the complete pack is paid | more gaits, and turns, starts and stops |
| Mixamo | free with an account, use in games allowed, the raw files may not be passed on | the widest choice of fights; each user would have to download it |
| CMU Motion Capture Database | free to use, also in products; the data itself may not be resold | real people, some martial arts; needs cleaning |
| 100STYLE | CC BY 4.0 | walks in 100 moods and ages |
| LAFAN1 | CC BY-NC-ND: **not for a game that is sold** | listed only so that it is not taken by mistake |

A `.glb` with animations and one of the four skeleton names can be installed as it is. `.fbx` and `.bvh` have to become `.glb` first.

## Limits

- Poses were judged by eye, by the assistant, on sheets and on films of the game. No athlete, fencer or capoeirista looked at them, and no person has played the fight yet.
- The stirrup of the crossbow enters the floor a little while it is spanned.
- No grappling and no fight on the ground. A thing of a movement is an animation, not physics: the ball flies the same way every time, and the motorcycle is not one the player drives.
- `life check` is clean (335 movements) on the three dressed bodies used as the reference: a woman with braids, a man and a modern figure in armour. On the grey figure of `human_rig` 4 remain, all at the full draw of the bow: its arms are long for its height, the arrow does not fill them, and the elbow of the bow arm stays bent 75 degrees with the hand 13 to 15 mm off the string. A longer bow and arrow for that body would be the cure; the draw is not scaled yet.
- Palm skin up to 15 mm inside a handle passes the check: it is the flesh pressed by the grip, and closer hands looked worse.
- `pole_sweep` turns about 130 degrees, not a full circle: a wider one opens the second hand or makes it jump. `heavy_swing` passes the front with the head of the weapon raised, not level.
- `surrender_kneel` ends with the hands beside the head, 5 to 10 cm from it, not clasped behind.
- Hands on the weapon are right in the poses. In the blend between two movements the second hand may leave the handle for some frames.
- Cloth and hair do not react to these movements here.
- `rules.json`, `hit`: `firm` is how long after a blow the player cannot be stopped again, `apart` the pause between two attackers of the same side.
- A person with a sword and a shield uses them together, not the sword alone.

## Tests

- `katana studio life check person.glb`: every movement against what a body does, in text: floor, knee, elbow, shoulder, hip, sudden jumps, seams, the second hand on its place, skin inside the handle, fingers open. `bash tools/tooltest/studio_moves.sh ./katana` does the same and fails on anything new.
- `movetest board person.glb out.png 9 0.5 shot header ..` draws a sheet to look at; `movetest hands person.glb out.png squat@1 ..` draws both hands close.
- `sh tools/tooltest/studio_motion.sh ./katana`: the tool and the commands, and the game when Godot is there.
- `sh tools/movetest/build.sh <out>`: the same commands in a small program that compiles in seconds.
- `movetest gait person.glb [walk run ..]` prints the angles of knee, thigh and foot over the cycle beside human ones; `movetest sheet person.glb walk out.png [weapon]` draws 12 frames from the side and the front.
- `movetest arms person.glb` lists every movement whose elbow, shoulder or arm speed goes past what a person does; `movetest floor` the ones that go through the floor; `movetest check` the full check in text (hands on the handle, jumps, seams); with names it prints every number of those movements and where the weapon points around the strike. `movetest trace person.glb move [L|R]` prints one arm frame by frame. `movetest where person.glb move [n]` prints where each hand is, in the numbers of `handL` and `handR`.
- `movetest elbows person.glb [moves]`: how often the elbow points into the body, by side (limit: 35% of the frames), and the longest time it stays in front of the chest while the hand is beside or above the shoulder (limit: 0.13 s). `movetest range person.glb [moves]`: how much the clavicle, upper arm, elbow, forearm roll, wrist and fingers turn; it fails when a loose hand travels and the elbow (10 degrees), the wrist (6) or the fingers (2) stay still, or the clavicle does their work. `MT_EACH=1` prints every movement. `life check` includes both. `MT_YAW=0,180,90 movetest views ..` draws front, back and side.
- `movetest limbs person.glb`: length of every bone in every frame, bend of the wrist and depth of arm and hand in the clothes, in text. A flat hand that carries the body bends up to 90 degrees and is listed too.
- `movetest volume person.glb [moves]`: thickness of the arm (root of the area of the section) in the middle of the upper arm, at the elbow, in the forearm and at the wrist, in every third frame, against the rest pose, and how far the tip of the elbow leaves the plane in which it bends. `MT_PLAIN=1` measures the same body without the helper bones.
- `MT_PROPS=tools/movetest/props.json movetest touch person.glb [moves]`: how deep the skin of the hands goes into the object of the scene, into the other hand and into the head. The limit is 6 mm (`MT_TOUCH`). Without `MT_PROPS` the objects are not measured.
- `movetest scene person.glb`: the path of the body and its joints, one line of JSON per movement. `tools/movetest/props.json` has simple objects (wall, ball, net, motorcycle, chair) for the movements that need one; `MT_PROPS=<that file> movetest views person.glb out.png 9 170 vault wave@0.2-1.0 ..` draws them with the body from the side, the front and three quarters, without perspective. The objects are only for looking: they do not go into the `.glb` of the person.
- `movetest face person.glb bow_aim@0.5 bow_release@0.1 ..`: the hand of the string against the face, in text: where each knuckle is from the chin, where the arrow points, and how many points of the hand and forearm are inside the head or the neck.
- `movetest look person.glb out.png moves...` draws any movements, eight frames each, from the side and three quarters, with the weapon in the hand. Look at it after changing a movement: the numbers do not see a bent knee in someone who only stands.
- `tools/movetest/walk.gd`: presses the keys in a built game and measures the bones in the world: time on the floor of each foot, sliding and pace; with a folder and a screen it takes pictures.
- `tools/movetest/rolls.gd`: an empty floor, in text: a roll to the left goes as far as one to the right (2.6 m), also on a ramp, and walking up a ramp or a step keeps its pace. Somebody standing in the way stops the roll; `falls.gd` therefore takes the other people out before it measures.
- `tools/movetest/fight.gd`: the rules of the fight in an empty arena (86 checks with an adult that has every weapon). `tools/movetest/hands.gd`: every key of the player, pressed one by one.
