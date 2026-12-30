"""実機の画面の見本をシリアルで受け取り、PNGに並べる。書き込みはしない。
使い方: /opt/homebrew/Cellar/esptool/5.7.0/libexec/bin/python tools/screens.py ポート 出力.png [文字列]
文字列の既定は 012347s。x を含めると記録のCSVも表示する。"""
import struct
import sys
import time
import zlib

import serial

port, out = sys.argv[1], sys.argv[2]
keys = sys.argv[3] if len(sys.argv) > 3 else "012347s"
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = port, 115200, 0.3, False, False
s.open()
images = []


def collect(end, limit):
    lines, t = [], time.time()
    while time.time() - t < limit:
        l = s.readline().decode("utf8", "replace").strip()
        if l:
            lines.append(l)
        if l.startswith(end):
            return lines
    return lines


# 開いた拍子に再起動することがあるので、起動ログを待つ
print("\n".join(l for l in collect("[never]", 6) if l.startswith("[")))
def grab(k):
    """画面を1枚受け取る。途中にほかのログが混ざって壊れていたら None。"""
    s.write(k.encode())
    px, w, h = b"", 0, 0
    try:
        for l in collect("IMG:end", 15):
            if l.startswith("IMG:begin"):
                w, h = map(int, l.split()[1:])
            elif l.startswith("IMG:") and not l.startswith("IMG:end"):
                d = bytes.fromhex(l[4:])
                px += b"".join(bytes([d[i + 1]]) * d[i] for i in range(0, len(d), 2))
    except (ValueError, IndexError):
        return None
    return (w, h, px) if w and len(px) == w * h else None


for k in keys:
    if k == "x":
        s.write(b"x")
        print("\n".join(collect("CSV:end", 5)))
        continue
    for _ in range(3):
        s.reset_input_buffer()
        img = grab(k)
        if img:
            break
    print(k, "ok" if img else "failed")
    if not img:
        sys.exit("画面を受け取れませんでした: " + k)
    images.append(img)

cols = 3
W, H = 320, 240
rows = (len(images) + cols - 1) // cols
rgb = bytearray(W * cols * H * rows * 3)
for n, (w, h, px) in enumerate(images):
    ox, oy = n % cols * W, n // cols * H
    for y in range(h):
        for x in range(w):
            c = px[y * w + x]
            o = ((oy + y) * W * cols + ox + x) * 3
            rgb[o:o + 3] = bytes([(c >> 5) * 255 // 7, (c >> 2 & 7) * 255 // 7, (c & 3) * 85])
raw = b"".join(b"\0" + bytes(rgb[y * W * cols * 3:(y + 1) * W * cols * 3]) for y in range(H * rows))
chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
with open(out, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W * cols, H * rows, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
