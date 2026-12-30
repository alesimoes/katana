---
for: other hair for a character that exists
ask: "troca o cabelo dela para cacheado longo"
acts: troca|troque|muda|mude|change+cabelo|hair
group: people
---
When: the user wants other hair on a finished person.
Not: a new person already comes with hair: StudioCharacter.
> StudioHair {"file": "people/ana/ana.glb", "style": "long curly", "color": "red", "out": "people/ana/hair.kgroom"}
- `out`: must end in .kgroom.
- `style`: length, shape and curl in words.
Back: the .kgroom file and a portrait beside it.
Time: a minute or more; it draws on the graphics card.
Error: "no head was found": the file is not a person.
Limit: a .kgroom is read by katana, not by game engines.
