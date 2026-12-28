#!/usr/bin/env python3
"""Plugin do Blender para o katana: servidor MCP por stdin/stdout. Uso e configuracao em README.md."""
import atexit, ctypes, json, os, shutil, signal, subprocess, sys, tempfile, threading, time
HERE = os.path.dirname(os.path.realpath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "common")]
import errors, glb
from mcp_stdio import Server, ToolError, call_wait, image, text

VIEWS = ["front", "threequarter", "right", "left", "back", "top", "head"]
IN_EXT = (".glb", ".gltf", ".fbx", ".obj", ".stl", ".ply", ".blend")
OUT_EXT = (".glb", ".fbx", ".obj", ".stl", ".blend")
WAIT = {"type": "integer", "minimum": 0, "maximum": 3600, "description": "seconds to wait before returning a job id; long waits are cut to the client's limit"}

srv = Server("blender", "1.0", "make, convert, inspect and photograph 3D models with Blender, without a window")
work = tempfile.mkdtemp(prefix="katana-blender-")
jobs, lock = {}, threading.Lock()


def env_int(name, default):
    try:
        return int(os.environ[name])
    except (KeyError, ValueError):
        return default


def find_blender():
    p = os.environ.get("KATANA_BLENDER", "").strip()
    if p:
        p = os.path.expanduser(p)
        if os.path.isfile(p) and os.access(p, os.X_OK):
            return p
        raise ToolError("KATANA_BLENDER points to %s, which is not an executable file. The user must fix this setting." % p)
    p = shutil.which("blender")
    if not p:
        raise ToolError("Blender was not found on PATH. The user must install it or set KATANA_BLENDER to the full path of the program.")
    return p


def child_setup():
    os.setsid()                 # grupo proprio: parar o trabalho para tambem os filhos dele
    os.nice(max(0, min(19, env_int("KATANA_BLENDER_NICE", 10))))
    if sys.platform == "linux":
        try:
            ctypes.CDLL(None).prctl(1, signal.SIGKILL)      # PR_SET_PDEATHSIG: se o servidor morrer, o Blender nao fica orfao
        except (OSError, AttributeError):
            pass


class Job:
    def __init__(self, kind, script, args, cwd, finish, blend=None, factory=True):
        with lock:
            busy = next((j for j in jobs.values() if j.running()), None)
            if busy:
                raise ToolError("job %s (%s) is still running and only one Blender runs at a time. Wait with job(id=\"%s\") or stop it with job(id=\"%s\", cancel=true)."
                                % (busy.id, busy.kind, busy.id, busy.id))
            self.id, self.kind, self.script, self.finish = "b%d" % (len(jobs) + 1), kind, script, finish
            self.log = os.path.join(work, self.id + ".log")
            self.t0, self.t1, self.cancelled, self.timed_out, self.result = time.time(), None, False, False, None
            self.limit = env_int("KATANA_BLENDER_TIMEOUT", 1800)
            cmd = [find_blender(), "-b"] + (["--factory-startup"] if factory else [])
            cmd += ["-t", str(max(1, env_int("KATANA_BLENDER_THREADS", (os.cpu_count() or 2) // 2)))]
            if blend:
                cmd.append(blend)
            cmd += ["--python-exit-code", "1", "--python", script, "--"] + args
            env = dict(os.environ, PYTHONUNBUFFERED="1")
            with open(self.log, "wb") as f:
                self.p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, cwd=cwd, env=env,
                                          preexec_fn=child_setup if os.name == "posix" else None)
            jobs[self.id] = self

    def running(self):
        if self.p.poll() is None:
            if time.time() - self.t0 > self.limit:
                self.timed_out = True
                self.kill()
            else:
                return True
        if self.t1 is None:
            self.t1 = time.time()
        return False

    def kill(self):
        if self.p.poll() is None:
            try:
                os.killpg(self.p.pid, signal.SIGKILL) if os.name == "posix" else self.p.kill()
            except OSError:
                pass
            self.p.wait()

    def read_log(self):
        with open(self.log, "rb") as f:
            f.seek(0, 2)
            f.seek(max(0, f.tell() - 400000))
            return f.read().decode("utf-8", "replace")

    def wait(self, seconds):
        end = time.time() + min(seconds, call_wait())
        while self.running():
            if time.time() >= end:
                last = errors.useful(self.read_log(), 300)
                return [text("job %s (%s) is still running after %d s. Call job(id=\"%s\") to wait for the result.%s"
                             % (self.id, self.kind, time.time() - self.t0, self.id, "\nlast output:\n" + last if last else ""))]
            time.sleep(0.1)
        if self.result is None:
            self.result = self.conclude()
        if isinstance(self.result, ToolError):
            raise self.result
        return self.result

    def conclude(self):
        log, rc = self.read_log(), self.p.returncode
        head = "job %s (%s)" % (self.id, self.kind)
        if self.cancelled:
            return ToolError(head + " was cancelled")
        if self.timed_out:
            return ToolError(head + " was stopped after %d s (KATANA_BLENDER_TIMEOUT)" % self.limit)
        if rc != 0:
            why = errors.explain(log, self.script)
            if rc < 0 or rc > 128:
                n = -rc if rc < 0 else rc - 128
                why = "Blender was killed by signal %d%s\n%s" % (n, " (often: not enough memory)" if n == 9 else " (Blender crashed)", why)
            out = errors.useful(log.split("Traceback (most recent call last)")[0], 700)
            return ToolError("%s failed (exit code %d)\n%s%s\nfull log: %s" % (head, rc, why or "no error text was found", "\noutput before the error:\n" + out if out else "", self.log))
        try:
            return self.finish(self, log)
        except ToolError as e:
            return e


def model_file(p):
    p = srv.path(p)
    if not os.path.isfile(p):
        raise ToolError("file not found: %s" % p)
    if not p.lower().endswith(IN_EXT):
        raise ToolError("unsupported file type: %s. Accepted: %s" % (p, " ".join(IN_EXT)))
    return p


def out_file(p, exts):
    p = srv.path(p)
    if not p.lower().endswith(exts):
        raise ToolError("the output name must end in one of: %s" % " ".join(exts))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    return p


@srv.tool("run", "Run a bpy script without a window (file or code)", {
    "script": {"type": "string", "description": "path of a .py file to run (better than code for anything long)"},
    "code": {"type": "string", "description": "Python source to run, instead of script"},
    "args": {"type": "array", "items": {"type": "string"}, "description": "what the script finds after '--' in sys.argv"},
    "blend": {"type": "string", "description": ".blend file to open first"},
    "wait": WAIT})
def run(a):
    if bool(a.get("script")) == bool(a.get("code")):
        raise ToolError("give either script (a file) or code (source text), one of them")
    if a.get("code"):
        path = os.path.join(work, "code%d.py" % (len(jobs) + 1))
        src = a["code"]
        with open(path, "w", encoding="utf-8") as f:
            f.write(src)
    else:
        path = srv.path(a["script"])
        if not os.path.isfile(path):
            raise ToolError("script not found: %s" % path)
        with open(path, encoding="utf-8", errors="replace") as f:
            src = f.read()
    try:                        # erro de sintaxe aparece sem esperar o Blender abrir
        compile(src, path, "exec", dont_inherit=True)
    except (SyntaxError, ValueError) as e:
        raise ToolError("the script has a syntax error, Blender was not started\n%s at line %s: %s" % (getattr(e, "msg", e), getattr(e, "lineno", "?"), (getattr(e, "text", "") or "").strip()))
    blend = model_file(a["blend"]) if a.get("blend") else None

    def finish(job, log):
        warn = errors.explain(log, path)        # um erro que o script capturou, ou que um operador so imprimiu
        out = errors.useful(log)
        return [text("job %s finished in %.1f s\n%s%s" % (job.id, job.t1 - job.t0, "output:\n" + out if out else "the script printed nothing",
                                                          "\nBlender also reported:\n" + warn if warn and warn not in out else ""))]
    # preferencias do usuario ligadas: o script pode precisar das extensoes instaladas
    return Job("run", path, [str(x) for x in a.get("args", [])], srv.cwd(), finish, blend=blend, factory=False).wait(a.get("wait", 3600))


@srv.tool("photo", "Render views of a model and show you the picture", {
    "file": {"type": "string", "description": "model: " + " ".join(IN_EXT)},
    "views": {"type": "array", "items": {"type": "string", "enum": VIEWS}, "description": "default front, threequarter, right, back; head is a close-up of the top fifth"},
    "out": {"type": "string", "description": "where to save the picture (.jpg or .png); default next to the model"},
    "size": {"type": "integer", "minimum": 64, "maximum": 1024, "description": "pixels of each view, default 448"},
    "samples": {"type": "integer", "minimum": 1, "maximum": 256, "description": "default 12"},
    "animation": {"type": "string", "description": "name of an animation to pose the model with"},
    "frame": {"type": "integer", "minimum": 0, "maximum": 100000},
    "wait": WAIT}, required=["file"])
def photo(a):
    f = model_file(a["file"])
    out = out_file(a["out"], (".jpg", ".jpeg", ".png")) if a.get("out") else os.path.splitext(f)[0] + "_photo.jpg"
    tmp = os.path.join(work, "photo" + os.path.splitext(out)[1].lower())
    if os.path.exists(tmp):
        os.remove(tmp)
    op = {"file": f, "out": tmp, "views": a.get("views") or ["front", "threequarter", "right", "back"], "size": a.get("size", 448), "samples": a.get("samples", 12)}
    op.update({k: a[k] for k in ("animation", "frame") if k in a})

    def finish(job, log):
        if not os.path.isfile(tmp):
            raise ToolError("Blender ended without writing the picture\nfull log: %s" % job.log)
        shutil.copyfile(tmp, out)
        facts = "\n".join(l[6:] for l in log.splitlines() if l.startswith("PHOTO "))
        r = [text("picture saved: %s (%.1f s)\n%s" % (out, job.t1 - job.t0, facts))]
        if os.path.getsize(tmp) <= 5 << 20:     # o cliente recusa mensagens acima de 8 MB
            r.append(image(tmp))
        else:
            r.append(text("the picture is too large to show here: use a .jpg name, a smaller size or fewer views"))
        return r
    return Job("photo", os.path.join(HERE, "bl_photo.py"), [json.dumps(op)], os.path.dirname(f), finish).wait(a.get("wait", 3600))


@srv.tool("convert", "Import a model, adjust it and save it in another format", {
    "file": {"type": "string", "description": "input: " + " ".join(IN_EXT)},
    "out": {"type": "string", "description": "output: " + " ".join(OUT_EXT)},
    "height": {"type": "number", "minimum": 0.001, "maximum": 10000, "description": "scale so that the model has this height in metres"},
    "ground": {"type": "boolean", "description": "centre it and put its lowest point at height 0"},
    "rotate_z": {"type": "number", "minimum": -360, "maximum": 360, "description": "degrees around the vertical axis, to make it face the front"},
    "max_tris": {"type": "integer", "minimum": 4, "maximum": 100000000, "description": "reduce to about this many triangles"},
    "wait": WAIT}, required=["file", "out"])
def convert(a):
    f, out = model_file(a["file"]), out_file(a["out"], OUT_EXT)
    ext = os.path.splitext(out)[1].lower()
    # grava com outro nome e troca no fim: se falhar, o arquivo antigo continua inteiro (o .obj tem arquivos ao lado e vai direto)
    tmp = out if ext == ".obj" else out[:-len(ext)] + ".part" + ext
    op = {k: a[k] for k in ("height", "ground", "rotate_z", "max_tris") if k in a}
    op.update(file=f, out=tmp)

    def finish(job, log):
        if not os.path.isfile(tmp):
            raise ToolError("Blender ended without writing the file\nfull log: %s" % job.log)
        if tmp != out:
            os.replace(tmp, out)
        notes = "\n".join(l[8:] for l in log.splitlines() if l.startswith("CONVERT ") and not l.startswith("CONVERT wrote"))
        return [text("saved %s (%.1f s)\n%s%s" % (out, job.t1 - job.t0, notes + "\n" if notes else "", glb.describe(out) if ext == ".glb" else "%d bytes" % os.path.getsize(out)))]
    return Job("convert", os.path.join(HERE, "bl_convert.py"), [json.dumps(op)], os.path.dirname(f), finish).wait(a.get("wait", 3600))


@srv.tool("human", "Make a realistic person: textured, dressed, with a skeleton, as a .glb (no hair yet)", {
    "out": {"type": "string", "description": "output .glb"},
    "sex": {"type": "string", "enum": ["male", "female"]},
    "age": {"type": "number", "minimum": 1, "maximum": 90, "description": "years, default 30"},
    "height": {"type": "number", "minimum": 0.5, "maximum": 2.4, "description": "metres; default the usual one for the age"},
    "build": {"type": "string", "enum": ["slim", "average", "athletic", "strong", "heavy"]},
    "ancestry": {"type": "string", "enum": ["african", "asian", "caucasian", "mixed"], "description": "face and skin"},
    "skin": {"type": "string", "pattern": "^#[0-9a-fA-F]{6}$", "description": "skin colour #rrggbb, instead of the ancestry's"},
    "eyes": {"type": "string", "enum": ["brown", "brownlight", "blue", "deepblue", "lightblue", "bluegreen", "green", "grey", "ice"]},
    "outfit": {"type": "string", "enum": ["casual", "work", "elegant", "sport", "none"], "description": "with shoes; default casual"},
    "top": {"type": "string", "description": "garment, like shirt, tee, jacket; list=true prints the names of garments, colours and patterns"},
    "bottom": {"type": "string"}, "top_color": {"type": "string"}, "bottom_color": {"type": "string"}, "pattern": {"type": "string"},
    "expression": {"type": "string", "enum": ["relaxed", "neutral", "smile", "laugh", "serious", "angry", "sad", "surprised", "tired"]},
    "seed": {"type": "integer", "minimum": 0, "description": "another face and other clothes for the same request"},
    "clothes": {"type": "array", "items": {"type": "string"}, "description": "installed pieces by name, instead of outfit"},
    "max_tris": {"type": "integer", "minimum": 3000, "maximum": 200000, "description": "default: no reduction"},
    "list": {"type": "boolean", "description": "only list the installed clothes and skins"},
    "wait": WAIT})
def human(a):
    if not a.get("out") and not a.get("list"):
        raise ToolError("give out, the .glb to write (or list=true to see the installed pieces)")
    out = out_file(a["out"], (".glb",)) if a.get("out") else ""
    tmp = out[:-4] + ".part.glb"
    op = {k: a[k] for k in ("sex", "age", "height", "build", "ancestry", "skin", "eyes", "max_tris", "list", "top", "bottom", "top_color", "bottom_color", "pattern", "expression", "seed") if k in a}
    op.update(out=tmp, clothes=a.get("clothes") or a.get("outfit", "casual"))

    def finish(job, log):
        said = "\n".join(l[6:] for l in log.splitlines() if l.startswith("HUMAN "))
        if a.get("list"):
            return [text(said)]
        if not os.path.isfile(tmp):
            raise ToolError("Blender ended without writing the file\nfull log: %s" % job.log)
        os.replace(tmp, out)
        return [text("saved %s (%.1f s)\n%s\n%s\nnext: check it with: katana body check %s" % (out, job.t1 - job.t0, said, glb.describe(out), out))]
    # preferencias do usuario ligadas: a extensao MPFB mora nelas
    return Job("human", os.path.join(HERE, "bl_human.py"), [json.dumps(op)], os.path.dirname(out) or srv.cwd(), finish, factory=False).wait(a.get("wait", 3600))


@srv.tool("info", "Size, triangles, materials, bones of a .glb (instant)", {"file": {"type": "string"}}, required=["file"], read_only=True)
def info(a):
    p = srv.path(a["file"])
    if not os.path.isfile(p):
        raise ToolError("file not found: %s" % p)
    try:
        return [text(glb.describe(p))]
    except (ValueError, KeyError, IndexError, TypeError) as e:
        raise ToolError("%s: %s%s" % (p, e, "" if p.lower().endswith(".glb") else ". info reads only .glb; use convert first"))


@srv.tool("job", "Wait for a long job, list jobs, or cancel one", {
    "id": {"type": "string", "description": "job id; without it, the list"}, "cancel": {"type": "boolean"}, "wait": WAIT})
def job(a):
    if not a.get("id"):
        return [text("\n".join("%s %s: %s, %.0f s" % (j.id, j.kind, "running" if j.running() else "finished", (j.t1 or time.time()) - j.t0) for j in jobs.values()) or "no jobs in this session")]
    j = jobs.get(a["id"])
    if not j:
        raise ToolError("no job %s. Jobs: %s" % (a["id"], ", ".join(jobs) or "none"))
    if a.get("cancel"):
        if not j.running():
            return [text("job %s had already finished" % j.id)]
        j.cancelled = True
        j.kill()
        return [text("job %s cancelled" % j.id)]
    return j.wait(a.get("wait", 3600))


def cleanup():
    for j in jobs.values():
        j.kill()
    shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    atexit.register(cleanup)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    try:
        srv.serve()
    except (BrokenPipeError, KeyboardInterrupt):
        pass
