# Any object from one sentence (`studio make-object`)

One request, in Portuguese or English, becomes a finished object and, when asked, a FiveM resource. No other tool and no outside program take part. Module `studio_make`, tool `StudioMake`.

```
StudioMake(request="faça um taco de beisebol e exporte para o FiveM")
katana studio make-object "faça um taco de beisebol e exporte para o FiveM"
katana studio make-object "cadeira vermelha de madeira" --fivem
katana studio make-object "lustre de cristal" --size 80cm --look "crystal chandelier with brass arms"
katana studio make-object "capacete" --photo helmet.jpg
katana studio make-object "taco azul" --plan        # what was understood, nothing is made
```

## The steps

| Step | Behind it | When |
|---|---|---|
| shape by code | `src/studio/object/shape.c` | baseball bat, wooden crate, barrel, steel drum, and weapons (sword, katana, machete, knife, axe, spear, staff, shield, bow, crossbow, arrow, bolt), and things to use (`gear.c`: motorcycle, bicycle, skateboard, football, volleyball, basketball, punching bag, weight bench, pull up bar, treadmill, skipping rope, volleyball net, goal), when every word of the request is something the code can do (color, metal or wood, old, grip tape) |
| picture | `katana render generate --engine flux`, plain background, cut out here | everything else, or any request with a detail the code does not know ("com pregos") |
| 3D | `katana trellis generate --mode 512` ([trellis.md](../trellis.md)) | after a picture or a photo |
| finish | `katana studio finish` ([finish.md](finish.md)) | always: real size, clean mesh, baked textures, copies, collision, picture. After a picture, its colors and drawing go back on the object (`--photo`) |
| photo | `katana studio-tech photo` ([techniques.md](techniques.md)) | always, when the module `studio_tech` is on: `<name>_photo.png`, path traced in a studio |
| FiveM | `katana studio ship` ([fivem.md](fivem.md)) | with `fivem=true`, or "FiveM" in the request |

- **One at a time.** Each step is its own process, so only one model is in memory. For the picture and 3D steps the tool first releases the graphics card of the language model and takes it back at the end.
- **It goes on from where it stopped.** What each step makes stays in `<folder>/work`. The same request again uses what is there: the picture, each finished part of the 3D (`trellis --resume`), the finish. A different request with the same name gets a new folder (`_2`).
- **Progress** is one short line per step, and about one per minute in the 3D step. Complete logs: `<folder>/work/*.log`.
- **A picture is checked** before the long step: plain background, one object, not cut by the edge. Up to 4 are drawn. A photo with a busy background goes through the image model, which takes the object out of it; that object is a redrawing, not the pixels of the photo.

## Figures that move

A standing figure (a person, armor, orc, demon, robot...; or any request with `--rig`) is drawn from the front with the arms away from the body, made by TRELLIS.2, finished, and then gets our skeleton (`katana body rig`) and movements (`studio life`): `<name>_rig.glb` and `<name>_live.glb`. The height is `--size` (1.8 m if not given). Unless the head is covered (helmet, mask, robot), the face is then made on its own: a close portrait drawn from the head of the reference, its own TRELLIS.2 model and finish, and `katana body head` puts it on the figure (about 7 minutes more; `<name>_head.glb`). Fingers have their own bones; the copies for distance have no skeleton.

<<<<<<< HEAD
The figure is made in parts. The drawing (or the photo, showing the whole person) is redrawn twice: the head with all its hair and beard alone (long hair stays part of the head and gets a chain of bones on each side that `studio life` swings; the rest of the head moves as one block), and the body with the arms wide open (45 degrees), hair tied back and no weapons, so that sleeves and tunic do not grow together. The two are made in 3D and joined (`body head`). The skeleton step replaces skin colored hands by the hands of our own body (`body rig`); hands of another color (gloves, metal, monster) stay. The drawings ask for flat light, and network pieces get a floor of roughness. Covered heads (helmet, mask, robot) are not separated. A figure with weapons or a warrior gets the whole combat set; the sword, dagger and axe it uses are made once by the 3D network, fitted to the grip (`body weapon`) and kept in the library. The fit gives each slice of the weapon the measures of the code model; a wide head on a handle (axe) is instead moved to the height of the template head and scaled as one piece, so its outline is kept and the handle stays straight. The blade above a guard is also scaled as one piece, and the metal of these weapons is set to half so that a blade does not render black. Bows and arrows are modelled by code. When the request names a quiver, a bow, arrows or an archer, a quiver full of arrows is also made by the 3D network, once, and kept in `~/.katana/motion/gear/quiver.glb`; it is a separate piece (`gear/quiver.glb` beside the figure) that `studio life --quiver` fixes to the chest bone ([motion.md](motion.md), Quiver).
=======
The figure is made in parts. The drawing (or the photo, showing the whole person) is redrawn twice: the head with all its hair and beard, on a short bust that ends at the collarbones and goes inside the clothes (a drawing that goes lower is deleted and drawn again, at most 3 times; long hair stays part of the head and gets a chain of bones on each side that `studio life` swings; the rest of the head moves as one block), and the body with the arms wide open (45 degrees), hair tied back and no weapons, so that sleeves and tunic do not grow together. The two are made in 3D and joined (`body head`). The skeleton step replaces skin colored hands by the hands of our own body (`body rig`); hands of another color (gloves, metal, monster) stay. The drawings ask for flat light, and network pieces get a floor of roughness. Covered heads (helmet, mask, robot) are not separated. A figure with weapons or a warrior gets the whole combat set; the sword, dagger and axe it uses are made once by the 3D network, fitted to the grip (`body weapon`) and kept in the library. Bows and arrows are modelled by code; quivers are not made yet.
>>>>>>> worktree-agent-a9e693344bee326a0

## Words

`src/studio/object/words.c` holds about 170 objects with their class and real size, colors, materials and sizes in the text ("80 cm", "5 metros de altura"). The real size of an object that is not there is asked for (`size`), never guessed. Words it does not know go to the image model as they are; `look` (English) replaces the whole description.
A car or a pickup is forwarded to `StudioVehicle`. A bus or a truck, and a motorcycle or bicycle for FiveM or with a detail of its own, goes through the picture; if its wheels can be separated it is tried as a vehicle, otherwise it is an object and the answer says so. A person is `StudioCharacter`, a building `StudioWorld`.

A thing to use also gets `<name>_rig.glb`: one bone per moving part and, in `extras.gear.sockets`, where hands, feet and seat go. The rope, the net and the goal are thin threads and skip the finish. The movements of a person that use these things bring them animated ([motion.md](motion.md), Things).

## What cannot be done is said

A request can ask for something this tool does not make. The object is made without it, and the answer has one line for each, `NOT DONE (tell the user): ...`: parts that move, sound, behaviour (shoots, explodes, works), light of its own, readable text or a logo, and more than one object. `--plan` shows the same lines before anything is made. When the finish closed openings of the object, that is said too. A detail that was only described to the image model is listed as `not certain`: nothing checks that it is in the picture.

## Limits

- A weapon (bat, knife, pistol) enters the game as an object, not as a weapon in the hand: that needs weapon data and animations that katana does not write.
- The 3D step was only run in the 512 mode. Thin open work is filled in by the finish: a cane seat becomes a solid panel with the weave in the normal map, and a filigree crown loses most of its openings.
- The 3D network can invent a part. A white sneaker came back with a thick ragged platform under its sole; the outlines still matched 89%, so the finish only says that the shape differs. Another `seed` gives another shape.
- The collision is a few convex solids, coarser than the object: the space between the legs of a chair is partly blocked.
- The resource was checked by reading its files back, not in a running game.
- One object per request; "two bats" makes one.

## Code and checks

`words.c` (the request), `shape.c` (objects by code), `cmd.c` (the steps), `tool.c`, module `src/modules/studio_make.c`. `tools/tooltest/studio_make.sh ./katana` checks the words, the errors, and the bat from the sentence to the installed resource, without any model.
