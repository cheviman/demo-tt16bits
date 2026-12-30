"""Draws the chase's pictures: the sky, the road's tiles, the rings, the bombs, the sparks and the letters.

Name:         make_art.py
Description:  usage: make_art.py OUT_DIR [--sheet PICTURE.png]. Writes art.c and art.h. Every picture is made here by its arithmetic: none
              comes from a game. The characters are of 16 colours (code 0 isn't drawn) and the sky of 256.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos
"""
import math
import os
import random
import sys

SKY_WIDTH, SKY_HEIGHT, SKY_HORIZON = 512, 256, 128
FOG = (74, 44, 104)			# what the road fades to, the colour at the foot of the mountains
ROAD_SHADES = 8
RING_FRAMES = 8


def rgb(c):
	"""The VDP2's colour of 15 bits: blue on top."""
	r, g, b = (max(0, min(31, int(round(v * 31 / 255.0)))) for v in c)
	return b << 10 | g << 5 | r


def mix(a, b, t):
	return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def ramp(stops, t):
	for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
		if t <= t1:
			return mix(c0, c1, (t - t0) / (t1 - t0))
	return stops[-1][1]


def ridge(seed, low, high, waves):
	"""A mountain line that joins its own start after SKY_WIDTH dots."""
	r = random.Random(seed)
	parts = [(k, r.random() * math.tau, 1.0 / k ** 0.8) for k in waves]
	line = [sum(abs(math.sin(math.pi * k * x / SKY_WIDTH + p)) * w for k, p, w in parts) for x in range(SKY_WIDTH)]
	# Whole turns of |sin| only: an odd k joins too, for its sign is lost
	least, most = min(line), max(line)
	return [low + (high - low) * (v - least) / (most - least) for v in line]


def sky():
	colours = [(0, 0, 0)]
	index = {}

	def code(c):
		key = rgb(c)
		if key not in index:
			index[key] = len(colours)
			colours.append(c)
		return index[key]

	stops = [(0.0, (16, 12, 56)), (0.45, (52, 24, 100)), (0.75, (150, 48, 120)), (0.92, (244, 110, 96)), (1.0, (255, 176, 104))]
	bayer = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
	far, near = ridge(5, 14, 44, (3, 5, 9, 17, 31)), ridge(11, 4, 26, (2, 7, 13, 23, 41))
	r = random.Random(3)
	dots = [[0] * SKY_WIDTH for _ in range(SKY_HEIGHT)]
	for y in range(SKY_HEIGHT):
		for x in range(SKY_WIDTH):
			step = (bayer[y % 4][x % 4] / 16.0 - 0.5) / 28
			if y < SKY_HORIZON:
				c = ramp(stops, max(0, min(1, y / SKY_HORIZON + step)))
				up = SKY_HORIZON - y
				if up <= near[x]:
					c = mix((34, 18, 66), (62, 34, 92), 1 - up / 26.0)
				elif up <= far[x]:
					c = mix((78, 40, 112), (120, 58, 122), 1 - up / 44.0)
			else:
				down = (y - SKY_HORIZON) / float(SKY_HEIGHT - SKY_HORIZON)
				c = ramp([(0, (228, 116, 110)), (0.08, (132, 62, 124)), (0.3, (52, 40, 112)), (1, (14, 18, 66))], max(0, min(1, down + step)))
			dots[y][x] = code(tuple(int(v) & ~7 for v in c))
	for _ in range(150):			# the stars, fewer the lower
		x, y = r.randrange(SKY_WIDTH), int(r.random() ** 1.6 * 78)
		dots[y][x] = code((232, 232, 248) if r.random() < 0.4 else (152, 136, 200))
	for _ in range(420):			# the light on the water
		y = SKY_HORIZON + 2 + int(r.random() ** 1.7 * 122)
		wide = 2 + (y - SKY_HORIZON) // 9
		x = r.randrange(SKY_WIDTH)
		for k in range(wide):
			dots[y][(x + k) % SKY_WIDTH] = code((248, 152, 120) if y < SKY_HORIZON + 26 else (88, 72, 160))
	assert len(colours) <= 256, len(colours)
	return dots, colours


def road_tile():
	"""Two by two squares, 16 dots each way: codes 1 to 4 of one colour and 5 to 8 of the other."""
	out = [[0] * 16 for _ in range(16)]
	for y in range(16):
		for x in range(16):
			first = 1 if (x // 8 + y // 8) % 2 == 0 else 5
			u, v = x % 8, y % 8
			out[y][x] = first + (3 if u == 0 or v == 0 else 0 if u == 7 or v == 7 else 1 + ((u * 5 + v * 3) % 7 == 0))
	return out


def road_colours(shade):
	t = (shade / float(ROAD_SHADES - 1)) ** 1.3 * 0.82
	base = [(92, 52, 28), (132, 78, 40), (150, 92, 50), (196, 132, 76), (38, 62, 42), (58, 92, 58), (70, 108, 66), (112, 150, 92)]
	return [(0, 0, 0)] + [mix(c, FOG, t) for c in base] + [(0, 0, 0)] * 7


def edge_tile():
	"""The lane at each side of the road, with its lights."""
	out = [[1] * 16 for _ in range(16)]
	for y in range(16):
		for x in range(16):
			out[y][x] = 4 if x in (0, 15) else 3 if y < 8 else 2
	return out


def ring(frame):
	"""24 x 24: a hoop that turns, light on its upper left."""
	out = [[0] * 24 for _ in range(24)]
	turn = math.pi * frame / RING_FRAMES
	c, s = abs(math.cos(turn)), abs(math.sin(turn))
	for y in range(24):
		for x in range(24):
			px, py = (x - 11.5) / 11.0, (y - 11.5) / 11.0
			best = 0
			wide = max(c, 0.05)
			for rim in ((-0.10, 0.10) if s > 0.2 else (0.0,)):
				ox = px - rim * s
				outer, inner = math.hypot(ox / max(wide, 0.16), py), math.hypot(ox / max(wide * 0.66, 0.02), py / 0.68)
				if outer <= 1.0 and inner > 1.0:
					light = (-ox * 0.6 / max(wide, 0.3) - py) * 0.5 + 0.55 + (0.12 if rim < 0 else -0.05)
					best = max(best, 1 + int(max(0, min(0.99, light)) * 7))
			out[y][x] = best
	return out


RING_COLOURS = [(0, 0, 0), (104, 48, 0), (160, 80, 0), (208, 120, 0), (240, 160, 8), (255, 200, 32), (255, 232, 112), (255, 255, 224)] + [(0, 0, 0)] * 8


def bomb():
	"""32 x 32: a dark ball with spikes and a red light."""
	out = [[0] * 32 for _ in range(32)]
	for y in range(32):
		for x in range(32):
			px, py = x - 15.5, y - 15.5
			d = math.hypot(px, py)
			if d <= 10.5:
				nz = math.sqrt(max(0, 1 - (d / 10.5) ** 2))
				light = max(0, (-px * 0.45 - py * 0.65) / 10.5 + nz * 0.55)
				out[y][x] = 1 + int(min(0.99, light) * 6)
				if math.hypot(px, py + 0.5) <= 3.6:
					out[y][x] = 8 + (2 if math.hypot(px + 1, py + 1.6) < 1.5 else 1 if math.hypot(px, py + 0.5) < 2.6 else 0)
			else:
				a = math.atan2(py, px)
				near = abs((a / (math.pi / 4) + 0.5) % 1 - 0.5) * (math.pi / 4) * d
				if near < (15.8 - d) * 0.62:
					out[y][x] = 12 if near < 0.8 else 11
	return out


BOMB_COLOURS = [(0, 0, 0), (12, 12, 24), (28, 28, 48), (52, 52, 80), (84, 84, 120), (132, 132, 168), (200, 200, 232), (255, 255, 255),
	(136, 0, 16), (240, 24, 24), (255, 168, 136), (112, 112, 136), (208, 208, 224)] + [(0, 0, 0)] * 3


def burst(frame):
	"""32 x 32: four pictures of a blast."""
	out = [[0] * 32 for _ in range(32)]
	r = random.Random(40 + frame)
	size, hole = (7, 11, 14, 15.5)[frame], (0, 0, 6, 11)[frame]
	lobes = [(r.random() * math.tau, 0.78 + r.random() * 0.22) for _ in range(9)]
	for y in range(32):
		for x in range(32):
			px, py = x - 15.5, y - 15.5
			d, a = math.hypot(px, py), math.atan2(py, px)
			edge = size * max(w * (0.72 + 0.28 * max(0, math.cos(a - p))) for p, w in lobes)
			if hole <= d <= edge:
				out[y][x] = 1 + int(min(0.99, (d - hole) / max(edge - hole, 1)) * 5)
	return out


BURST_COLOURS = [(0, 0, 0), (255, 255, 240), (255, 240, 128), (255, 184, 40), (240, 96, 16), (152, 32, 24)] + [(0, 0, 0)] * 10


def flame(frame):
	out = [[0] * 16 for _ in range(16)]
	for y in range(16):
		for x in range(16):
			d = math.hypot((x - 7.5) / 7.5, (y - 7.5) / 7.5) * (1.0 if frame else 1.25)
			out[y][x] = 0 if d > 1 else 1 + int(d * 4.99)
	return out


FLAME_COLOURS = [(0, 0, 0), (255, 255, 255), (184, 248, 255), (96, 200, 255), (48, 112, 240), (40, 48, 168)] + [(0, 0, 0)] * 10


def shadow():
	return [[1 if math.hypot((x - 15.5) / 15.5, (y - 7.5) / 7.5) <= 1 else 0 for x in range(32)] for y in range(16)]


SHADOW_COLOURS = [(0, 0, 0), (8, 6, 20)] + [(0, 0, 0)] * 14

LETTER_WIDTH = 24


def letters():
	"""tools/font.txt's (make_font.py), Kenney's font: each letter, its width and its rows."""
	out = []
	with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "font.txt")) as f:
		lines = f.read().split("\n")
	at = 0
	while at < len(lines) and lines[at]:
		which, width = lines[at].split(" ")
		out.append((which, int(width), lines[at + 1:at + 14]))
		at += 14
	return out


def letter(width, rows):
	"""24 x 16: codes 2 to 6 from the top to the foot, 7 to 11 for the dots that are half of the letter, 12 for the light on top, 1 for the edge."""
	def on(x, y):
		return rows[y][x] if 0 <= y < len(rows) and 0 <= x < width else "."
	out = [[0] * LETTER_WIDTH for _ in range(16)]
	for y in range(16):
		for x in range(LETTER_WIDTH):
			u, v = x - 1, y - 1
			if on(u, v) != ".":
				shade = v * 5 // len(rows)
				out[y][x] = 7 + shade if on(u, v) == "o" else 12 if on(u, v - 1) == "." else 2 + shade
			elif any(on(u + i, v + j) != "." for i in (-1, 0, 1) for j in (-1, 0, 1)) or on(u - 1, v - 2) == "#":
				out[y][x] = 1
	return out


def letter_colours(edge, stops, light):
	full = [ramp(stops, k / 4.0) for k in range(5)]
	return [(0, 0, 0), edge] + full + [mix(c, edge, 0.42) for c in full] + [light] + [(0, 0, 0)] * 3


LETTER_COLOURS = letter_colours((40, 8, 32), [(0, (255, 240, 80)), (0.5, (255, 200, 0)), (1, (240, 104, 0))], (255, 255, 216))
DIGIT_COLOURS = letter_colours((40, 8, 32), [(0, (255, 255, 255)), (0.5, (224, 232, 255)), (1, (144, 160, 232))], (255, 255, 255))


def main():
	out = sys.argv[1]
	os.makedirs(out, exist_ok=True)
	pictures = [("ROAD", road_tile()), ("EDGE", edge_tile()), ("SHADOW", shadow()), ("BOMB", bomb())]
	pictures += [("RING%d" % i, ring(i)) for i in range(RING_FRAMES)] + [("BURST%d" % i, burst(i)) for i in range(4)]
	pictures += [("FLAME%d" % i, flame(i)) for i in range(2)] + [("LETTER%d" % i, letter(w, rows)) for i, (_, w, rows) in enumerate(letters())]
	palettes = [road_colours(s) for s in range(ROAD_SHADES)]
	edge = [(24, 20, 48), (248, 200, 72), (96, 60, 132), (255, 248, 200)]
	palettes += [[(0, 0, 0)] + [mix(c, FOG, (s / float(ROAD_SHADES - 1)) ** 1.3 * 0.82) for c in edge] + [(0, 0, 0)] * 11 for s in range(ROAD_SHADES)]
	names = ["RING", "BOMB", "BURST", "FLAME", "SHADOW", "LETTER", "DIGIT"]
	palettes += [RING_COLOURS, BOMB_COLOURS, BURST_COLOURS, FLAME_COLOURS, SHADOW_COLOURS, LETTER_COLOURS, DIGIT_COLOURS]
	dots, sky_colours = sky()

	data, table = bytearray(), []
	for name, p in pictures:
		while len(data) % 32:
			data.append(0)
		table.append((name, len(data), len(p[0]), len(p)))
		for row in p:
			data += bytes(row[x] << 4 | row[x + 1] for x in range(0, len(row), 2))
	while len(data) % 4:
		data.append(0)

	first = "/* tools/make_art.py's: don't edit. */\n"
	with open(os.path.join(out, "art.h"), "w", newline="\n") as f:
		f.write(first + "#pragma once\n\n#include <stdint.h>\n\n")
		f.write("typedef struct art_picture {\n\tuint16_t place;\t/* in 8 bytes */\n\tuint8_t width, height;\n} art_picture_t;\n\nenum {\n")
		f.write("".join("\tART_%s,\n" % n for n, *_ in table) + "\tART_PICTURES\n};\n")
		f.write("#define ART_LETTERS \"%s\"\n#define ART_RING_FRAMES %d\n" % ("".join(c for c, *_ in letters()), RING_FRAMES))
		f.write("#define ART_ROAD_SHADES %d\nenum {\n\tCOLOURS_ROAD,\n\tCOLOURS_EDGE = ART_ROAD_SHADES,\n\tCOLOURS_RING = 2 * ART_ROAD_SHADES,\n" % ROAD_SHADES)
		f.write("".join("\tCOLOURS_%s,\n" % n for n in names[1:]) + "\tCOLOURS_COUNT\n};\n")
		f.write("#define ART_SKY_WIDTH %d\n#define ART_SKY_HEIGHT %d\n#define ART_SKY_HORIZON %d\n" % (SKY_WIDTH, SKY_HEIGHT, SKY_HORIZON))
		f.write("#define ART_DOTS_SIZE %d\nextern const uint32_t art_dots[];\nextern const art_picture_t art_pictures[ART_PICTURES];\n" % len(data))
		f.write("/* The dots from a letter to the next one. */\nextern const uint8_t art_letter_steps[];\nextern const uint16_t art_colours[COLOURS_COUNT][16];\n/* The road's side, as RGB codes, by its shade. */\nextern const uint16_t art_wall_colours[ART_ROAD_SHADES];\nextern const uint16_t art_sky_colours[256];\nextern const uint32_t art_sky[];\n")

	def words(b):
		return "".join("\t" + ", ".join("0x%08X" % int.from_bytes(b[i:i + 4], "big") for i in range(k, min(k + 48, len(b)), 4)) + ",\n" for k in range(0, len(b), 48))
	with open(os.path.join(out, "art.c"), "w", newline="\n") as f:
		f.write(first + '#include "art.h"\n\nconst uint32_t art_dots[] = {\n' + words(data) + "};\nconst art_picture_t art_pictures[ART_PICTURES] = {\n")
		f.write("".join("\t{ %d, %d, %d },\n" % (at // 8, w, h) for _, at, w, h in table) + "};\nconst uint8_t art_letter_steps[] = { " + ", ".join(str(w + 2) for _, w, _ in letters()) + " };\nconst uint16_t art_colours[COLOURS_COUNT][16] = {\n")
		f.write("".join("\t{ " + ", ".join("0x%04X" % (0x8000 | rgb(c)) for c in p) + " },\n" for p in palettes) + "};\nconst uint16_t art_wall_colours[ART_ROAD_SHADES] = { ")
		f.write(", ".join("0x%04X" % (0x8000 | rgb(mix((44, 26, 74), FOG, (s / float(ROAD_SHADES - 1)) ** 1.3 * 0.82))) for s in range(ROAD_SHADES)) + " };\nconst uint16_t art_sky_colours[256] = {\n\t")
		f.write(", ".join("0x%04X" % (0x8000 | rgb(c)) for c in sky_colours) + "\n};\nconst uint32_t art_sky[] = {\n" + words(bytes(v for row in dots for v in row)) + "};\n")

	if "--sheet" in sys.argv:
		from PIL import Image
		sheet = Image.new("RGB", (SKY_WIDTH * 2, SKY_HEIGHT + 150), (90, 90, 90))
		for y in range(SKY_HEIGHT):
			for x in range(SKY_WIDTH * 2):
				sheet.putpixel((x, y), tuple(int(v) for v in sky_colours[dots[y][x % SKY_WIDTH]]))
		banks = {"ROAD": 0, "EDGE": 8, "RING": 16, "BOMB": 17, "BURST": 18, "FLAME": 19, "SHADOW": 20, "LETTER": 21}
		at, line = 4, SKY_HEIGHT + 4
		for name, p in pictures:
			colours = palettes[banks[name.rstrip("0123456789")]]
			if at + len(p[0]) * 2 > SKY_WIDTH * 2 - 4:
				at, line = 4, line + 70
			for y in range(len(p) * 2):
				for x in range(len(p[0]) * 2):
					if p[y // 2][x // 2]:
						sheet.putpixel((at + x, line + y), tuple(int(v) for v in colours[p[y // 2][x // 2]]))
			at += len(p[0]) * 2 + 4
		sheet.save(sys.argv[sys.argv.index("--sheet") + 1])


main()
