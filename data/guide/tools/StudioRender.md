---
for: see a .glb: picture with several views, turntable, one animation, or a 3D page
ask: "mostra como ficou", "quero girar o modelo"
acts: mostra|mostre|ver|veja|gira|girar|show|view+glb|3d
group: look
---
When: an answer brought no picture, or the user wants to see a file.
Not: an image from words (concept art, a poster) is Render.
>> StudioRender {"file": "parts/bat.glb", "out": "bat.png"}
>> StudioRender {"file": "parts/bat.glb", "kind": "page", "out": "bat.html"}
> StudioRender {"file": "places/shop.glb", "views": [{"eye": [0, 1.6, 0], "at": [3, 1.4, 2], "fov": 70}], "tile": 1024, "out": "inside.png"}
- `kind`: sheet (default, six views), turntable, animation, page (.html to turn with the mouse).
- `views`: front, left, back, right, top, bottom, three_quarter, back_three_quarter, [yaw, pitch], or a free camera as above.
- `focus`: a bone or part to frame, like head.
- `mode`: clay for the shape, wire, uv, faces for surfaces inside out.
Back: the picture and one line: size, triangles, warnings.
Time: a second or two; inside a lit room much longer.
Error: a file that cannot be read is said; make it first.
Limit: a preview with one fixed light; `quality` final answers `not available`.
