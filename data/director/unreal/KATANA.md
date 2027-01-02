# @@TITLE@@ (Unreal Engine 5)

Made by the game project one folder up. The story, the people and the places change there (`design/`), never here: building again writes these files again.

- `Source/Katana/Rules/`: the whole game in plain C++, without the engine: movement, fights, shots, vehicles, missions. The same rules and numbers as the Godot and web versions.
- `Source/Katana/KatanaWorld.cpp`: what shows it in the engine: models, animations, camera, light, keys, texts.
- `Source/Katana/Rules/KSway.h`: cape, long skirt and long hair swinging; numbers and wind in `Content/Katana/data/rules.json`, `sway`.
- `Source/Katana/Rules/KFar.h`: which lighter copy (`Import/<id>_lodN.glb`) shows at each distance; numbers in `Content/Katana/data/rules.json`, `far`.
- `Source/Katana/KatanaExtra.cpp`: yours. Rules only of this game; building again keeps it. `Config/*.ini` are kept too.
- `Content/Katana/data/`: the game as data. `Import/`: the models in .glb. `Content/Katana/data/assets.json`: where the import put each one.

Order, the first time: open `Katana.uproject` (it asks to compile), Tools > Execute Python Script > `Content/Python/katana_import.py`, Play.
From a terminal: `katana game check .` (plays the story without the engine, then compiles), `katana game script . Content/Python/katana_import.py --editor`, `katana game run .`.
After building the game again, run the import again: only what changed is imported.
