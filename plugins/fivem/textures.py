"""Texturas do jogo sem programa externo: comprime em BC1/BC3 (DXT1/DXT5) com mipmaps, grava .dds e o <nome>.ytd.xml (formato XML do CodeWalker).
O .ytd binario sai depois, de tobinary/ ou do Sollumz no Windows. So numpy."""
import os
import struct
import numpy as np


def blocks(px):
    h, w = px.shape[:2]
    px = np.pad(px, ((0, -h % 4), (0, -w % 4), (0, 0)), mode="edge")
    h, w = px.shape[:2]
    return px.reshape(h // 4, 4, w // 4, 4, 4).swapaxes(1, 2).reshape(-1, 16, 4).astype(np.float32)


def rgb565(c):
    q = np.clip(np.rint(c * (31 / 255, 63 / 255, 31 / 255)), 0, (31, 63, 31)).astype(np.uint16)
    return q[:, 0] << 11 | q[:, 1] << 5 | q[:, 2]


def back(v):
    return np.stack([(v >> 11) * (255 / 31), (v >> 5 & 63) * (255 / 63), (v & 31) * (255 / 31)], 1).astype(np.float32)


def color(b):
    """pontas no eixo principal de cada bloco, depois o indice mais perto entre as 4 cores"""
    c = b[..., :3]
    mid = c.mean(1, keepdims=True)
    d = c - mid
    cov = np.einsum("nij,nik->njk", d, d)
    axis = np.ones((len(b), 3), np.float32) * (.9, 1, .8)
    for _ in range(6):
        axis = np.einsum("njk,nk->nj", cov, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-6)
    t = np.einsum("nij,nj->ni", d, axis)
    hi, lo = mid[:, 0] + axis * t.max(1, keepdims=True), mid[:, 0] + axis * t.min(1, keepdims=True)
    a, z = rgb565(hi), rgb565(lo)
    a, z = np.maximum(a, z), np.minimum(a, z)
    ca, cz = back(a), back(z)
    pal = np.stack([ca, cz, (2 * ca + cz) / 3, (ca + 2 * cz) / 3], 1)
    idx = ((c[:, :, None] - pal[:, None]) ** 2).sum(3).argmin(2).astype(np.uint32)
    idx[a == z] = 0
    bits = (idx << (2 * np.arange(16, dtype=np.uint32))).sum(1).astype(np.uint32)
    out = np.empty(len(b), np.dtype([("a", "<u2"), ("z", "<u2"), ("i", "<u4")]))
    out["a"], out["z"], out["i"] = a, z, bits
    return out


def alpha(b):
    v = b[..., 3]
    hi, lo = np.rint(v.max(1)).astype(np.uint8), np.rint(v.min(1)).astype(np.uint8)
    k = np.arange(1, 7, dtype=np.float32)
    pal = np.concatenate([hi[:, None], lo[:, None], ((7 - k) * hi[:, None] + k * lo[:, None]) / 7], 1).astype(np.float32)
    idx = np.abs(v[:, :, None] - pal[:, None]).argmin(2).astype(np.uint64)
    idx[hi == lo] = 0
    bits = (idx << (3 * np.arange(16, dtype=np.uint64))).sum(1).astype("<u8")
    out = np.zeros((len(b), 8), np.uint8)
    out[:, 0], out[:, 1] = hi, lo
    out[:, 2:] = bits.view(np.uint8).reshape(-1, 8)[:, :6]
    return out


def compress(px, has_alpha, step=65536):
    b, out = blocks(px), []
    for i in range(0, len(b), step):
        p = b[i:i + step]
        c = color(p)
        out.append(np.concatenate([alpha(p), c.view(np.uint8).reshape(-1, 8)], 1).tobytes() if has_alpha else c.tobytes())
    return b"".join(out)


def dds(path, px):
    """px: uint8 [altura, largura, 4], linha 0 em cima, lados em potencia de dois. Devolve (formato, mips)."""
    h, w = px.shape[:2]
    if w & (w - 1) or h & (h - 1):
        raise ValueError("%s is %d x %d: sides must be powers of two" % (path, w, h))
    has = bool((px[..., 3] < 255).any())
    levels, cur = [], px.astype(np.float32)
    while True:
        levels.append(compress(cur, has))
        ch, cw = cur.shape[:2]
        if min(ch, cw) <= 4:
            break
        q = cur.reshape(ch // 2, 2, cw // 2, 2, 4)
        a = q[..., 3:]
        s = a.sum((1, 3))
        rgb = np.where(s > 0, (q[..., :3] * a).sum((1, 3)) / np.maximum(s, 1e-6), q[..., :3].mean((1, 3)))      # cor pesada pelo alfa: sem franja escura
        cur = np.concatenate([rgb, s / 4], 2)
    head = struct.pack("<4s7I44x", b"DDS ", 124, 0x000A1007, h, w, len(levels[0]), 0, len(levels))
    head += struct.pack("<2I4s5I", 32, 4, b"DXT5" if has else b"DXT1", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x00401008, 0, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(head)
        for b in levels:
            f.write(b)
    return "D3DFMT_DXT5" if has else "D3DFMT_DXT1", len(levels)


def dictionary(folder, name, images):
    """images: {nome: px}. Grava <folder>/<name>.ytd.xml e <folder>/<name>/*.dds"""
    os.makedirs(os.path.join(folder, name), exist_ok=True)
    x = ['<?xml version="1.0" encoding="UTF-8"?>', "<TextureDictionary>"]
    for k in sorted(images):
        px = images[k]
        fmt, mips = dds(os.path.join(folder, name, k + ".dds"), px)
        x += [" <Item>", "  <Name>%s</Name>" % k, '  <Unk32 value="0" />', "  <Usage>DIFFUSE</Usage>", "  <UsageFlags>0</UsageFlags>", '  <ExtraFlags value="0" />',
              '  <Width value="%d" />' % px.shape[1], '  <Height value="%d" />' % px.shape[0], '  <MipLevels value="%d" />' % mips, "  <Format>%s</Format>" % fmt, "  <FileName>%s.dds</FileName>" % k, " </Item>"]
    x.append("</TextureDictionary>")
    with open(os.path.join(folder, name + ".ytd.xml"), "w") as f:
        f.write("\n".join(x) + "\n")


def read(path):
    """abre um .dds destes (nivel 0), para conferir o que foi gravado"""
    b = open(path, "rb").read()
    h, w = struct.unpack_from("<2I", b, 12)
    five = b[84:88] == b"DXT5"
    n = (h // 4) * (w // 4)
    raw = np.frombuffer(b, np.uint8, n * (16 if five else 8), 128).reshape(n, -1)
    c = raw[:, 8:] if five else raw
    e = c[:, :4].copy().view("<u2")
    i = c[:, 4:].copy().view("<u4")
    ca, cz = back(e[:, 0]), back(e[:, 1])
    pal = np.stack([ca, cz, (2 * ca + cz) / 3, (ca + 2 * cz) / 3], 1)
    out = np.full((n, 16, 4), 255, np.float32)
    out[..., :3] = np.take_along_axis(pal, (i >> (2 * np.arange(16, dtype=np.uint32)) & 3)[..., None].astype(int), 1)
    if five:
        hi, lo = raw[:, :1].astype(np.float32), raw[:, 1:2].astype(np.float32)
        k = np.arange(1, 7, dtype=np.float32)
        ap = np.concatenate([hi, lo, ((7 - k) * hi + k * lo) / 7], 1)
        bits = np.concatenate([raw[:, 2:8], np.zeros((n, 2), np.uint8)], 1).copy().view("<u8")
        out[..., 3] = np.take_along_axis(ap, (bits >> (3 * np.arange(16, dtype=np.uint64)) & np.uint64(7)).astype(int), 1)
    return out.reshape(h // 4, w // 4, 4, 4, 4).swapaxes(1, 2).reshape(h, w, 4)
