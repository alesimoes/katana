---
name: game-project
when: Create or continue a game in a real or invented city, or in the Middle Ages, with characters, cars, story and missions, step by step with the user
needs: folder
args: folder
---
steps:
1. New game in a real city: GameProject(op="new", city="CITY, STATE", language=LANGUAGE OF THE USER). Medieval game: GameProject(op="new", era="medieval", title=TITLE, language=LANGUAGE OF THE USER), no question comes. If the user named an engine, add target="godot", "web" (browser) or "unreal"; without a word about it, leave target out. Existing game: GameProject(op="show", folder="$folder") => a `question` or a `next:` line
2. If the answer has a question for the user, ask it and stop; then GameProject(op="continue", area=ANSWER) => "working, step ..."
3. While the answer begins with "working", tell the user the progress in one short line and call GameProject(op="continue") again => "project build: ok"
4. The medieval game already has one whole mission: when the user asked for no story of his own, it is finished, add nothing before he answers. Tell the user how to open the game, say which things are still stand-ins, and ask what the story is => the user told who the hero is, what he wants and who is in the way
5. GameThing for each person, car and place the user mentioned, with look (age, body, hair, clothes); role="player" on the hero, by id if there is one => no error
6. GameMission, one call per mission, 3 to 6 steps, with talk between the action; GameChapter before it when time passes => nothing under "still open"
7. GameProject(op="continue") as in step 3, then ask what comes next and go back to step 5 => the user chose
done: GameProject continue ends with "project build: ok"
report: how to open and play it, what is still a stand-in, what the automatic player finished; fun and looks are for the user to judge
fail: do only what the `next:` line says. Never write the map, the models or the game files by hand; never edit the folders game, godot, web and unreal, except extra.gd, js/extra.js and KatanaExtra.cpp
