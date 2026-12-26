"""Minimal PNG reading and writing for the sprite tools, Python stdlib only (zlib).

    img = read_png(path)            # Image(width, height, rgba: bytearray, top row first)
    write_png(path, img)

Reads 8-bit greyscale, grey+alpha, RGB, RGBA and palette PNGs (non-interlaced), always returning
RGBA8. Writes RGBA8.
"""
import struct
import zlib


class Image:
    def __init__(self, width, height, rgba=None):
        self.width = width
        self.height = height
        self.rgba = rgba if rgba is not None else bytearray(width * height * 4)

    def pixel(self, x, y):
        i = (y * self.width + x) * 4
        return tuple(self.rgba[i:i + 4])

    def set_pixel(self, x, y, c):
        i = (y * self.width + x) * 4
        self.rgba[i:i + 4] = bytes(c)

    def crop(self, x, y, w, h):
        out = Image(w, h)
        for row in range(h):
            s = ((y + row) * self.width + x) * 4
            out.rgba[row * w * 4:(row + 1) * w * 4] = self.rgba[s:s + w * 4]
        return out

    def paste(self, src, x, y):
        for row in range(src.height):
            d = ((y + row) * self.width + x) * 4
            self.rgba[d:d + src.width * 4] = src.rgba[row * src.width * 4:(row + 1) * src.width * 4]


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, palette, trns = 8, [], None, None
    width = height = depth = ctype = interlace = 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
    if depth != 8 or interlace:
        raise ValueError(f"{path}: only 8-bit non-interlaced PNGs are supported")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(b"".join(idat))
    stride = width * channels
    out = bytearray(width * height * 4)
    prev = bytearray(stride)
    pos = 0
    for y in range(height):
        f = raw[pos]
        line = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        bpp = channels
        if f == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif f == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                upleft = prev[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + _paeth(left, prev[i], upleft)) & 255
        o = y * width * 4
        if ctype == 6:
            out[o:o + width * 4] = line
        else:
            for x in range(width):
                if ctype == 0:
                    g = line[x]
                    px = (g, g, g, 255)
                elif ctype == 4:
                    px = (line[2 * x], line[2 * x], line[2 * x], line[2 * x + 1])
                elif ctype == 2:
                    px = (line[3 * x], line[3 * x + 1], line[3 * x + 2], 255)
                else:
                    idx = line[x]
                    a = trns[idx] if trns and idx < len(trns) else 255
                    px = (palette[3 * idx], palette[3 * idx + 1], palette[3 * idx + 2], a)
                out[o + 4 * x:o + 4 * x + 4] = bytes(px)
        prev = line
    return Image(width, height, out)


def write_png(path, img):
    rows = bytearray()
    stride = img.width * 4
    for y in range(img.height):
        rows.append(0)
        rows += img.rgba[y * stride:(y + 1) * stride]

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", img.width, img.height, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(rows), 9))
                + chunk(b"IEND", b""))
