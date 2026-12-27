---
name: blender-model
when: Create or change a 3D model, character or prop as a GLB with Blender
needs: blender
args: name
---
steps:
1. Read conventions.md in this skill's folder => you know the axes, the units and the export call
2. List the parts, their sizes in metres and their colours => every part of the request is in the list
3. Write make_$name.py with one function per part => the file ends by exporting the GLB
4. Run it with blender__run(script="make_$name.py") => the job finished without an error
5. Check blender__info(file="$name.glb") => the size in metres is right and there is no warning
6. Look at blender__photo(file="$name.glb") => name three things that are wrong or missing
7. Correct the script and run it again => a new photo shows each correction
done: $name.glb exists, info gives no warning and the last photo matches the request
report: the path of the GLB, its size in metres, its triangles, the photo path and what is still imperfect
fail: read the error line, change only that part of the script and run again; after three failures tell the user
