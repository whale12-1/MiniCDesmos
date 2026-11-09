"""Генерирует res/app.ico (16, 24, 32, 48, 64, 256 px) без сторонних библиотек.

Рисунок: светлая карточка с сеткой, осями и двумя кривыми (синусоида и парабола).
Сглаживание — суперсэмплинг 4x4.
"""
import math
import struct
import sys
import zlib
from pathlib import Path


def render(n):
    ss = 4
    N = n * ss
    img = [[(0, 0, 0, 0)] * n for _ in range(n)]
    r = 0.18 * N  # скругление
    pad = 0.04 * N

    def inside_card(x, y):
        x0, y0, x1, y1 = pad, pad, N - pad, N - pad
        cx = min(max(x, x0 + r), x1 - r)
        cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r and x0 <= x <= x1 and y0 <= y <= y1

    def sine(x):  # x, y в долях карточки 0..1
        return 0.5 - 0.27 * math.sin((x - 0.5) * 2 * math.pi * 1.15)

    def parab(x):
        return 0.86 - 2.6 * (x - 0.5) ** 2

    lw = max(0.055 * N, 1.6 * ss)
    out = []
    for py in range(n):
        row = []
        for px in range(n):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(ss):
                for sx in range(ss):
                    x = px * ss + sx + 0.5
                    y = py * ss + sy + 0.5
                    if not inside_card(x, y):
                        continue
                    u = (x - pad) / (N - 2 * pad)
                    v = (y - pad) / (N - 2 * pad)
                    col = (255, 255, 255)
                    # сетка
                    if n >= 32:
                        g = 0.125
                        if min(abs((u / g) - round(u / g)), abs((v / g) - round(v / g))) * g * (N - 2 * pad) < 0.5 * ss:
                            col = (226, 232, 240)
                    # оси
                    if abs(u - 0.5) * (N - 2 * pad) < 0.025 * N or abs(v - 0.5) * (N - 2 * pad) < 0.025 * N:
                        col = (71, 85, 105)
                    # кривые: расстояние по вертикали с учётом наклона
                    for f, c in ((parab, (220, 38, 38)), (sine, (37, 99, 235))):
                        h = 1e-3
                        d = (f(u + h) - f(u - h)) / (2 * h)
                        dist = abs(v - f(u)) / math.sqrt(1 + d * d) * (N - 2 * pad)
                        if dist < lw / 2:
                            col = c
                    acc[0] += col[0]
                    acc[1] += col[1]
                    acc[2] += col[2]
                    acc[3] += 255
            cnt = ss * ss
            a = acc[3] / cnt
            if a > 0:
                k = 255.0 / acc[3] * cnt / cnt
                rgb = tuple(int(round(acc[i] / (acc[3] / 255.0))) for i in range(3))
            else:
                rgb = (0, 0, 0)
            row.append((rgb[0], rgb[1], rgb[2], int(round(a))))
        out.append(row)
    # рамка карточки
    return out


def bmp_entry(px):
    n = len(px)
    hdr = struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    data = bytearray()
    for y in range(n - 1, -1, -1):
        for x in range(n):
            r, g, b, a = px[y][x]
            data += bytes((b, g, r, a))
    mask_row = ((n + 31) // 32) * 4
    data += bytes(mask_row * n)
    return hdr + bytes(data)


def png_entry(px):
    n = len(px)
    raw = bytearray()
    for y in range(n):
        raw.append(0)
        for x in range(n):
            raw += bytes(px[y][x])

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def main(path):
    sizes = [16, 24, 32, 48, 64, 256]
    blobs = []
    for s in sizes:
        px = render(s)
        blobs.append(png_entry(px) if s == 256 else bmp_entry(px))
    out = struct.pack("<HHH", 0, 1, len(sizes))
    off = 6 + 16 * len(sizes)
    for s, b in zip(sizes, blobs):
        out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(b), off)
        off += len(b)
    for b in blobs:
        out += b
    Path(path).write_bytes(out)
    print(f"{path}: {len(out)} bytes")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "res/app.ico")
