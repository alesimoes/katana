---
name: blender-model
when: Create or change a 3D model, character or prop as a GLB with Blender
needs: blender
args: name
---
steps:
1. For a person use blender__human(out="$name.glb", ...) and go to step 6 => no script is written for a person
2. Read conventions.md in this skill's folder => you know the axes, the units and the export call
3. List the parts, their sizes in metres and their colours => every part of the request is in the list
4. Write make_$name.py with one function per part => the file ends by exporting the GLB
5. Run it with blender__run(script="make_$name.py") => the job finished without an error
6. Check blender__info(file="$name.glb") => the size in metres is right and there is no warning
7. Look at blender__photo(file="$name.glb") => name three things that are wrong or missing
8. Correct the script and run it again => a new photo shows each correction
done: $name.glb exists, info gives no warning and the last photo matches the request
report: the path of the GLB, its size in metres, its triangles, the photo path and what is still imperfect
fail: read the error line, change only that part of the script and run again; after three failures tell the user
