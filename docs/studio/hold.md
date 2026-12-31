# What a person carries, and what a request loses

"Um cavaleiro medieval com o elmo debaixo do braço" used to put the helmet on the head without a word. Two rules now hold for every tool that creates something:

1. it makes the detail, or
2. its answer has one line `NOT DONE (tell the user): ...` for each detail it did not make, with the call that would make it when there is one. The model repeats these lines to the user.

## Carrying things

`StudioCharacter` reads it in `description` (or in `hold`), `StudioWear` in `request`:

    StudioCharacter(description="cavaleiro medieval de armadura, com o elmo debaixo do braco esquerdo e a espada na mao direita")
    StudioWear(on="people/ana/ana.glb", request="escudo nas costas")
    StudioCharacter(description="professora de oculos", hold="objects/livro/livro.glb debaixo do braco")

| place | words | what happens |
| --- | --- | --- |
| under the arm | debaixo do braço, sob o braço, under the arm | against the ribs, over the clothes; the arm goes around it and the fingers close on it |
| hand | na mão (direita, esquerda), segurando, empunhando, holding | in the palm; weapons by the grip, a pole upright with its lower end near the ground, a shield in front of the forearm |
| both hands | com as duas mãos, big things | in front of the belly |
| waist, back, shoulder, head | na cintura, nas costas, no ombro, na cabeça | rests on the clothes |

Where the thing comes from, in this order: a `.glb` named in the request; a weapon of `studio life weapon`; a piece of the wardrobe that goes on the head (helmet, hat, crown), made in the size of this person and empty inside; `objects/<name>/<name>.glb`, where StudioMake leaves things. Anything else is a `NOT DONE` line that says to call StudioMake first. `hold=false` leaves out weapons that are only mentioned ("guerreiro com espada"); what has a place stays.

The thing becomes part of the person's mesh, fixed to one bone. The arm that holds it keeps one pose relative to the chest in every animation (idle, walk, run); it is written in the file, in `extras.hold`. StudioMotion puts the same pose back in the movements it makes, so a knight fights with the helmet still under the arm; a weapon in the hand is removed when the movements bring their own weapon. The answer measures it: how far the hand is from the thing and how deep the arm enters what is around it.

Known gap: the sheet of views (`<name>_sheet.png`) is drawn in the rest pose, arms open, so there the thing under the arm seems to float beside the hip. In idle, walk and run the arm is around it. The sheet should be drawn in idle when something is held.

Limits: soft clothes and pieces of armor can only be worn, not carried. A long thing over the shoulder is not made. The pose is searched by code, not captured.

## What was being lost

Common requests in Portuguese, read against what the tools did before. "Now" is what the answer brings today.

| request | before | now |
| --- | --- | --- |
| elmo, capacete, chapéu debaixo do braço ou na mão | put on the head | made |
| espada, escudo, lança, arco, pistola na mão, cintura, costas | ignored | made |
| livro, tocha, xícara, mochila, bainha, coldre, cesta | ignored | made when there is a file; else `NOT DONE` with the StudioMake call |
| papagaio no ombro, gato no colo | ignored | made when there is a file; else `NOT DONE` |
| óculos, máscara, tapa-olho | ignored | `NOT DONE`, with the way (StudioMake, then StudioWear) |
| tatuagem, cicatriz, sangue, molhado | ignored | `NOT DONE` |
| brinco, colar, relógio, laço, gravata, bolso, zíper | ignored | `NOT DONE` |
| sentado, braços cruzados, mão na cintura, ajoelhado | ignored | `NOT DONE`; StudioMotion for movements |
| montado a cavalo, cachorro ao lado, num trono, na chuva | ignored | `NOT DONE` |
| asas, chifres, perna de pau | ignored | `NOT DONE` |
| "espada dourada com rubis" | the plain sword | the plain sword, and `NOT DONE` for the rest |
| any other word nobody knows | ignored | listed as not understood |
| StudioVehicle: teto solar, aerofólio, número na porta | "not understood" in passing | the same `NOT DONE` line |
| StudioWorld, StudioCity, StudioEra, StudioMaterial, StudioSound, StudioPhysics: a field that does not exist | ignored | `NOT DONE`, with the name of the field |
| StudioMotion: a movement nobody knows inside `request` | ignored | `NOT DONE`, with the words |
| GameProject: any of the above in a character, vehicle or place | cut from the summary | in the line of that thing |

## Checking

`tools/holdtest/main.c` reads phrases and prints what is held, where, and which words are left (text only, under a second). `tools/holdtest/pose.c` puts things on a finished person and prints the measures.
