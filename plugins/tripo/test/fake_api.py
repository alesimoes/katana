"""Faz o papel da API v3 do Tripo em 127.0.0.1. Recusa o que a documentacao diz que a API de verdade recusa."""
import json, struct, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
KEY = "tsk_fake_key"
GLB = b"glTF" + struct.pack("<II", 2, 20) + b"\0" * 8
JPG = b"\xff\xd8\xff\xe0" + b"\0" * 60


class Api:
    def __init__(self):
        self.created, self.uploads, self.polls, self.auth_on_cdn, self.mode = [], [], {}, False, ""
        api = self

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def out(self, code, obj, ctype="application/json", headers=()):
                b = obj if isinstance(obj, bytes) else json.dumps(obj).encode()
                self.send_response(code)
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(b)))
                for k, v in headers:
                    self.send_header(k, v)
                self.end_headers()
                self.wfile.write(b)

            def err(self, http, code, msg):
                self.out(http, {"code": code, "status": "error", "message": msg, "request_id": "req_1"})

            def auth(self):
                if self.headers.get("Authorization") != "Bearer " + KEY:
                    self.err(401, 2, "Authentication required")
                    return False
                return True

            def do_GET(self):
                if self.path.startswith("/cdn/"):
                    api.auth_on_cdn |= "Authorization" in self.headers
                    return self.out(200, JPG if self.path.endswith("jpg") else b"<html>" if api.mode == "badfile" else GLB, "application/octet-stream")
                if not self.auth():
                    return
                if self.path == "/v3/account/balance":
                    if api.mode == "redirect":
                        return self.out(302, b"", headers=[("Location", api.url[:-3] + "/cdn/steal")])
                    return self.out(200, {"code": 0, "data": {"balance": 500.0, "frozen": 0.0}})
                tid = self.path.rsplit("/", 1)[1]
                if tid not in api.polls:
                    return self.err(404, 2001, "The task is not found")
                api.polls[tid] += 1
                if api.mode == "slow" or api.polls[tid] < 3:
                    return self.out(200, {"code": 0, "data": {"task_id": tid, "status": "running", "progress": 40}})
                if api.mode == "fail":
                    return self.out(200, {"code": 0, "data": {"task_id": tid, "status": "failed", "error_code": 9, "error_message": "bad geometry"}})
                self.out(200, {"code": 0, "data": {"task_id": tid, "status": "success", "progress": 100, "credits_consumed": 40.0, "output": {
                    "model_url": api.url[:-3] + "/cdn/m.glb", "rendered_image_url": api.url[:-3] + "/cdn/p.jpg"}}})

            def do_POST(self):
                raw = self.rfile.read(int(self.headers.get("Content-Length", 0)))
                if not self.auth():
                    return
                if self.path == "/v3/files":
                    if b'name="file"' not in raw or not self.headers["Content-Type"].startswith("multipart/form-data; boundary="):
                        return self.err(400, 1003, "malformed")
                    api.uploads.append(raw)
                    return self.out(200, {"code": 0, "data": {"file_token": "file_1"}})
                b = json.loads(raw)
                if api.mode == "poor":
                    return self.err(403, 2010, "Insufficient balance")
                want = "prompt" if self.path.endswith("text-to-model") else "input"
                if not b.get(want) or b.get("model") not in ("v3.5-20261108", "P2-20260801"):
                    return self.err(400, 1004, "One or more of your parameter is invalid")
                api.created.append((self.path, b))
                if api.mode == "lost":
                    self.close_connection = True
                    self.connection.close()
                    return
                tid = "task-%d" % len(api.created)
                api.polls[tid] = 0
                self.out(200, {"code": 0, "data": {"task_id": tid}})

        self.srv = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.srv.handle_error = lambda *a: None
        self.url = "http://127.0.0.1:%d/v3" % self.srv.server_port
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
