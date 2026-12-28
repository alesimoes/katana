---
name: studio
when: Make or change a complete game with levels, 3D parts and automatic playtest from a description
needs: folder
args: folder
---
steps:
1. Call Studio(op="catalog") once => the vocabulary of game.json is known
2. Choose an original theme and title, the kind, 3 to 6 things and the win => every thing has a role from the catalog
3. Call Studio(op="make", folder="$folder", game={...}) with only what differs from the defaults => the last lines say ok or give the next action
4. Do the action in the `next:` line and call make again with only the keys that change => studio make: ok
5. Improve one thing at a time: looks (people with StudioCharacter, other realistic models with StudioGenerate or StudioModel; simple shapes are only placeholders), materials, sound, levels, difficulty; write extra.js only for a rule the catalog lacks => studio make: ok each time
6. Send the picture and say how to open and play => the user has seen the picture
done: Studio make ends with "studio make: ok"
report: how to open and play it, what the automatic player checked, and that fun and looks are for the user to judge
fail: read the `next:` line; after a compacted conversation call Studio(op="status", folder="$folder")
