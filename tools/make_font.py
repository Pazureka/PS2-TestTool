#!/usr/bin/env python3
import os, freetype as ft
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
os.chdir(os.path.dirname(os.path.abspath(__file__)) + "/..")
with open("font.h", "w") as o:
    for name, size in (("small", 12), ("main", 15)):
        face = ft.Face(FONT); face.set_pixel_sizes(0, size)
        base = face.size.ascender >> 6; height = base + (-face.size.descender >> 6)
        data = []
        for ch in range(32, 127):
            face.load_char(chr(ch), ft.FT_LOAD_DEFAULT | ft.FT_LOAD_NO_BITMAP)
            ol = face.glyph.outline; px = py = start = 0
            data += [round(round(face.glyph.linearHoriAdvance / 1024) / 64), len(ol.contours)]
            for end in ol.contours:
                data.append(end + 1 - start)
                for i in range(start, end + 1):
                    x, y = ol.points[i][0], base * 64 - ol.points[i][1]
                    data += [(x - px) * 2 + (ol.tags[i] & 1), y - py]; px, py = x, y
                start = end + 1
        o.write("#define %s_LINE %d\nstatic const short %s_outline[%d] = {\n" % (name.upper(), height, name, len(data)))
        for i in range(0, len(data), 24): o.write(",".join(map(str, data[i:i+24])) + ",\n")
        o.write("};\n")
