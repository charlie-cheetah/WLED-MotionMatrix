"""Turns the raw frames of preview.cpp into preview.gif (LED look)."""
import sys
from PIL import Image
raw, out = open(sys.argv[1], "rb").read(), sys.argv[2]
N, Z = 64 * 64 * 3, 5
mask = Image.new("L", (Z, Z), 0)
for y in range(Z):
    for x in range(Z):
        if (x - 2) ** 2 + (y - 2) ** 2 <= 5: mask.putpixel((x, y), 255)
grid = Image.new("L", (64 * Z, 64 * Z))
for y in range(64):
    for x in range(64): grid.paste(mask, (x * Z, y * Z))
black = Image.new("RGB", grid.size)
frames = [Image.composite(Image.frombytes("RGB", (64, 64), raw[i:i + N]).resize(grid.size, 0), black, grid).quantize(48, dither=0)
          for i in range(0, len(raw), N)]
frames[0].save(out, save_all=True, append_images=frames[1:], duration=40, loop=0, optimize=True)
print(len(frames), "frames")
