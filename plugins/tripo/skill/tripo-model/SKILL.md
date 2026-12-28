---
name: tripo-model
when: Get a 3D model from a text or a photo with the paid Tripo service
needs: tripo
args: name
---
steps:
1. Tell the user what will be sent out and that it costs credits => the user knows before the question appears
2. Write a prompt for one object: shape, parts, material, style, pose => it names no scene and no background
3. If there is a picture, look at it: with a real person in it, do not send it; run `katana studio import style <photo> -o style.json`, fix the words, `katana studio import character style.json`, and use its text => only text goes out
4. Create it with tripo__text_to_model or tripo__image_to_model, out="$name.glb" => you have a task id
5. Call tripo__task(id) until it says the model was saved => the GLB file exists
6. Look at the preview, and at blender__info and blender__photo if you have them => it is the object asked for
7. For a game, run `katana studio import person` or `vehicle` or `model` on it; otherwise fix size, position and direction with blender__convert => no defect is reported
done: $name.glb is saved, looked at, and has the right size in metres
report: the path, the credits charged, the triangles and what is imperfect
fail: say what failed and whether credits were charged; never create again without the user's yes
