---
name: game-new
when: Start a new game: browser, or an engine with a plugin (Godot, Unreal)
needs: name
args: name
---
steps:
1. Write the design: one paragraph and 3 to 6 mechanics, the smallest first => a test can check each mechanic
2. Run `katana game new $name` (other engines: add --engine NAME, see `katana game engines`) => the files are listed
3. Run `katana game check $name` on the untouched skeleton => the last line says game check: ok
4. Write the first mechanic: rule and test first, then the drawing => game check: ok
5. Write the other mechanics one at a time, checking after each => game check: ok each time
6. Add art and sound after every mechanic works => game check: ok
7. Run the last check and send the screenshot to the user => the user has seen the picture
done: `katana game check $name` passes with every mechanic of the design in the game
report: how to open and play it, the controls, what was checked, and that fun and looks are for the user to judge
fail: fix the first error the check prints, run the check again, and do not start another mechanic before it passes
