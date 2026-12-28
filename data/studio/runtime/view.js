// Draws a state in WebGL 2 from the GLB parts. It reads the state and never changes it. World: metres, y up, z towards the camera.
Studio.bytes = function (b64) { var s = atob(b64), a = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) a[i] = s.charCodeAt(i); return a; };
Studio.View = function (canvas) {
  var gl = canvas.getContext("webgl2", { antialias: true }), V = this; this.gl = gl; if (!gl) return;
  var VS = "#version 300 es\nlayout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec2 t;layout(location=3) in vec4 c;uniform mat4 M,C;out vec3 N,W;out vec2 T;out vec4 K;" +
    "void main(){vec4 w=M*vec4(p,1.);W=w.xyz;N=mat3(M)*n;T=t;K=c;gl_Position=C*w;}";
  var FS = "#version 300 es\nprecision highp float;in vec3 N,W;in vec2 T;in vec4 K;uniform vec4 color;uniform vec3 glow,eye,sky,lamp;uniform sampler2D tex;uniform float flash;out vec4 o;" +
    "void main(){vec3 n=normalize(N),v=normalize(eye-W),l=normalize(vec3(.45,.9,.55));vec4 b=color*texture(tex,T)*vec4(K.rgb,1.);float d=max(dot(n,l),0.),r=max(dot(n,normalize(l+v)),0.);" +
    "vec3 q=lamp-W;float a=1./(1.+dot(q,q)*.12);vec3 e=mix(vec3(.2,.19,.24),sky*.6+.3,n.y*.5+.5)+d*vec3(.95,.9,.8)+a*max(dot(n,normalize(q)),0.)*vec3(.9,.7,.45);" +
    "vec3 x=b.rgb*e+pow(r,40.)*.18+glow;x=mix(x,vec3(1.),flash);x=x/(x*.35+.8);o=vec4(pow(x,vec3(1./2.2)),1.);}";
  function sh(t, s) { var q = gl.createShader(t); gl.shaderSource(q, s); gl.compileShader(q); if (!gl.getShaderParameter(q, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(q)); return q; }
  var P = gl.createProgram(); gl.attachShader(P, sh(gl.VERTEX_SHADER, VS)); gl.attachShader(P, sh(gl.FRAGMENT_SHADER, FS)); gl.linkProgram(P); gl.useProgram(P);
  var U = {}; ["M", "C", "color", "glow", "eye", "sky", "lamp", "tex", "flash"].forEach(function (n) { U[n] = gl.getUniformLocation(P, n); });
  gl.enable(gl.DEPTH_TEST);
  function texture(img) { var t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, img ? gl.SRGB8_ALPHA8 : gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255])); return t; }
  var white = texture();
  function mul(a, b) { var o = new Float32Array(16); for (var c = 0; c < 4; c++) for (var r = 0; r < 4; r++) for (var k = 0; k < 4; k++) o[4 * c + r] += a[4 * k + r] * b[4 * c + k]; return o; }
  function place(x, y, z, a, sx, sy, sz) { var c = Math.cos(a), s = Math.sin(a); return new Float32Array([c * sx, 0, -s * sx, 0, 0, sy, 0, 0, s * sz, 0, c * sz, 0, x, y, z, 1]); }
  function local(n) {
    if (n.matrix) return new Float32Array(n.matrix);
    var t = n.translation || [0, 0, 0], q = n.rotation || [0, 0, 0, 1], s = n.scale || [1, 1, 1], x = q[0], y = q[1], z = q[2], w = q[3];
    return new Float32Array([(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0, 2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0,
      2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0, t[0], t[1], t[2], 1]);
  }
  // GLB -> list of { vao, count, matrix, color, glow, tex }. Skins are drawn in their rest pose.
  this.load = function (b64) {
    var a = Studio.bytes(b64), d = new DataView(a.buffer), n = d.getUint32(12, true), j = JSON.parse(new TextDecoder().decode(a.subarray(20, 20 + n))), bin = 28 + n, out = [];
    function attr(i, slot) {
      var c = j.accessors[i], v = j.bufferViews[c.bufferView], k = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[c.type], b = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, a.subarray(bin + (v.byteOffset || 0), bin + (v.byteOffset || 0) + v.byteLength), gl.STATIC_DRAW);
      gl.enableVertexAttribArray(slot); gl.vertexAttribPointer(slot, k, c.componentType, !!c.normalized, v.byteStride || 0, c.byteOffset || 0);
    }
    function walk(i, m) {
      var o = j.nodes[i], w = mul(m, local(o));
      if (o.mesh !== undefined) j.meshes[o.mesh].primitives.forEach(function (p) {
        var vao = gl.createVertexArray(), t = p.attributes, mt = (j.materials || [])[p.material] || {}, pb = mt.pbrMetallicRoughness || {}, e = { vao: vao, m: o.skin === undefined ? w : place(0, 0, 0, 0, 1, 1, 1), color: pb.baseColorFactor || [1, 1, 1, 1], glow: mt.emissiveFactor || [0, 0, 0], tex: white, side: !!mt.doubleSided };
        gl.bindVertexArray(vao); attr(t.POSITION, 0); attr(t.NORMAL, 1);
        gl.vertexAttrib2f(2, 0, 0); gl.vertexAttrib4f(3, 1, 1, 1, 1);
        if (t.TEXCOORD_0 !== undefined) attr(t.TEXCOORD_0, 2);
        if (t.COLOR_0 !== undefined) attr(t.COLOR_0, 3);
        e.count = j.accessors[t.POSITION].count;
        if (p.indices !== undefined) {
          var c = j.accessors[p.indices], v = j.bufferViews[c.bufferView], at = bin + (v.byteOffset || 0) + (c.byteOffset || 0), size = { 5121: 1, 5123: 2, 5125: 4 }[c.componentType];
          gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, a.slice(at, at + c.count * size), gl.STATIC_DRAW); e.count = c.count; e.type = c.componentType;
        }
        gl.bindVertexArray(null);
        if (pb.baseColorTexture && window.createImageBitmap) {
          var im = j.images[j.textures[pb.baseColorTexture.index].source];
          if (im.bufferView !== undefined) {
            var iv = j.bufferViews[im.bufferView], tx = e.tex = texture(true);
            createImageBitmap(new Blob([a.subarray(bin + (iv.byteOffset || 0), bin + (iv.byteOffset || 0) + iv.byteLength)], { type: im.mimeType })).then(function (pic) {
              gl.bindTexture(gl.TEXTURE_2D, tx); gl.texImage2D(gl.TEXTURE_2D, 0, gl.SRGB8_ALPHA8, gl.RGBA, gl.UNSIGNED_BYTE, pic); gl.generateMipmap(gl.TEXTURE_2D);
            });
          }
        }
        out.push(e);
      });
      (o.children || []).forEach(function (c) { walk(c, w); });
    }
    j.scenes[j.scene || 0].nodes.forEach(function (i) { walk(i, place(0, 0, 0, 0, 1, 1, 1)); });
    return out;
  };
  // The walls and the floor of a level in one mesh, only the faces that can be seen.
  function cells(l, side) {
    var p = [], n = [], wall = 0;
    function solid(x, y) { return x >= 0 && y >= 0 && x < l.w && y < l.h && l.rows[y].charAt(x) === "#"; }
    function face(o, u, v, m) { [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]].forEach(function (q) { for (var k = 0; k < 3; k++) p.push(o[k] + u[k] * q[0] + v[k] * q[1]); n.push(m[0], m[1], m[2]); }); }
    for (var y = 0; y < l.h; y++) for (var x = 0; x < l.w; x++) {
      if (!solid(x, y)) continue;
      if (side) {
        var b = l.h - 1 - y; face([x, b, 0.5], [1, 0, 0], [0, 1, 0], [0, 0, 1]);
        if (!solid(x, y - 1)) face([x, b + 1, 0.5], [1, 0, 0], [0, 0, -1], [0, 1, 0]);
        if (!solid(x, y + 1)) face([x, b, -0.5], [1, 0, 0], [0, 0, 1], [0, -1, 0]);
        if (!solid(x - 1, y)) face([x, b, -0.5], [0, 0, 1], [0, 1, 0], [-1, 0, 0]);
        if (!solid(x + 1, y)) face([x + 1, b, 0.5], [0, 0, -1], [0, 1, 0], [1, 0, 0]);
      } else {
        var h = 0.6; face([x, h, y + 1], [1, 0, 0], [0, 0, -1], [0, 1, 0]);
        if (!solid(x, y + 1)) face([x, 0, y + 1], [1, 0, 0], [0, h, 0], [0, 0, 1]);
        if (!solid(x, y - 1)) face([x + 1, 0, y], [-1, 0, 0], [0, h, 0], [0, 0, -1]);
        if (!solid(x - 1, y)) face([x, 0, y], [0, 0, 1], [0, h, 0], [-1, 0, 0]);
        if (!solid(x + 1, y)) face([x + 1, 0, y + 1], [0, 0, -1], [0, h, 0], [1, 0, 0]);
      }
    }
    wall = p.length / 3;
    if (!side) for (y = 0; y < l.h; y++) for (x = 0; x < l.w; x++) if (!solid(x, y)) face([x + 0.02, 0, y + 0.98], [0.96, 0, 0], [0, 0, -0.96], [0, 1, 0]);
    var vao = gl.createVertexArray(); gl.bindVertexArray(vao);
    [p, n].forEach(function (d, i) { gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(d), gl.STATIC_DRAW); gl.enableVertexAttribArray(i); gl.vertexAttribPointer(i, 3, gl.FLOAT, false, 0, 0); });
    gl.bindVertexArray(null);
    return { vao: vao, wall: wall, floor: p.length / 3 - wall };
  }
  var parts = {}, room = null, roomOf = -1, cam = null;
  Object.keys(Studio.parts).forEach(function (k) { parts[k] = V.load(Studio.parts[k]); });
  function part(id, m, flash) {
    (parts[id] || []).forEach(function (e) {
      gl.uniformMatrix4fv(U.M, false, mul(m, e.m)); gl.uniform4fv(U.color, e.color); gl.uniform3fv(U.glow, e.glow); gl.uniform1f(U.flash, flash || 0);
      gl.bindTexture(gl.TEXTURE_2D, e.tex); gl.bindVertexArray(e.vao);
      if (e.type) gl.drawElements(gl.TRIANGLES, e.count, e.type, 0); else gl.drawArrays(gl.TRIANGLES, 0, e.count);
    });
  }
  function lin(h) { return [1, 3, 5].map(function (i) { return Math.pow(parseInt(h.substr(i, 2), 16) / 255, 2.2); }); }
  function look(eye, at, wide) {
    var f = [at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]], l = Math.hypot(f[0], f[1], f[2]), r, u, s, t = 1 / Math.tan(0.4), n = 0.5, z = 200; f = f.map(function (v) { return v / l; });
    s = [-f[2], 0, f[0]]; l = Math.hypot(s[0], s[2]); s = [s[0] / l, 0, s[2] / l]; u = [s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0]];
    function dot(a) { return -(a[0] * eye[0] + a[1] * eye[1] + a[2] * eye[2]); }
    r = new Float32Array([s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, dot(s), dot(u), -dot(f), 1]);
    return mul(new Float32Array([t / wide, 0, 0, 0, 0, t, 0, 0, 0, 0, (z + n) / (n - z), -1, 0, 0, 2 * z * n / (n - z), 0]), r);
  }
  this.draw = function (s) {
    var g = Studio.game, l = Studio.levels[s.level], w = canvas.clientWidth, h = canvas.clientHeight, side = g.side, q = Math.min(2, window.devicePixelRatio || 1);
    if (canvas.width !== Math.round(w * q) || canvas.height !== Math.round(h * q)) { canvas.width = Math.round(w * q); canvas.height = Math.round(h * q); }
    if (roomOf !== s.level) { room = cells(l, side); roomOf = s.level; cam = null; }
    function to(x, y) { return side ? [x, l.h - y, 0] : [x, 0, y]; }
    var p = to(s.p.x, s.p.y), wide = w / h, tall = side ? 13 : 12, dist = tall / 2 / Math.tan(0.4), hx = tall / 2 * wide, c = [p[0], side ? p[1] : 0, side ? 0 : p[2]];
    c[0] = l.w > 2 * hx ? Math.max(hx - 1, Math.min(l.w - hx + 1, c[0])) : l.w / 2;
    if (side) c[1] = l.h > tall ? Math.max(tall / 2 - 1, Math.min(l.h - tall / 2 + 1, c[1])) : l.h / 2; else c[2] = l.h > tall ? Math.max(tall / 2 - 1, Math.min(l.h - tall / 2 + 1, c[2])) : l.h / 2;
    if (!cam) cam = c; cam = cam.map(function (v, i) { return v + (c[i] - v) * 0.12; });
    var eye = side ? [cam[0], cam[1] + 2, dist] : [cam[0], dist * 0.95, cam[2] + dist * 0.31], sky = lin(g.colors.sky);
    gl.viewport(0, 0, canvas.width, canvas.height); var k = g.colors.sky; gl.clearColor(parseInt(k.substr(1, 2), 16) / 255, parseInt(k.substr(3, 2), 16) / 255, parseInt(k.substr(5, 2), 16) / 255, 1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.uniformMatrix4fv(U.C, false, look(eye, cam, wide)); gl.uniform3fv(U.eye, eye); gl.uniform3fv(U.sky, sky); gl.uniform3f(U.lamp, p[0], p[1] + 1.4, p[2] + 0.6);
    gl.uniformMatrix4fv(U.M, false, place(0, 0, 0, 0, 1, 1, 1)); gl.uniform3f(U.glow, 0, 0, 0); gl.uniform1f(U.flash, 0); gl.bindTexture(gl.TEXTURE_2D, white);
    gl.bindVertexArray(room.vao); gl.vertexAttrib2f(2, 0, 0); gl.vertexAttrib4f(3, 1, 1, 1, 1);
    gl.uniform4fv(U.color, lin(g.colors.wall).concat(1)); gl.drawArrays(gl.TRIANGLES, 0, room.wall); gl.uniform4fv(U.color, lin(g.colors.floor).concat(1)); gl.drawArrays(gl.TRIANGLES, room.wall, room.floor);
    s.things.forEach(function (o, i) {
      var d = g.things[o.t], b = to(o.x, o.y), t = s.t; if (!o.on) return;
      var low = side ? (d.role === "enemy" ? 0.45 : 0.5) : 0, lift = ["collect", "key", "heal", "boost"].indexOf(d.role) >= 0 ? 0.12 + Math.sin(t * 3 + i) * 0.06 : 0;
      var turn = lift ? t * 1.6 + i : d.role === "enemy" ? (side ? (o.dx > 0 ? 1 : -1) : d.move === "chase" ? Math.atan2(s.p.x - o.x, s.p.y - o.y) : Math.atan2(o.dx, o.dy)) : d.role === "door" && !side && Studio.solid(s, Math.floor(o.x), Math.floor(o.y) - 1) ? Math.PI / 2 : 0;
      part(d.id, place(b[0], b[1] - low + lift, b[2], turn, 1, d.role === "enemy" ? 1 + Math.sin(t * 7 + i) * 0.05 : 1, 1), 0);
    });
    if (s.over >= 0) part("player", place(p[0], p[1] - (side ? 0.45 : 0), p[2], side ? (s.p.fx > 0 ? 1.1 : -1.1) : Math.atan2(s.p.fx, s.p.fy), 1, 1, 1), s.p.safe > 0 && Math.floor(s.t * 12) % 2 ? 0.6 : 0);
    s.shots.forEach(function (o) { var b = to(o.x, o.y); part("shot", place(b[0], b[1] + (side ? -0.1 : 0.4), b[2], 0, 1, 1, 1), 0); });
    gl.bindVertexArray(null);
  };
};
