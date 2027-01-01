---
for: a realistic person from a description, dressed, with hair, skeleton and idle, walk, run
ask: "cavaleiro com o elmo debaixo do braço", "um homem forte de 45 anos de terno", "uma moça ruiva de camiseta e jeans no FiveM"
words: homem mulher pessoa personagem menino menina moca rapaz garoto garota idoso idosa npc ped guerreiro guerreira cavaleiro soldado policial man woman person character boy girl knight warrior soldier
group: people
---
When: a person for a game, a picture or FiveM.
Not: how a person moves and fights comes after, with StudioMotion.
Not: tech armor, orc, demon, robot or monster: StudioMake with rig=true (recipe figure).
Not: a person file of the user is StudioModel with kind person, or `model` here.
> StudioCharacter {"description": "a smiling 45-year-old man with short black hair, in a green plaid shirt and jeans", "out": "people/joao"}
> StudioCharacter {"description": "mulher alta de cabelo ruivo, camiseta branca e jeans", "out": "people/ana", "fivem": true, "kind": "both"}
- `description`: sex, age, build, hair, clothes and their colors, expression, in Portuguese or English.
- `hold`: what the person carries and where; `description` also understands it: "com o elmo debaixo do braço e a espada na mão direita". Places: under the arm, hand, both hands, waist, back, shoulder. A thing that is not a weapon or a hat comes from a file: StudioMake first, then hold="objects/livro/livro.glb na mão direita".
- `role`: main (default, close), medium, distant (a crowd).
- `fivem`, `kind`: the resource: ped (the person), clothes (for the online person) or both.
- `op`, `photo`: op style measures only the colors of hair and clothes of a photo; never the face.
Back: <name>.glb with skeleton and three animations, copies, a portrait with hair and a sheet of views.
Answer: repeat to the user every line `NOT DONE`: it is a detail of the request that was not made. If the line gives a call that makes it, offer it or do it.
Time: about 2 minutes and more, one at a time; the portrait uses the graphics card.
Error: `not available` means that Blender with MPFB or the module body is missing: tell the user; nothing here replaces it, but `model` accepts a character file.
Limit: it makes a type of person, not the likeness of a real one. Clothes are those of its catalog.
