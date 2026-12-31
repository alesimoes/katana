"""Brings the models of the game (Import/*.glb) into the project and writes where each one is, for the game to find them.

Run it once, and again whenever the game is built again: Tools > Execute Python Script, or
  katana game script <this project> Content/Python/katana_import.py --editor
Only what changed is imported again. At the end it measures what the engine made of each file and stops with an error when the size or the
movements are not the ones of the game."""
import glob
import hashlib
import json
import os
import struct

import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE = os.path.join(ROOT, "Import")
DATA = os.path.join(ROOT, "Content", "Katana", "data")
LIST = os.path.join(DATA, "assets.json")


def read_glb(path):
    with open(path, "rb") as f:
        head = f.read(20)
        return json.loads(f.read(struct.unpack_from("<I", head, 12)[0]))


def digest(path):
    h = hashlib.sha1()
    with open(path, "rb") as f:
        for part in iter(lambda: f.read(1 << 20), b""):
            h.update(part)
    return h.hexdigest()


def pipeline(person):
    """One static mesh for a whole place, car or weapon, with every piece where the file puts it; a person stays a skeletal mesh."""
    p = unreal.InterchangeGenericAssetsPipeline()
    if not person:
        p.get_editor_property("mesh_pipeline").set_editor_property("combine_static_meshes", True)
    return p


def bring(path, folder, person):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    options = unreal.InterchangePipelineStackOverride()
    options.add_pipeline(pipeline(person))
    task.set_editor_property("options", options)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def main():
    game = json.load(open(os.path.join(DATA, "game.json"), encoding="utf-8"))
    known = json.load(open(LIST, encoding="utf-8")) if os.path.exists(LIST) else {}
    out, bad = {}, []
    files = sorted(glob.glob(os.path.join(SOURCE, "**", "*.glb"), recursive=True))
    for path in files:
        name = os.path.relpath(path, SOURCE).replace(os.sep, "/")[:-4]
        folder, mark = "/Game/Katana/Models/" + name, digest(path)
        person = bool(read_glb(path).get("skins"))
        if known.get(name, {}).get("from") != mark or not unreal.EditorAssetLibrary.does_directory_exist(folder):
            bring(path, folder, person)
        entry, clips = {"from": mark}, {}
        for asset in unreal.EditorAssetLibrary.list_assets(folder, recursive=True):
            thing = unreal.load_asset(asset)
            if isinstance(thing, unreal.SkeletalMesh):
                entry["skeletal"] = thing.get_path_name()
            elif isinstance(thing, unreal.AnimSequence):
                clips[thing.get_name().lower()] = thing.get_path_name()
            elif isinstance(thing, unreal.StaticMesh) and not person:
                if "mesh" in entry:
                    bad.append("%s became more than one mesh: %s and %s" % (name, entry["mesh"], thing.get_path_name()))
                entry["mesh"] = thing.get_path_name()
        motion = os.path.join(DATA, "motion", name + ".json")
        if os.path.exists(motion):      # each movement of the data has its animation; the importer may put a prefix before the name
            facts = json.load(open(motion, encoding="utf-8"))
            entry["clips"] = {}
            for clip in facts["motion"]:
                hit = clips.get(clip.lower()) or next((clips[k] for k in sorted(clips, key=len) if k.endswith("_" + clip.lower())), None)
                if hit:
                    entry["clips"][clip] = hit
                else:
                    bad.append("%s: the movement %s has no animation" % (name, clip))
            if "skeletal" in entry:
                box = unreal.load_asset(entry["skeletal"]).get_bounds().box_extent
                tall = facts["life"]["who"]["tall"] * 100
                if not 0.7 * tall < 2 * box.z < 1.6 * tall:
                    bad.append("%s stands %.0f cm tall in Z and should be near %.0f: the axes or the scale of the import are not the expected ones" % (name, 2 * box.z, tall))
        elif name.startswith("gear/") and name.count("/") == 2:      # a thing that a person uses: it plays the same movements
            _, person_id, thing_id = name.split("/")
            moves = json.load(open(os.path.join(DATA, "motion", person_id + ".json"), encoding="utf-8"))["motion"]
            entry["clips"] = {}
            for clip in (c for c in moves if moves[c].get("gear") == thing_id):
                hit = clips.get(clip.lower()) or next((clips[k] for k in sorted(clips, key=len) if k.endswith("_" + clip.lower())), None)
                if hit:
                    entry["clips"][clip] = hit
                else:
                    bad.append("%s: the movement %s has no animation" % (name, clip))
        elif name in game["vehicles"] and "mesh" in entry:
            v = game["vehicles"][name]
            box = unreal.load_asset(entry["mesh"]).get_bounds().box_extent
            want = [100 * (v["high"][k] - v["low"][k]) for k in (0, 2, 1)]
            if any(abs(2 * have - w) > 0.15 * w + 5 for have, w in zip((box.x, box.y, box.z), want)):
                bad.append("%s measures %.0f x %.0f x %.0f cm and should measure %.0f x %.0f x %.0f" % ((name, 2 * box.x, 2 * box.y, 2 * box.z) + tuple(want)))
        if "mesh" not in entry and "skeletal" not in entry:
            bad.append("%s: the engine imported no mesh from it" % name)
        out[name] = entry
        unreal.log("katana: %s, %d movements" % (name, len(entry.get("clips", {}))))
    with open(LIST, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
    unreal.log("katana import: %d files, %d problems" % (len(files), len(bad)))
    if bad:
        raise RuntimeError("katana import:\n  " + "\n  ".join(bad[:30]))


main()
