#!/usr/bin/env python3
"""katana game plugin for the Godot engine (4.x). Standard library only; the engine is a program of the user, never installed here.

run doctor | new <folder> --title T | check <folder> [--no-shot] [--frames N] | run <folder> [scene] [--frames N]
    | play <folder> (on the screen, to be played) | shot <folder> [scene] [--frames N] [--shot FILE] [--display] | script <folder> <file.gd> [args...]
Exit code: 0 passed, 1 the project failed, 2 wrong arguments, 3 the engine is missing (nothing was checked)."""
import glob, os, re, shutil, signal, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.realpath(__file__))
WINDOWS = os.name == "nt"
NOISE = ("still in use at exit", "leaked at exit", "RID allocations", "were leaked", "ObjectDB instances", "Plugin is not attached to debugger")   # the engine's own shutdown messages
ANSI = re.compile(r"\x1b\[[0-9;]*m")


def find_engine():
    named = os.environ.get("KATANA_GODOT")
    if named:
        return shutil.which(named)
    for name in ("godot", "godot4", "godot-4"):
        if shutil.which(name):
            return shutil.which(name)
    places = [p for p in os.environ.get("KATANA_GAME_ENGINES", "").split(os.pathsep) if p]
    places += [os.path.expanduser(p) for p in ("~/godot", "~/Godot", "~/Applications", "~/.local/bin", "/opt", "/opt/godot")]
    if WINDOWS:
        places += [os.path.join(os.environ.get("ProgramFiles", "C:/Program Files"), "Godot"), os.path.expanduser("~/Downloads")]
    for place in places:
        found = [p for pattern in ("Godot_v4*", "godot*") for p in glob.glob(os.path.join(place, pattern))
                 if os.path.isfile(p) and os.access(p, os.X_OK)]
        if found:
            return max(found, key=lambda p: [int(n) for n in re.findall(r"\d+", os.path.basename(p))])
    return None


if WINDOWS:
    OWN_GROUP = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.BELOW_NORMAL_PRIORITY_CLASS}
else:
    OWN_GROUP = {"start_new_session": True, "preexec_fn": lambda: os.nice(5)}


def end_group(p, force):
    if WINDOWS:      # a program without a window has no gentle request to end
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return
    os.killpg(p.pid, signal.SIGKILL if force else signal.SIGTERM)


def run(command, seconds, env=None):
    """(exit code or None when the time ended, output). The whole process group ends with it."""
    p = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env,
                         **OWN_GROUP)
    try:
        out, code = p.communicate(timeout=seconds)[0], p.returncode
    except subprocess.TimeoutExpired:
        end_group(p, False)
        try:
            out = p.communicate(timeout=5)[0]
        except subprocess.TimeoutExpired:
            end_group(p, True)
            out = p.communicate()[0]
        code = None
    return code, ANSI.sub("", out.decode("utf-8", "replace"))


def errors(folder, text):
    """The engine prints 'KIND ERROR: message' and, on the next line, 'at: function (res://file:line)'."""
    lines, found = text.splitlines(), []
    for i, line in enumerate(lines):
        m = re.match(r"\s*((?:[A-Z]+ )*ERROR): (.*)", line)
        if m:
            message = m.group(2).strip()
            place = re.search(r"\((res://[^:)]+):(\d+)\)", lines[i + 1]) if i + 1 < len(lines) else None
            if any(n in message for n in NOISE):
                continue
            where = "%s/%s:%s: " % (folder, place.group(1)[6:], place.group(2)) if place else ""
            item = "error: %s%s" % (where, message)
        elif line.startswith("LOAD FAILED "):
            item = "error: %s/%s does not load" % (folder, line[12:].replace("res://", ""))
        else:
            continue
        if item not in found:
            found.append(item)
    placed = [e for e in found if re.match(r"error: .*:\d+: ", e)]
    if placed:       # the consequences of a script error have no line: they only repeat it
        found = placed + [e for e in found if e not in placed and "Failed to load script" not in e and "does not load" not in e]
    return found


def report(found, limit=12):
    for e in found[:limit]:
        print(e[:400])
    if len(found) > limit:
        print("error: %d more not shown" % (len(found) - limit))


def step(folder, label, command, seconds, env=None, own_code=False):
    """One run of the engine. True when it ended by itself without errors."""
    code, out = run(command, seconds, env)
    found = errors(folder, out)
    if code is None:
        found.append("error: %s did not end in %d seconds" % (label, seconds))
    elif code < 0 or code >= 128:
        found.append("error: %s: the engine crashed (exit code %d)" % (label, code))
    elif code and (own_code or not found):
        tail = [l for l in out.splitlines() if l.strip()][-6:]
        found.append("error: %s ended with exit code %d: %s" % (label, code, " | ".join(tail)))
    report(found)
    if not found:
        print("%s: ok" % label)
    return not found, out


def take_shot(engine, folder, scene, frames, target, display):
    env, prefix = dict(os.environ), []
    if not display:      # a virtual screen drawn by the CPU: no window for the user, no video memory taken from the model
        if not shutil.which("xvfb-run"):
            print("picture: not taken (xvfb-run is not installed; --display uses the real screen)")
            return None
        prefix = ["xvfb-run", "-a", "-s", "-screen 0 1280x800x24"]
        env["LIBGL_ALWAYS_SOFTWARE"] = "1"
        env.pop("WAYLAND_DISPLAY", None)
    work = os.path.join(folder, ".katana", "game")       # the engine does not import folders that start with a dot
    os.makedirs(work, exist_ok=True)
    movie = tempfile.mkdtemp(prefix="movie-", dir=work)
    try:
        command = prefix + [engine, "--path", folder, "--audio-driver", "Dummy", "--fixed-fps", "30", "--quit-after", str(frames),
                            "--write-movie", os.path.join(os.path.abspath(movie), "f.png")]
        if not display:
            command += ["--display-driver", "x11", "--rendering-method", "gl_compatibility"]
        ok, _ = step(folder, "picture run (%d frames)" % frames, command + ([scene] if scene else []), 60 + frames, env)
        pictures = sorted(glob.glob(os.path.join(movie, "*.png")))
        if not pictures:
            print("error: the engine wrote no picture")
            return False
        target = target or os.path.join(work, "shot.png")
        katana = os.environ.get("KATANA_BIN") or shutil.which("katana")
        if katana:
            sys.stdout.flush()
            ok = subprocess.run([katana, "game", "picture", pictures[-1], pictures[len(pictures) // 4]]).returncode == 0 and ok
        os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
        shutil.copyfile(pictures[-1], target)
        print("picture: %s" % target)
        return ok
    finally:
        shutil.rmtree(movie, ignore_errors=True)


def new(folder, title):
    template = os.path.join(HERE, "template")
    files = [os.path.relpath(os.path.join(d, n), template) for d, _, names in os.walk(template) for n in names]
    for name in files:
        if os.path.exists(os.path.join(folder, name)):
            sys.exit("error: %s already exists; give an empty folder" % os.path.join(folder, name))
    for name in sorted(files):
        with open(os.path.join(template, name), encoding="utf-8") as f:
            text = f.read().replace("@@TITLE@@", title)
        target = os.path.join(folder, name)
        os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
        with open(target, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote %s" % target)
    print("game new: created %s (Godot project). Next: katana game check %s" % (folder, folder))
    return 0


def finish(ok):
    print("game check: ok" if ok else "game check: FAILED, fix the first error above")
    return 0 if ok else 1


def main(argv):
    if not argv:
        sys.exit(__doc__)
    verb, args = argv[0], argv[1:]
    engine = find_engine()
    if verb == "doctor":
        if not engine:
            print("not found (put godot on PATH, or set KATANA_GODOT to the program)")
            return 3
        code, out = run([engine, "--version"], 20)
        print("ready, %s, version %s; pictures: %s" % (engine, (out.strip().splitlines() or ["unknown"])[-1], "xvfb-run" if shutil.which("xvfb-run") else "only with --display (no xvfb-run)"))
        return 0
    options, plain, script_args = {"--frames": None, "--shot": None, "--title": "Game", "--timeout": "120"}, [], []
    flags = set()
    while args:
        a = args.pop(0)
        if verb == "script" and len(plain) == 2:
            script_args.append(a)
        elif a in options and args:
            options[a] = args.pop(0)
        elif a in ("--no-shot", "--display"):
            flags.add(a)
        elif a.startswith("-"):
            print("error: unexpected argument %s" % a)
            return 2
        else:
            plain.append(a)
    if not plain or len(plain) > 2 or not (options["--frames"] or "1").isdigit() or not options["--timeout"].isdigit():
        print(__doc__)
        return 2
    folder, scene = plain[0], plain[1] if len(plain) > 1 else None
    if verb == "new":
        return new(folder, options["--title"])
    if verb not in ("check", "run", "play", "shot", "script"):
        print(__doc__)
        return 2
    if not engine:
        print("error: the Godot engine was not found: put godot on PATH, or set KATANA_GODOT to the program")
        print("game %s: NOT RUN, nothing was checked" % verb)
        return 3
    seconds = int(options["--timeout"])
    if scene and verb != "script" and not scene.startswith("res://"):
        scene = "res://" + os.path.relpath(scene, folder) if os.path.exists(scene) else "res://" + scene
    base = [engine, "--headless", "--path", folder]
    if verb == "play":      # a window of the user; the first time the engine has to import the models
        if not os.path.isdir(os.path.join(folder, ".godot", "imported")):
            print("importing the models, only the first time...", flush=True)
            if not step(folder, "import", base + ["--import"], 1200)[0]:
                return 1
        return subprocess.run([engine, "--path", folder]).returncode
    if verb == "script":
        if not scene:
            print("usage: katana game script <folder> <file.gd> [args...]")
            return 2
        inside = os.path.join(folder, scene)
        path = "res://" + scene if os.path.exists(inside) and not os.path.isabs(scene) else scene if scene.startswith("res://") else os.path.abspath(scene)
        ok, out = step(folder, "script", base + ["--script", path] + (["--"] + script_args if script_args else []), seconds, own_code=True)
        print(out.strip()[-4000:])
        return 0 if ok else 1
    if verb == "shot":
        ok = take_shot(engine, folder, scene, int(options["--frames"] or 60), options["--shot"], "--display" in flags)
        return 3 if ok is None else 0 if ok else 1
    frames = int(options["--frames"] or 120)
    play = base + ["--fixed-fps", "60", "--quit-after", str(frames)] + ([scene] if scene else [])
    if verb == "run":
        ok, out = step(folder, "run (%d frames)" % frames, play, seconds)
        print(out.strip()[-4000:])
        return 0 if ok else 1
    # check: import, load everything, tests of the rules, the main scene, a picture; it stops at the first step that fails
    if not step(folder, "import", base + ["--import"], max(seconds, 300))[0]:
        return finish(False)
    ok, out = step(folder, "scripts and scenes", base + ["--quit-after", "100000", os.path.join(HERE, "load_all.tscn")], seconds)
    if ok and "loaded " not in out:
        print("error: the scripts were not loaded: %s" % " | ".join(out.strip().splitlines()[-4:]))
        ok = False
    if not ok:
        return finish(False)
    if os.path.exists(os.path.join(folder, "tests", "run_tests.gd")):
        if not step(folder, "tests", base + ["--script", "res://tests/run_tests.gd"], seconds, own_code=True)[0]:
            return finish(False)
    else:
        print("tests: none (write tests/run_tests.gd: a SceneTree script that ends with quit(1) on a failure)")
    if not step(folder, "main scene (%d frames)" % frames, play, seconds)[0]:
        return finish(False)
    ok = True if "--no-shot" in flags else take_shot(engine, folder, scene, 60, options["--shot"], "--display" in flags)
    return finish(ok is not False)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
