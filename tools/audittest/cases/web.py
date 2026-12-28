import os, subprocess, pickle, hashlib, random, yaml, requests, shlex, sqlite3, html
from flask import Flask, request, redirect, send_file, render_template_string
app = Flask(__name__)
db = sqlite3.connect("x.db")

@app.route("/a")
def sql_bad():
    name = request.args.get("name")
    q = f"SELECT * FROM users WHERE name = '{name}'"
    return db.execute(q).fetchall()  # BUG:sql-injection

@app.route("/b")
def sql_ok():
    name = request.args.get("name")
    return db.execute("SELECT * FROM users WHERE name = ?", (name,)).fetchall()

@app.route("/c")
def cmd_bad():
    subprocess.run("convert " + request.args["f"], shell=True)  # BUG:command-injection

@app.route("/d")
def cmd_ok():
    subprocess.run(["convert", "--", request.args["f"]])
    os.system("ping " + shlex.quote(request.args["h"]))

@app.route("/e")
def path_bad():
    return open(os.path.join("/srv/data", request.args["f"])).read()  # BUG:path-traversal

@app.route("/f")
def path_ok():
    p = os.path.basename(request.args["f"])
    return open(os.path.join("/srv/data", p)).read()

@app.route("/g")
def deser_bad():
    return str(pickle.loads(request.data))  # BUG:unsafe-deserialization

@app.route("/h")
def yaml_ok():
    return str(yaml.safe_load(request.data))

@app.route("/i")
def ssrf_bad():
    return requests.get(request.args["url"]).text  # BUG:ssrf

@app.route("/j")
def ssrf_ok():
    return requests.get("https://api.internal.example.com/v1/items", params={"q": request.args["q"]}).text

@app.route("/k")
def redir_bad():
    return redirect(request.args["next"])  # BUG:open-redirect

@app.route("/l")
def code_bad():
    return str(eval(request.args["expr"]))  # BUG:code-injection

@app.route("/m")
def xss_bad():
    return "<h1>" + request.args["t"] + "</h1>"  # BUG:xss

@app.route("/n")
def xss_ok():
    return "<h1>" + html.escape(request.args["t"]) + "</h1>"

@app.route("/o")
def tmpl_bad():
    return render_template_string("Hello " + request.args["n"])  # BUG:template-injection

def hash_bad(password):
    return hashlib.md5(password.encode()).hexdigest()  # BUG:weak-password-hash

def token_bad():
    session_token = "%x" % random.getrandbits(64)  # BUG:predictable-token
    return session_token

def tls_bad(u):
    return requests.get(u, verify=False)  # BUG:tls-verification-off

def helper(cursor, uid):
    cursor.execute("DELETE FROM t WHERE id=" + uid)  # BUG:sql-injection

@app.route("/p")
def via_helper():
    helper(db.cursor(), request.form["id"])
    return "ok"

@app.route("/q")
def int_ok():
    n = int(request.args["n"])
    return str(db.execute("SELECT * FROM t LIMIT %d" % n).fetchall())

ALLOWED = {"name", "date"}
@app.route("/r")
def allow_ok():
    col = request.args["col"]
    if col not in ALLOWED:
        return "no"
    return str(db.execute("SELECT * FROM t ORDER BY " + col).fetchall())
