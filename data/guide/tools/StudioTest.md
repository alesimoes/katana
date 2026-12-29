---
for: play and check a game folder by machine
ask: "testa o jogo", "vê se dá para terminar"
acts: testa|testar|joga|jogar|play+jogo|game
group: games
---
When: after changing a game made by Studio or StudioMechanics, or a Godot, Unreal or browser project of the user.
Not: a game project tests itself: GameProject with op test.
Not: a StudioMechanics project of kind caves or puzzle: it is refused; in the terminal, `katana game check FOLDER`.
>> StudioTest {"folder": "vault"}
Back: each level, whether it can be won, errors, and a picture when the engine gives one.
Time: seconds to minutes.
Error: fix what the text names; for a game of Studio it repairs what it can by itself.
Limit: it runs the code that is in the folder. It does not judge if the game is fun. An engine that is not installed is said and not tested.
