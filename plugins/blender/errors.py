"""Transforma o log do Blender em um erro curto: a excecao, a linha do script e, quando se conhece a causa, o conserto."""
import re

# (padrao no texto do erro, o que fazer). Mudancas de API conhecidas entre o 3.x e o 5.x, que aparecem em codigo antigo.
HINTS = [
    (r"BLENDER_EEVEE_NEXT.*not found", "in Blender 5 the engine is called 'BLENDER_EEVEE' (it was 'BLENDER_EEVEE_NEXT' only in 4.2 to 4.5)"),
    (r"key \"Specular\" not found", "the Principled BSDF input is now 'Specular IOR Level'"),
    (r"key \"Subsurface\" not found", "the Principled BSDF input is now 'Subsurface Weight'"),
    (r"key \"Emission\" not found", "the Principled BSDF input is now 'Emission Color' (and 'Emission Strength')"),
    (r"key \"Transmission\" not found", "the Principled BSDF input is now 'Transmission Weight'"),
    (r"key \"Clearcoat\" not found", "the Principled BSDF input is now 'Coat Weight'"),
    (r"key \"Sheen\" not found", "the Principled BSDF input is now 'Sheen Weight'"),
    (r"key \"Principled BSDF\" not found", "node names follow the interface language: find the node by type, next(n for n in nodes if n.type == 'BSDF_PRINCIPLED')"),
    (r"no attribute 'use_auto_smooth'", "removed in Blender 4.1: use bpy.ops.object.shade_smooth_by_angle() or mesh.shade_smooth()"),
    (r"'Action' object has no attribute '(fcurves|groups|id_root)'", "Blender 5 actions have slots: use pose_bone.keyframe_insert(...), or action.layers[0].strips[0].channelbag(slot).fcurves"),
    (r"'Scene' object has no attribute 'node_tree'", "Blender 5 uses scene.compositing_node_group for the compositor"),
    (r"(export_scene|import_scene)\.(obj|stl)\b.*could not be found", "use bpy.ops.wm.obj_import / obj_export / stl_import / stl_export"),
    (r"(import_mesh|export_mesh)\.\w+.*could not be found", "use bpy.ops.wm.stl_import / stl_export / ply_import / ply_export"),
    (r"poll\(\) failed", "the operator needs an active object and the right mode: set bpy.context.view_layer.objects.active and select it, or use bpy.data / bmesh instead of bpy.ops"),
    (r"StructRNA of type \w+ has been removed", "the object was deleted earlier in the script: keep names, not references, across deletions"),
    (r"No module named '(?!bpy)", "Blender has its own Python: only the standard library, numpy and Blender's modules are there"),
]


def explain(log, script=None):
    """Texto do erro, ou '' quando o log nao tem nenhum."""
    said = [l[6:] for l in log.splitlines() if re.match(r"HUMAN (error|next): ", l)]
    if said:
        return "\n".join(said)
    lines = log.splitlines()
    at = [i for i, l in enumerate(lines) if l.startswith("Traceback (most recent call last)")]
    out = []
    if at:
        # a ultima linha sem recuo depois do Traceback e a excecao; a mensagem pode continuar embaixo
        i = at[-1] + 1
        frames = []
        while i < len(lines) and (lines[i].startswith(" ") or not lines[i].strip()):
            m = re.match(r'\s+File "(.+?)", line (\d+)(?:, in (.+))?', lines[i])
            if m:
                code = lines[i + 1].strip() if i + 1 < len(lines) and not lines[i + 1].lstrip().startswith("File ") else ""
                frames.append((m.group(1), m.group(2), code))
            i += 1
        exc = " ".join(l.strip() for l in lines[i:i + 3] if l.strip() and not re.match(r"(Blender quit|Saved:|Fra:|\[?INFO\b)", l))[:500]
        out.append(exc or "the script failed")
        mine = [f for f in frames if script and f[0] == script] or frames
        for f, n, code in mine[-3:]:
            out.append("  at %s line %s%s" % (f, n, ": " + code[:160] if code else ""))
    else:
        i = next((k for k, l in enumerate(lines) if re.search(r"^\s*(SyntaxError|IndentationError|TabError)", l)), None)
        if i is not None:
            out += [l.rstrip()[:200] for l in lines[max(0, i - 3):i + 1]]
        else:
            out += [l.strip()[:300] for l in lines if re.match(r"\s*(Error|ERROR)\b", l)][:5]
    body = "\n".join(out)
    for pat, fix in HINTS:
        if body and re.search(pat, body, re.S):
            out.append("fix: " + fix)
            break
    return "\n".join(out)


NOISE = re.compile(r"^(Blender \d|Blender quit|Fra:|Saved: |Time: |Read (blend|prefs)|\d\d:\d\d\.\d+\s+(render|blend|reports|\S*gltf\S*|operator)\s|"
                   r"\[?INFO\b|\s*$|Color management|\d\d:\d\d:\d\d \| INFO)")


def useful(log, limit=1500):
    """O que o script imprimiu, sem as linhas de andamento do Blender; guarda o fim quando e longo."""
    keep = [l.rstrip()[:400] for l in log.splitlines() if not NOISE.match(l)]
    s = "\n".join(keep)
    return s if len(s) <= limit else "[start cut]\n" + s[-limit:]
