# Servidor HTTPS so em 127.0.0.1 para o teste de op=site: site.py <pem> <porta> <bom|ruim>
import http.server, ssl, sys
GOOD = [('Strict-Transport-Security', 'max-age=31536000; includeSubDomains'), ('Content-Security-Policy', "default-src 'self'; script-src 'self' 'nonce-x'; base-uri 'none'; frame-ancestors 'none'"), ('X-Content-Type-Options', 'nosniff'), ('Referrer-Policy', 'no-referrer'), ('Permissions-Policy', 'camera=()'), ('Set-Cookie', '__Host-sid=SEGREDOSID; Secure; HttpOnly; SameSite=Lax; Path=/')]
BAD = [('Content-Security-Policy', "script-src * 'unsafe-inline'"), ('X-Powered-By', 'PHP/5.6.1'), ('Set-Cookie', 'sid=SEGREDOSID; Path=/'), ('Access-Control-Allow-Origin', '*')]
class H(http.server.BaseHTTPRequestHandler):
    server_version = 'web'; sys_version = ''
    def do_GET(self):
        self.send_response(200); self.send_header('Content-Type', 'text/html')
        for k, v in (GOOD if sys.argv[3] == 'bom' else BAD): self.send_header(k, v)
        self.end_headers(); self.wfile.write(b'<p>oi')
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer.handle_error = lambda *a: None
s = http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[2])), H); c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[1]); s.socket = c.wrap_socket(s.socket, server_side=True, do_handshake_on_connect=False); print('ok', flush=True); s.serve_forever()
