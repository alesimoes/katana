#!/usr/bin/env python3
"""katana game plugin for Unreal Engine 5. Standard library only; the engine is a program of the user, never installed here.

run doctor | new <folder> --title T | check <folder> [--no-build] [--shot FILE] | run <folder> [map] [--seconds N]
    | shot <folder> [map] [--shot FILE] | script <folder> <file.py> [--editor] [args...]
Exit code: 0 passed, 1 the project failed, 2 wrong arguments, 3 the engine is missing (nothing was checked).
Everything runs with -nullrhi (no video card) except shot, which needs the card: free the language model first."""
import glob, json, os, re, shutil, signal, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.realpath(__file__))
WINDOWS = os.name == "nt"
PLATFORM = "Win64" if WINDOWS else "Linux"
EXE = ".exe" if WINDOWS else ""
QUIET = ["-unattended", "-nopause", "-nosplash", "-nosound", "-stdout", "-FullStdOutLogOutput"]


def find_engine():
    """(editor program, engine root). KATANA_UNREAL is the engine folder or the editor program itself."""
    named = os.environ.get("KATANA_UNREAL")
    places = [named] if named else [p for p in os.environ.get("KATANA_GAME_ENGINES", "").split(os.pathsep) if p]
    if not named:
        for name in ("UnrealEditor-Cmd", "UnrealEditor"):
            if shutil.which(name):
                places.append(os.path.realpath(shutil.which(name)))
        places += [os.path.expanduser(p) for p in ("~/UnrealEngine", "~/Applications", "~", "/opt")]
        if WINDOWS:
            places.append(os.path.join(os.environ.get("ProgramFiles", "C:/Program Files"), "Epic Games"))
    for place in places:
        if os.path.isfile(place) and os.access(place, os.X_OK):
            return place, os.path.abspath(os.path.join(os.path.dirname(place), "..", "..", ".."))
        roots = [place] + sorted(glob.glob(os.path.join(place, "U*E*")), reverse=True)
        for root in roots:
            for name in ("UnrealEditor-Cmd", "UnrealEditor"):
                path = os.path.join(root, "Engine", "Binaries", PLATFORM, name + EXE)
                if os.path.isfile(path) and os.access(path, os.X_OK):
                    return path, root
    return None, None


def engine_version(root):
    try:
        with open(os.path.join(root, "Engine", "Build", "Build.version"), encoding="utf-8") as f:
            v = json.load(f)
        return "%s.%s.%s" % (v["MajorVersion"], v["MinorVersion"], v["PatchVersion"])
    except (OSError, ValueError, KeyError):
        return "unknown"


if WINDOWS:
    OWN_GROUP = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.BELOW_NORMAL_PRIORITY_CLASS}
else:
    OWN_GROUP = {"start_new_session": True, "preexec_fn": lambda: os.nice(5)}


def end_group(p, force):
    if WINDOWS:      # a program without a window has no gentle request to end
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return
    os.killpg(p.pid, signal.SIGKILL if force else signal.SIGTERM)


def run(command, seconds):
    """(exit code or None when the time ended, output). The whole process group ends with it."""
    p = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         **OWN_GROUP)
    try:
        out, code = p.communicate(timeout=seconds)[0], p.returncode
    except subprocess.TimeoutExpired:
        end_group(p, False)
        try:
            out = p.communicate(timeout=20)[0]
        except subprocess.TimeoutExpired:
            end_group(p, True)
            out = p.communicate()[0]
        code = None
    return code, out.decode("utf-8", "replace")


def errors(text):
    """Lines of the engine log (LogX: Error: ...), of the compiler (file:line:col: error: ...) and of the build tool."""
    found = []
    for line in text.splitlines():
        line = re.sub(r"^\[[\d.:-]+\]\[\s*\d+\]", "", line).strip()      # [2026.01.31-10.00.00:000][  0]
        m = re.match(r"(Log\w+): (?:Error|Fatal): (.*)", line)
        if m:
            item = "error: %s: %s" % m.groups()
        elif re.match(r"\S+:\d+(:\d+)?: (fatal )?error: ", line) or re.match(r"\S+\(\d+\): (fatal )?error", line):
            item = "error: %s" % line
        elif re.match(r"(Fatal error|Assertion failed|Unhandled Exception|ERROR|UnrealBuildTool: ERROR)\b", line):
            item = "error: %s" % line
        else:
            continue
        if item not in found:
            found.append(item)
    return found


def step(label, command, seconds, may_time_out=False):
    code, out = run(command, seconds)
    found = errors(out)
    if code is None and not may_time_out:
        found.append("error: %s did not end in %d seconds" % (label, seconds))
    elif code and not found:
        tail = [l.strip() for l in out.splitlines() if l.strip()][-4:]
        found.append("error: %s ended with exit code %d: %s" % (label, code, " | ".join(tail)))
    for e in found[:12]:
        print(e[:400])
    if len(found) > 12:
        print("error: %d more not shown" % (len(found) - 12))
    if not found:
        print("%s: ok" % label)
    return not found, out


def project_file(folder):
    found = sorted(glob.glob(os.path.join(folder, "*.uproject")))
    return os.path.abspath(found[0]) if found else None


def rules_test(folder):
    """The rules are plain C++ without the engine, so the system compiler can test them in a second."""
    test = os.path.join(folder, "Tests", "rules_test.cpp")
    if not os.path.exists(test):
        print("tests: none (write Tests/rules_test.cpp: plain C++ that returns 1 on a failure)")
        return True
    compiler = shutil.which("g++") or shutil.which("clang++")
    if not compiler:
        print("tests: not run (no g++ or clang++)")
        return True
    with tempfile.TemporaryDirectory() as work:
        program = os.path.join(work, "rules_test")
        ok, _ = step("tests compile", [compiler, "-std=c++17", "-Wall", "-o", program, test], 120)
        return ok and step("tests", [program], 60)[0]


def take_shot(editor, project, name_map, target):
    folder = os.path.dirname(project)
    saved = os.path.join(folder, "Saved", "Screenshots")
    before = set(glob.glob(os.path.join(saved, "**", "*.png"), recursive=True))
    command = [editor, project] + ([name_map] if name_map else []) + ["-game", "-RenderOffScreen", "-ResX=1280", "-ResY=720", "-windowed",
               "-ExecCmds=HighResShot 1280x720"] + QUIET
    ok, _ = step("picture run", command, 90, may_time_out=True)      # the game does not end by itself: the time ends it
    new_files = sorted(set(glob.glob(os.path.join(saved, "**", "*.png"), recursive=True)) - before, key=os.path.getmtime)
    if not new_files:
        print("error: the engine wrote no picture in %s" % saved)
        return False
    target = target or os.path.join(folder, ".katana", "game", "shot.png")
    os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
    shutil.copyfile(new_files[-1], target)
    katana = os.environ.get("KATANA_BIN") or shutil.which("katana")
    if katana:
        sys.stdout.flush()
        ok = subprocess.run([katana, "game", "picture", target]).returncode == 0 and ok
    print("picture: %s" % target)
    return ok


def new(folder, title):
    template = os.path.join(HERE, "template")
    name = "".join(w[0].upper() + w[1:] for w in re.findall(r"[A-Za-z0-9]+", title))[:20] or "Game"      # a C++ and module name
    if name[0].isdigit():
        name = "Game" + name
    if project_file(folder):
        sys.exit("error: %s already has a .uproject; give an empty folder" % folder)
    plan = []
    for d, _, names in os.walk(template):
        for n in names:
            source = os.path.join(d, n)
            plan.append((source, os.path.join(folder, os.path.relpath(source, template).replace("@@NAME@@", name))))
    for _, target in plan:
        if os.path.exists(target):
            sys.exit("error: %s already exists; give an empty folder" % target)
    for source, target in sorted(plan, key=lambda p: p[1]):
        with open(source, encoding="utf-8") as f:
            text = f.read().replace("@@TITLE@@", title).replace("@@NAME_API@@", name.upper() + "_API").replace("@@NAME@@", name)
        os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
        with open(target, "w", encoding="utf-8") as f:
            f.write(text)
        print("wrote %s" % target)
    print("game new: created %s (Unreal project %s). Next: katana game check %s, then build its map with katana game script %s Content/Python/build_map.py --editor"
          % (folder, name, folder, folder))
    return 0


def finish(ok):
    print("game check: ok" if ok else "game check: FAILED, fix the first error above")
    return 0 if ok else 1


def main(argv):
    if not argv:
        sys.exit(__doc__)
    verb, args = argv[0], argv[1:]
    editor, root = find_engine()
    if verb == "doctor":
        if not editor:
            print("not found (set KATANA_UNREAL to the engine folder or to UnrealEditor-Cmd)")
            return 3
        print("ready, %s, version %s" % (editor, engine_version(root)))
        return 0
    options, flags, plain, script_args = {"--shot": None, "--title": "Game", "--seconds": "30", "--timeout": "1800"}, set(), [], []
    while args:
        a = args.pop(0)
        if a in options and args:
            options[a] = args.pop(0)
        elif a in ("--no-build", "--editor"):
            flags.add(a)
        elif verb == "script" and len(plain) == 2:
            script_args.append(a)
        elif a.startswith("-"):
            print("error: unexpected argument %s" % a)
            return 2
        else:
            plain.append(a)
    if not plain or len(plain) > 2 or not options["--seconds"].isdigit() or not options["--timeout"].isdigit():
        print(__doc__)
        return 2
    folder, second, seconds = plain[0], plain[1] if len(plain) > 1 else None, int(options["--timeout"])
    if verb == "new":
        return new(folder, options["--title"])
    if verb not in ("check", "run", "shot", "script"):
        print(__doc__)
        return 2
    project = project_file(folder)
    if not project:
        print("error: %s has no .uproject file" % folder)
        return 2
    if verb == "check":      # what needs no engine comes first
        try:
            with open(project, encoding="utf-8-sig") as f:
                data = json.load(f)
        except ValueError as e:
            print("error: %s:%s: the project file is not valid JSON: %s" % (project, getattr(e, "lineno", 1), e))
            return finish(False)
        modules = [m.get("Name", "") for m in data.get("Modules", [])]
        missing = [m for m in modules if not os.path.exists(os.path.join(folder, "Source", m, m + ".Build.cs"))]
        if missing:
            print("error: the project lists the module %s, but Source/%s/%s.Build.cs does not exist" % (missing[0], missing[0], missing[0]))
            return finish(False)
        print("project file: ok")
        if not rules_test(folder):
            return finish(False)
    if not editor:
        print("error: Unreal Engine was not found: set KATANA_UNREAL to the engine folder or to UnrealEditor-Cmd")
        print("game %s: NOT RUN, the engine did not check anything" % verb)
        return 3
    base = [editor, project]
    if verb == "script":
        if not second:
            print("usage: katana game script <folder> <file.py> [--editor] [args...]")
            return 2
        path = os.path.abspath(os.path.join(folder, second) if os.path.exists(os.path.join(folder, second)) else second)
        line = " ".join([path] + script_args)
        # the commandlet is fast and has no editor window objects; --editor opens the whole editor, needed to create and save maps
        how = ["-ExecutePythonScript=" + line] if "--editor" in flags else ["-run=pythonscript", "-script=" + line]
        ok, out = step("script", base + how + ["-nullrhi"] + QUIET, seconds)
        for l in [l for l in out.splitlines() if "LogPython:" in l and "Error:" not in l][-40:]:
            print(l[l.index("LogPython:"):])
        return 0 if ok else 1
    if verb == "run":
        limit = int(options["--seconds"])
        ok, _ = step("run (%d seconds)" % limit, base + ([second] if second else []) + ["-game", "-nullrhi"] + QUIET, limit, may_time_out=True)
        return 0 if ok else 1
    if verb == "shot":
        return 0 if take_shot(editor, project, second, options["--shot"]) else 1
    if modules and "--no-build" not in flags:
        scripts = os.path.join(root, "Engine", "Build", "BatchFiles")
        build = os.path.join(scripts, "Build.bat") if WINDOWS else os.path.join(scripts, "Linux", "Build.sh")
        target = os.path.splitext(os.path.basename(project))[0] + "Editor"
        if not step("C++ build", [build, target, PLATFORM, "Development", "-Project=" + project, "-WaitMutex"], max(seconds, 3600))[0]:
            return finish(False)
    ok = step("blueprints", base + ["-run=CompileAllBlueprints", "-ProjectOnly", "-nullrhi"] + QUIET, seconds)[0]
    if ok and options["--shot"]:
        ok = take_shot(editor, project, None, options["--shot"])
    return finish(ok)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
