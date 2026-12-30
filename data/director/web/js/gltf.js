// Leitura de .glb: nos, malhas, materiais, imagens, esqueleto e animacoes. As malhas ficam na placa de video; o resto, em listas simples.
import { mmul, trs, untrs } from "./math.js";

const SIZE = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 }, BYTES = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 };
const ARRAY = { 5120: Int8Array, 5121: Uint8Array, 5122: Int16Array, 5123: Uint16Array, 5125: Uint32Array, 5126: Float32Array };
const KNOWN = ["KHR_lights_punctual", "KHR_materials_emissive_strength", "KHR_materials_unlit", "KHR_mesh_quantization"];

export async function readGlb(buffer, gl, most = 2048) {
	const v = new DataView(buffer);
	if (buffer.byteLength < 20 || v.getUint32(0, true) !== 0x46546c67) throw new Error("not a .glb");
	const n = v.getUint32(12, true), j = JSON.parse(new TextDecoder().decode(new Uint8Array(buffer, 20, n))), bin = 28 + n;
	const no = (j.extensionsRequired || []).filter(e => !KNOWN.includes(e));
	if (no.length) throw new Error("the model needs " + no.join(", ") + ", which this player does not read");
	const views = j.bufferViews || [], accs = j.accessors || [];

	const array = i => {      // um accessor como lista junta, na CPU
		const a = accs[i], b = views[a.bufferView], c = SIZE[a.type], T = ARRAY[a.componentType], step = b.byteStride || c * BYTES[a.componentType], at = bin + (b.byteOffset || 0) + (a.byteOffset || 0);
		if (step === c * BYTES[a.componentType]) return new T(at % BYTES[a.componentType] ? buffer.slice(at, at + a.count * step) : buffer, at % BYTES[a.componentType] ? 0 : at, a.count * c);
		const o = new T(a.count * c);
		for (let k = 0; k < a.count; k++) o.set(new T(buffer.slice(at + k * step, at + k * step + c * BYTES[a.componentType])), k * c);
		return o;
	};
	const onCard = new Map();
	const buf = (i, target) => { if (!onCard.has(i)) { const b = gl.createBuffer(); gl.bindBuffer(target, b); gl.bufferData(target, new Uint8Array(buffer, bin + (views[i].byteOffset || 0), views[i].byteLength), gl.STATIC_DRAW); onCard.set(i, b); } return onCard.get(i); };
	const attr = i => { const a = accs[i], b = views[a.bufferView]; return { buf: buf(a.bufferView, gl.ARRAY_BUFFER), size: SIZE[a.type], type: a.componentType, norm: !!a.normalized, step: b.byteStride || 0, at: a.byteOffset || 0 }; };

	const srgb = new Set();
	for (const m of j.materials || []) for (const t of [(m.pbrMetallicRoughness || {}).baseColorTexture, m.emissiveTexture]) if (t) srgb.add(j.textures[t.index].source);
	const pictures = await Promise.all((j.images || []).map(async im => {
		const b = views[im.bufferView], blob = new Blob([new Uint8Array(buffer, bin + (b.byteOffset || 0), b.byteLength)], { type: im.mimeType }), how = { premultiplyAlpha: "none", colorSpaceConversion: "none" };
		let p = await createImageBitmap(blob, how);
		if (Math.max(p.width, p.height) > most) { const k = most / Math.max(p.width, p.height), q = await createImageBitmap(blob, { ...how, resizeWidth: Math.max(1, Math.round(p.width * k)), resizeHeight: Math.max(1, Math.round(p.height * k)), resizeQuality: "high" }); p.close(); p = q; }
		return p;
	}));
	const aniso = gl.getExtension("EXT_texture_filter_anisotropic"), textures = pictures.map((p, i) => {
		const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t);
		gl.texImage2D(gl.TEXTURE_2D, 0, srgb.has(i) ? gl.SRGB8_ALPHA8 : gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, p); gl.generateMipmap(gl.TEXTURE_2D);
		gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); if (aniso) gl.texParameterf(gl.TEXTURE_2D, aniso.TEXTURE_MAX_ANISOTROPY_EXT, 4);
		p.close(); return t;
	});
	const tex = t => t ? textures[j.textures[t.index].source] : null;
	const material = (m = {}) => {
		const p = m.pbrMetallicRoughness || {}, x = m.extensions || {}, e = (x.KHR_materials_emissive_strength || {}).emissiveStrength || 1;
		return { base: p.baseColorFactor || [1, 1, 1, 1], metal: p.metallicFactor === undefined ? 1 : p.metallicFactor, rough: p.roughnessFactor === undefined ? 1 : p.roughnessFactor, glow: (m.emissiveFactor || [0, 0, 0]).map(c => c * e), bump: m.normalTexture ? m.normalTexture.scale === undefined ? 1 : m.normalTexture.scale : 0, cut: m.alphaMode === "MASK" ? m.alphaCutoff === undefined ? 0.5 : m.alphaCutoff : 0, blend: m.alphaMode === "BLEND", both: !!m.doubleSided, tBase: tex(p.baseColorTexture), tRough: tex(p.metallicRoughnessTexture), tNormal: tex(m.normalTexture), tGlow: tex(m.emissiveTexture), tShade: tex(m.occlusionTexture), name: m.name || "" };
	};
	const materials = (j.materials || []).map(material), plain = material();
	const meshes = (j.meshes || []).map(m => {
		const names = (m.extras || {}).targetNames || [], lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
		const parts = m.primitives.filter(p => (p.mode === undefined || p.mode === 4 || p.mode === 1) && p.attributes.POSITION !== undefined).map(p => {
			const A = p.attributes, vao = gl.createVertexArray(), acc = accs[A.POSITION]; gl.bindVertexArray(vao);
			const bind = (k, a) => { if (a === undefined) return; const x = attr(a); gl.bindBuffer(gl.ARRAY_BUFFER, x.buf); gl.enableVertexAttribArray(k); if (k === 5) gl.vertexAttribIPointer(k, x.size, x.type, x.step, x.at); else gl.vertexAttribPointer(k, x.size, x.type, x.norm, x.step, x.at); };
			bind(0, A.POSITION); bind(1, A.NORMAL); bind(2, A.TEXCOORD_0); bind(3, A.COLOR_0); bind(5, A.JOINTS_0); bind(6, A.WEIGHTS_0);
			const t = names.indexOf("draw"), pull = p.targets && t >= 0 && p.targets[t].POSITION; bind(7, pull === false ? undefined : pull);
			let count = acc.count, type = 0;
			if (p.indices !== undefined) { const x = accs[p.indices]; count = x.count; type = x.componentType; gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buf(x.bufferView, gl.ELEMENT_ARRAY_BUFFER)); }
			gl.bindVertexArray(null);
			for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], acc.min ? acc.min[k] : -1); hi[k] = Math.max(hi[k], acc.max ? acc.max[k] : 1); }
			return { vao, kind: p.mode === 1 ? gl.LINES : gl.TRIANGLES, count, type, at: p.indices !== undefined ? accs[p.indices].byteOffset || 0 : 0, mat: p.material === undefined ? plain : materials[p.material], skin: A.JOINTS_0 !== undefined, pull: pull !== undefined && pull !== false, color: A.COLOR_0 !== undefined };
		});
		const mid = lo.map((a, k) => (a + hi[k]) / 2);
		return { name: m.name || "", parts, mid, r: Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2, lo, hi };
	});
	const nodes = (j.nodes || []).map((x, i) => { const r = x.matrix ? untrs(x.matrix) : { t: x.translation || [0, 0, 0], q: x.rotation || [0, 0, 0, 1], s: x.scale || [1, 1, 1] }; return { i, name: x.name || "", mesh: x.mesh === undefined ? -1 : x.mesh, skin: x.skin === undefined ? -1 : x.skin, kids: x.children || [], up: -1, ...r, extras: x.extras || null, light: ((x.extensions || {}).KHR_lights_punctual || {}).light }; });
	for (const x of nodes) for (const k of x.kids) nodes[k].up = x.i;
	const order = [], walk = i => { order.push(i); nodes[i].kids.forEach(walk); };
	(((j.scenes || [])[j.scene || 0] || {}).nodes || nodes.filter(x => x.up < 0).map(x => x.i)).forEach(walk);
	const skins = (j.skins || []).map(s => ({ joints: s.joints, inv: s.inverseBindMatrices === undefined ? null : array(s.inverseBindMatrices) }));
	const clips = {};
	for (const a of j.animations || []) {
		const tracks = a.channels.filter(c => c.target.node !== undefined && c.target.path !== "weights").map(c => { const s = a.samplers[c.sampler]; return { node: c.target.node, path: c.target.path, time: array(s.input), value: array(s.output), hold: s.interpolation === "STEP", cubic: s.interpolation === "CUBICSPLINE" }; });
		clips[a.name] = { tracks, time: tracks.reduce((m, t) => Math.max(m, t.time[t.time.length - 1]), 0) };
	}
	return { nodes, order, meshes, skins, clips, lights: (((j.extensions || {}).KHR_lights_punctual || {}).lights || []) };
}

export function worlds(g, root, local = null) {      // matriz de cada no no mundo; local: {no: matriz} no lugar da de repouso
	const m = [];
	for (const i of g.order) { const x = g.nodes[i], l = local && local[i] || (x.rest || (x.rest = trs(x.t, x.q, x.s))); m[i] = mmul(x.up < 0 ? root : m[x.up], l); }
	return m;
}
