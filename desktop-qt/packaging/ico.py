# Junta os PNG do icone num .ico (o Windows aceita PNG dentro dele). Uso: python ico.py SAIDA.ico A.png B.png ...
import struct
import sys

out, files = sys.argv[1], sys.argv[2:]
imgs = [open(f, "rb").read() for f in files]
head, pos = struct.pack("<HHH", 0, 1, len(imgs)), 6 + 16 * len(imgs)
for b in imgs:
    w, h = struct.unpack(">II", b[16:24])
    head += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(b), pos)
    pos += len(b)
open(out, "wb").write(head + b"".join(imgs))
