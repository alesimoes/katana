// O desenho, em WebGL 2, sem biblioteca: luz do sol com sombra em duas distancias, ceu, neblina, materiais de metal e aspereza, pele com ossos.
import { add, clamp, look, mix, mmul, mput, norm, ortho, persp, sub } from "./math.js";

const HEAD = "#version 300 es\nprecision highp float; precision highp int;\n";
const VERTEX = `
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN; layout(location=2) in vec2 aT; layout(location=3) in vec4 aC;
layout(location=5) in uvec4 aJ; layout(location=6) in vec4 aW; layout(location=7) in vec3 aM; layout(location=8) in mat4 aI;
uniform mat4 uV; uniform float uPull; uniform bool uSkin; uniform highp sampler2D uBones;
out vec3 vP, vN; out vec2 vT; out vec4 vC;
mat4 bone(uint i) { int k = int(i); return mat4(texelFetch(uBones, ivec2(0,k),0), texelFetch(uBones, ivec2(1,k),0), texelFetch(uBones, ivec2(2,k),0), texelFetch(uBones, ivec2(3,k),0)); }
void main() {
  vec4 p = vec4(aP + aM * uPull, 1); mat4 m = aI;
  if (uSkin) { vec4 w = aW / max(dot(aW, vec4(1)), 1e-5); m = aI * (bone(aJ.x) * w.x + bone(aJ.y) * w.y + bone(aJ.z) * w.z + bone(aJ.w) * w.w); }
  p = m * p; vP = p.xyz; vN = mat3(m) * aN; vT = aT; vC = aC; gl_Position = uV * p;
}`;
const FRAGMENT = `
in vec3 vP, vN; in vec2 vT; in vec4 vC; out vec4 o;
uniform vec4 uBase; uniform vec3 uGlow, uEye, uSun, uSunC, uTop, uLow, uFog; uniform float uMetal, uRough, uBump, uCut, uDense, uExpose; uniform ivec4 uHas; uniform bool uShade, uBlend;
uniform sampler2D tBase, tRough, tNormal, tGlow, tShade; uniform highp sampler2DShadow uS0, uS1; uniform mat4 uM0, uM1; uniform float uNear;
uniform int uLamps; uniform vec4 uLampP[6]; uniform vec3 uLampC[6];
float dim(highp sampler2DShadow s, mat4 m, float bias, vec3 n) { vec3 q = (m * vec4(vP + n * bias, 1)).xyz * .5 + .5; if (any(greaterThan(abs(q - .5), vec3(.49)))) return 1.; float t = 1. / float(textureSize(s, 0).x), a = 0.; for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) a += texture(s, vec3(q.xy + vec2(x, y) * t, q.z - .0006)); return a / 9.; }
vec3 shine(vec3 n, vec3 v, vec3 l, vec3 c, vec3 dif, vec3 f0, float r) {
  float nl = max(dot(n, l), 0.); if (nl <= 0.) return vec3(0); vec3 h = normalize(v + l); float nh = max(dot(n, h), 0.), nv = max(dot(n, v), .02), a = r * r, d = nh * nh * (a * a - 1.) + 1., k = a * .5;
  float D = a * a / (3.14159 * d * d), G = 1. / (4. * (nv * (1. - k) + k) * (nl * (1. - k) + k)); vec3 F = f0 + (1. - f0) * pow(1. - max(dot(h, v), 0.), 5.);
  return (dif / 3.14159 * (1. - F) + D * G * F) * c * nl; }
void main() {
  vec4 b = uBase * vC; if (uHas.x == 1) b *= texture(tBase, vT); if (uCut > 0. && b.a < uCut) discard; if (uBlend && b.a < .01) discard;
  vec3 n = normalize(vN); vec3 v = normalize(uEye - vP); if (!gl_FrontFacing) n = -n; vec3 g = n;
  if (uHas.z == 1) { vec3 dp = dFdx(vP), dq = dFdy(vP); vec2 du = dFdx(vT), dv = dFdy(vT); vec3 a = cross(dq, n), c = cross(n, dp), T = a * du.x + c * dv.x, B = a * du.y + c * dv.y; float k = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    vec3 t = texture(tNormal, vT).xyz * 2. - 1.; t.xy *= uBump; n = normalize(mat3(T * k, B * k, n) * vec3(t.x, -t.y, t.z)); }
  float metal = uMetal, rough = uRough, ao = 1.; if (uHas.y == 1) { vec4 t = texture(tRough, vT); rough *= t.g; metal *= t.b; } if (uShade) ao = texture(tShade, vT).r; rough = clamp(rough, .06, 1.);
  vec3 dif = b.rgb * (1. - metal), f0 = mix(vec3(.04), b.rgb, metal), l = uSun; float far = distance(uEye, vP), s = 1.;
  if (dot(g, l) > 0.) s = far < uNear ? dim(uS0, uM0, .015, g) : dim(uS1, uM1, .09, g);
  vec3 c = shine(n, v, l, uSunC * s, dif, f0, rough);
  vec3 sky = mix(uLow * .55, uTop + uLow * .5, n.y * .5 + .5), r = reflect(-v, n); float nv = max(dot(n, v), 0.);
  vec4 q = rough * vec4(-1., -.0275, -.572, .022) + vec4(1., .0425, 1.04, -.04); float e = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * e + q.zw;
  c += (dif * sky + mix(mix(uLow * .4, uLow, smoothstep(-.3, .05, r.y)), uTop + uLow * .25, smoothstep(0., .7, r.y)) * (f0 * ab.x + ab.y) * mix(1., .55, rough)) * ao;
  for (int i = 0; i < uLamps; i++) { vec3 d = uLampP[i].xyz - vP; float z = length(d), w = clamp(1. - pow(z / uLampP[i].w, 4.), 0., 1.); if (w > 0.) c += shine(n, v, d / z, uLampC[i] * w * w / max(z * z, .04), dif, f0, rough); }
  vec3 glow = uGlow; if (uHas.w == 1) glow *= texture(tGlow, vT).rgb; c += glow;
  c = mix(uFog, c, exp(-far * uDense)); c *= uExpose; c = clamp((c * (2.51 * c + .03)) / (c * (2.43 * c + .59) + .14), 0., 1.); o = vec4(pow(c, vec3(1. / 2.2)), uBlend ? b.a : 1.);
}`;
const DARK = `in vec2 vT; in vec4 vC; uniform vec4 uBase; uniform float uCut; uniform ivec4 uHas; uniform sampler2D tBase; void main() { if (uCut > 0. && uHas.x == 1 && texture(tBase, vT).a * uBase.a * vC.a < uCut) discard; }`;
const SKY_V = `out vec2 q; void main() { q = vec2(gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.); gl_Position = vec4(q, .99999, 1); }`;
const SKY_F = `in vec2 q; out vec4 o; uniform mat4 uInv; uniform vec3 uSun, uSunC, uTop, uLow, uFog; uniform float uExpose, uCloud, uTime, uMist;
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5); } float n(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3. - 2. * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + 1.), f.x), f.y); }
void main() { vec4 a = uInv * vec4(q, 1, 1), b = uInv * vec4(q, -1, 1); vec3 d = normalize(a.xyz / a.w - b.xyz / b.w); vec3 c = mix(uLow, uTop, pow(clamp(d.y, 0., 1.), .55)); if (d.y < 0.) c = mix(uLow, uLow * .6, clamp(-d.y * 4., 0., 1.));
  float s = max(dot(d, uSun), 0.); c += uSunC * (pow(s, 1800.) * 6. + pow(s, 12.) * .045);
  if (d.y > .01) { vec2 p = d.xz / (d.y + .12) * 1.4 + uTime * .004; float f = n(p) * .5 + n(p * 2.1) * .28 + n(p * 4.3) * .14 + n(p * 9.) * .08; float k = smoothstep(uCloud, uCloud + .28, f) * smoothstep(.01, .2, d.y); c = mix(c, uLow * .75 + uSunC * .13, k * .8); }
  c = mix(c, uFog, uMist); c *= uExpose; c = clamp((c * (2.51 * c + .03)) / (c * (2.43 * c + .59) + .14), 0., 1.); o = vec4(pow(c, vec3(1. / 2.2)), 1); }`;
const RAIN_V = `uniform mat4 uV; uniform vec3 uEye; uniform float uTime; float h(float x) { return fract(sin(x * 91.7) * 47453.5); }
void main() { float i = float(gl_VertexID / 2), y = fract(h(i + .3) - uTime * (1.1 + h(i + .7) * .3)) * 16. - 6.; vec3 b = vec3(h(i) * 30. - 15., 0, h(i + .5) * 30. - 15.); b.xz += -mod(uEye.xz, 30.); b.xz = mod(b.xz + 15., 30.) - 15.; gl_Position = uV * vec4(uEye + vec3(b.x, y + ((gl_VertexID & 1) == 1 ? .45 : 0.), b.z), 1); }`;
const RAIN_F = `out vec4 o; void main() { o = vec4(.75, .82, .9, .28); }`;

export class Renderer {
	constructor(canvas) {
		const gl = this.gl = canvas.getContext("webgl2", { antialias: true, alpha: false, powerPreference: "high-performance" });
		if (!gl) throw new Error("this browser has no WebGL 2");
		this.canvas = canvas; this.main = this.program(VERTEX, FRAGMENT); this.dark = this.program(VERTEX, DARK); this.skyP = this.program(SKY_V, SKY_F); this.rainP = this.program(RAIN_V, RAIN_F);
		this.empty = gl.createVertexArray(); this.inst = gl.createBuffer(); this.white = gl.createTexture();
		gl.bindTexture(gl.TEXTURE_2D, this.white); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255]));
		this.near = this.shadow(2048, 16); this.far = this.shadow(2048, 90);
		this.scenes = []; this.things = []; this.lamps = []; this.scale = 1; this.frames = 0; this.slow = 0; this.t = 0; this.drawn = 0;
		const e = gl.getExtension("WEBGL_debug_renderer_info"); this.soft = /SwiftShader|llvmpipe|Software|Basic Render/i.test(String(gl.getParameter(e ? e.UNMASKED_RENDERER_WEBGL : gl.RENDERER))); if (this.soft) this.scale = 0.5;      // sem placa de video: o processador desenha
		this.sky = { top: [0.16, 0.34, 0.66], low: [0.66, 0.76, 0.88], sun: norm([0.4, 0.8, 0.3]), color: [3, 2.9, 2.7], fog: 0.0006, expose: 0.9, cloud: 0.55, rain: false, mist: 0 };
		gl.enable(gl.DEPTH_TEST); gl.enable(gl.CULL_FACE);
	}
	program(v, f) {
		const gl = this.gl, p = gl.createProgram(), u = {};
		for (const [t, s] of [[gl.VERTEX_SHADER, v], [gl.FRAGMENT_SHADER, f]]) { const x = gl.createShader(t); gl.shaderSource(x, HEAD + s); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error("shader: " + gl.getShaderInfoLog(x)); gl.attachShader(p, x); }
		gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error("program: " + gl.getProgramInfoLog(p));
		for (let i = 0, n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i < n; i++) { const a = gl.getActiveUniform(p, i).name; u[a.replace("[0]", "")] = gl.getUniformLocation(p, a); }
		gl.useProgram(p); ["tBase", "tRough", "tNormal", "tGlow", "tShade", "uS0", "uS1", "uBones"].forEach((n, i) => { if (u[n]) gl.uniform1i(u[n], i); });
		return { p, u };
	}
	shadow(size, span) {
		const gl = this.gl, t = gl.createTexture(), f = gl.createFramebuffer(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT24, size, size);
		for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
		gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, t, 0); gl.drawBuffers([gl.NONE]); gl.bindFramebuffer(gl.FRAMEBUFFER, null);
		return { t, f, size, span, m: new Float32Array(16) };
	}
	bones(n) { const gl = this.gl, t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32F, 4, n); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST); return t; }
	fill(t, n, data) { const gl = this.gl; gl.bindTexture(gl.TEXTURE_2D, t); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 4, n, gl.RGBA, gl.FLOAT, data); }
	// malha simples feita aqui: bolinha de luz de um item, forma lisa de quem ainda nao tem modelo
	mesh(points, normals, index, mat) {
		const gl = this.gl, vao = gl.createVertexArray(); gl.bindVertexArray(vao);
		[points, normals].forEach((d, k) => { gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(d), gl.STATIC_DRAW); gl.enableVertexAttribArray(k); gl.vertexAttribPointer(k, 3, gl.FLOAT, false, 0, 0); });
		gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array(index), gl.STATIC_DRAW); gl.bindVertexArray(null);
		let r = 0; for (let i = 0; i < points.length; i += 3) r = Math.max(r, Math.hypot(points[i], points[i + 1], points[i + 2]));
		return { name: "", mid: [0, 0, 0], r, parts: [{ vao, count: index.length, type: gl.UNSIGNED_INT, at: 0, skin: false, pull: false, color: false, mat: { base: [1, 1, 1, 1], metal: 0, rough: 0.9, glow: [0, 0, 0], bump: 0, cut: 0, blend: false, both: true, ...mat } }] };
	}

	// things: {mesh, m (matriz), bones, pull}; scenes: grupos {mesh, list: [matriz], ball: [[x, y, z, r]]}
	draw(cam, dt) {
		const gl = this.gl, S = this.sky, c = this.canvas; this.t += dt; this.frames++; this.drawn = 0;
		const w = Math.max(1, Math.round(c.clientWidth * this.scale)), h = Math.max(1, Math.round(c.clientHeight * this.scale));
		if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
		this.cast(this.near, cam.pos, cam.dir); if (this.frames % 3 === 1) this.cast(this.far, cam.pos, cam.dir);
		gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, w, h); gl.clear(gl.DEPTH_BUFFER_BIT | gl.COLOR_BUFFER_BIT);
		const V = mmul(persp(cam.fov, w / h, 0.08, 4000), look(cam.pos, add(cam.pos, cam.dir))); this.V = V;
		const { p, u } = this.main; gl.useProgram(p); gl.uniformMatrix4fv(u.uV, false, V);
		gl.uniform3fv(u.uEye, cam.pos); gl.uniform3fv(u.uSun, S.sun); gl.uniform3fv(u.uSunC, S.color); gl.uniform3fv(u.uTop, S.top); gl.uniform3fv(u.uLow, S.low); gl.uniform3fv(u.uFog, S.low); gl.uniform1f(u.uDense, S.fog); gl.uniform1f(u.uExpose, S.expose); gl.uniform1f(u.uNear, 13);
		gl.uniformMatrix4fv(u.uM0, false, this.near.m); gl.uniformMatrix4fv(u.uM1, false, this.far.m); gl.activeTexture(gl.TEXTURE5); gl.bindTexture(gl.TEXTURE_2D, this.near.t); gl.activeTexture(gl.TEXTURE6); gl.bindTexture(gl.TEXTURE_2D, this.far.t);
		const L = this.lamps.map(l => [Math.hypot(...sub(l.p, cam.pos)) - l.r, l]).sort((a, b) => a[0] - b[0]).slice(0, 6).map(x => x[1]); gl.uniform1i(u.uLamps, L.length);
		if (L.length) { gl.uniform4fv(u.uLampP, L.flatMap(l => [...l.p, l.r])); gl.uniform3fv(u.uLampC, L.flatMap(l => l.c)); }
		const cut = planes(V); this.pass(u, cut, false, true);
		const k = this.skyP; gl.useProgram(k.p); const inv = invert(V); gl.uniformMatrix4fv(k.u.uInv, false, inv); gl.uniform3fv(k.u.uSun, S.sun); gl.uniform3fv(k.u.uSunC, S.color); gl.uniform3fv(k.u.uTop, S.top); gl.uniform3fv(k.u.uLow, S.low); gl.uniform3fv(k.u.uFog, S.low); gl.uniform1f(k.u.uExpose, S.expose); gl.uniform1f(k.u.uCloud, S.cloud); gl.uniform1f(k.u.uTime, this.t); gl.uniform1f(k.u.uMist, S.mist);
		gl.depthFunc(gl.LEQUAL); gl.bindVertexArray(this.empty); gl.disable(gl.CULL_FACE); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.depthFunc(gl.LESS);
		gl.useProgram(p); gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); this.pass(u, cut, true, true, cam.pos);
		if (S.rain) { const r = this.rainP; gl.useProgram(r.p); gl.uniformMatrix4fv(r.u.uV, false, V); gl.uniform3fv(r.u.uEye, cam.pos); gl.uniform1f(r.u.uTime, this.t % 1000); gl.bindVertexArray(this.empty); gl.depthMask(false); gl.drawArrays(gl.LINES, 0, 8000); gl.depthMask(true); }
		gl.disable(gl.BLEND);
	}
	wait() { this.gl.readPixels(0, 0, 1, 1, this.gl.RGBA, this.gl.UNSIGNED_BYTE, new Uint8Array(4)); }      // so volta quando o quadro ficou pronto
	pace(ms) {      // maquina lenta: menos pontos, antes de menos quadros
		this.slow = this.slow * 0.95 + ms * 0.05;
		if (this.frames % 60 === 0 && this.frames > 60) { if (this.slow > 24 && this.scale > 0.5) this.scale = Math.max(0.5, this.scale - 0.12); else if (this.slow < 17.5 && this.scale < Math.min(devicePixelRatio, 1.5)) this.scale = Math.min(this.scale + 0.06, Math.min(devicePixelRatio, 1.5)); }
	}
	cast(s, eye, dir) {
		const gl = this.gl, at = add(eye, dir.map(x => x * s.span * 0.55)), L = this.sky.sun, V = look(add(at, L.map(x => x * 150)), at), q = mput(V, [0, 0, 0]), t = 2 * s.span / s.size, k = [Math.round(q[0] / t) * t - q[0], Math.round(q[1] / t) * t - q[1]];
		V[12] += k[0]; V[13] += k[1];      // a sombra anda de ponto em ponto: a borda nao treme
		mmul(ortho(s.span, s.span, 1, 320), V, s.m);
		gl.bindFramebuffer(gl.FRAMEBUFFER, s.f); gl.viewport(0, 0, s.size, s.size); gl.clear(gl.DEPTH_BUFFER_BIT); gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(1.5, 2);
		gl.activeTexture(gl.TEXTURE5); gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE6); gl.bindTexture(gl.TEXTURE_2D, null);
		gl.useProgram(this.dark.p); gl.uniformMatrix4fv(this.dark.u.uV, false, s.m); this.pass(this.dark.u, planes(s.m), false, false); gl.disable(gl.POLYGON_OFFSET_FILL);
	}
	pass(u, cut, blend, lit, eye = null) {
		const gl = this.gl, jobs = [];
		for (const g of this.scenes) {
			if (!g.mesh.parts.some(p => p.mat.blend === blend)) continue;
			if (g.list.length === 1) { if (seen(cut, g.ball[0])) jobs.push([g.mesh, g.list, 1, null, 0, g.ball[0]]); continue; }
			let n = 0;
			for (let i = 0; i < g.list.length; i++) if (seen(cut, g.ball[i])) g.data.set(g.list[i], 16 * n++);
			if (n) jobs.push([g.mesh, g.data, n, null, 0, g.ball[0], true]);
		}
		for (const t of this.things) if (t.on !== false && t.mesh.parts.some(p => p.mat.blend === blend) && seen(cut, t.ball)) jobs.push([t.mesh, [t.m], 1, t.bones || null, t.pull || 0, t.ball]);
		if (eye) jobs.sort((a, b) => far2(b[5], eye) - far2(a[5], eye));
		for (const [mesh, list, n, bones, pull, , many] of jobs) {
			if (many) { gl.bindBuffer(gl.ARRAY_BUFFER, this.inst); gl.bufferData(gl.ARRAY_BUFFER, list.subarray(0, 16 * n), gl.STREAM_DRAW); }
			for (const p of mesh.parts) {
				if (p.mat.blend !== blend) continue;
				gl.bindVertexArray(p.vao);
				if (many) { gl.bindBuffer(gl.ARRAY_BUFFER, this.inst); for (let k = 0; k < 4; k++) { gl.enableVertexAttribArray(8 + k); gl.vertexAttribPointer(8 + k, 4, gl.FLOAT, false, 64, 16 * k); gl.vertexAttribDivisor(8 + k, 1); } }
				else for (let k = 0; k < 4; k++) { gl.disableVertexAttribArray(8 + k); gl.vertexAttrib4fv(8 + k, list[0].subarray(4 * k, 4 * k + 4)); }
				if (!p.color) gl.vertexAttrib4f(3, 1, 1, 1, 1);
				if (!p.pull) gl.vertexAttrib3f(7, 0, 0, 0);
				if (!p.skin) gl.vertexAttribI4ui(5, 0, 0, 0, 0);
				this.paint(u, p.mat, lit);
				gl.uniform1i(u.uSkin, p.skin && bones ? 1 : 0); gl.uniform1f(u.uPull, pull); gl.activeTexture(gl.TEXTURE7); gl.bindTexture(gl.TEXTURE_2D, bones || this.white);
				if (many) p.type ? gl.drawElementsInstanced(gl.TRIANGLES, p.count, p.type, p.at, n) : gl.drawArraysInstanced(gl.TRIANGLES, 0, p.count, n);
				else p.type ? gl.drawElements(gl.TRIANGLES, p.count, p.type, p.at) : gl.drawArrays(gl.TRIANGLES, 0, p.count);
				this.drawn += p.count / 3 * n;
			}
		}
		gl.bindVertexArray(null);
	}
	paint(u, m, lit) {
		const gl = this.gl, t = (k, x) => { gl.activeTexture(gl.TEXTURE0 + k); gl.bindTexture(gl.TEXTURE_2D, x || this.white); };
		gl.uniform4fv(u.uBase, m.base); gl.uniform1f(u.uCut, m.cut); gl.uniform4i(u.uHas, m.tBase ? 1 : 0, m.tRough ? 1 : 0, m.tNormal ? 1 : 0, m.tGlow ? 1 : 0); t(0, m.tBase);
		if (m.both || !lit) gl.disable(gl.CULL_FACE); else gl.enable(gl.CULL_FACE);
		if (!lit) return;
		gl.uniform1f(u.uMetal, m.metal); gl.uniform1f(u.uRough, m.rough); gl.uniform3fv(u.uGlow, m.glow); gl.uniform1f(u.uBump, m.bump); gl.uniform1i(u.uShade, m.tShade ? 1 : 0); gl.uniform1i(u.uBlend, m.blend ? 1 : 0); t(1, m.tRough); t(2, m.tNormal); t(3, m.tGlow); t(4, m.tShade);
	}
}
const far2 = (b, e) => (b[0] - e[0]) ** 2 + (b[1] - e[1]) ** 2 + (b[2] - e[2]) ** 2;
export function ball(mesh, m, grow = 1) { const p = mput(m, mesh.mid), s = Math.max(Math.hypot(m[0], m[1], m[2]), Math.hypot(m[4], m[5], m[6]), Math.hypot(m[8], m[9], m[10])); return [p[0], p[1], p[2], mesh.r * s * grow]; }
function planes(m) { const o = []; for (const [r, s] of [[0, 1], [0, -1], [1, 1], [1, -1], [2, 1], [2, -1]]) { const p = [0, 1, 2, 3].map(c => m[c * 4 + 3] + s * m[c * 4 + r]), l = Math.hypot(p[0], p[1], p[2]) || 1; o.push(p.map(x => x / l)); } return o; }
function seen(cut, b) { for (const p of cut) if (p[0] * b[0] + p[1] * b[1] + p[2] * b[2] + p[3] < -b[3]) return false; return true; }
function invert(m) {
	const a = [...m], o = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
	for (let i = 0; i < 4; i++) {
		let p = i; for (let r = i + 1; r < 4; r++) if (Math.abs(a[r * 4 + i]) > Math.abs(a[p * 4 + i])) p = r;
		for (let c = 0; c < 4; c++) { [a[i * 4 + c], a[p * 4 + c]] = [a[p * 4 + c], a[i * 4 + c]];[o[i * 4 + c], o[p * 4 + c]] = [o[p * 4 + c], o[i * 4 + c]]; }
		const d = a[i * 4 + i] || 1e-12; for (let c = 0; c < 4; c++) { a[i * 4 + c] /= d; o[i * 4 + c] /= d; }
		for (let r = 0; r < 4; r++) if (r !== i) { const k = a[r * 4 + i]; for (let c = 0; c < 4; c++) { a[r * 4 + c] -= k * a[i * 4 + c]; o[r * 4 + c] -= k * o[i * 4 + c]; } }
	}
	return new Float32Array(o);
}
