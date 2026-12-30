---
for: see one animation of a .glb as a picture, or put only idle, walk and run on a person
ask: "mostra a animação de correr"
acts: mostra|mostre|show+animacao|animation
group: people
---
When: check a movement by eye, frame by frame.
Not: other movements are made by StudioMotion.
>> StudioAnimation {"op": "show", "file": "fx/window.glb", "animation": "die", "out": "die.png"}
> StudioAnimation {"op": "add", "file": "art/hero.glb", "out": "parts"}
- `animation`: its name in the file; a wrong one is answered with the names.
- `out`: a .png for show, a folder for add.
Back: 8 frames in one picture and what moves.
Time: seconds.
Error: "no such animation" lists the ones the file has.
Limit: add works on people only.
