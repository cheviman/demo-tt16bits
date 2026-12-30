"""The package for a player: the disc maker with the demo's programs, in a zip.

Name:         package.py
Description:  usage: package.py --fullset <saturn-fullset> --sdl <SDL 3's folder> --picolibc <COPYING.picolibc> [--version V]. Out of build-maker/bin/Release and
              build/chase.kit it writes out/demo-tt16bits-<V>-win64.zip. It stops if the kit has a file that isn't one of the program's, or if a
              piece of the players' models (data/RUNNERS.BIN) is in any file of the package.
Version:      0.1.0
Created:      30-12-2026
Author:       Sebastian Toyos
"""
import argparse
import os
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KIT = ["A.BIN", "ABS.TXT", "BIB.TXT", "CPY.TXT", "IP.BIN"]
ROW = 64	# bytes in a row that say that a piece is the models'


def read(*path):
	with open(os.path.join(*path), "rb") as f:
		return f.read()


def with_models(files, models):
	"""The files with a row of the models in them, at any place."""
	rows = {models[at:at + ROW] for at in range(0, len(models) - ROW + 1, ROW) if len(set(models[at:at + ROW])) > 8}
	heads = {row[:8] for row in rows}
	return [name for name, data in files.items()
		if any(data[at:at + 8] in heads and data[at:at + ROW] in rows for at in range(len(data) - ROW + 1))]


def main():
	parser = argparse.ArgumentParser()
	for name in ("fullset", "sdl", "picolibc"):
		parser.add_argument("--" + name, required=True)
	parser.add_argument("--version", default="dev")
	args = parser.parse_args()
	kit, tool = os.path.join(ROOT, "build", "chase.kit"), os.path.join(ROOT, "build-maker", "bin", "Release")
	if sorted(os.listdir(os.path.join(kit, "cd"))) != KIT:
		sys.exit("the kit has what no kit has")
	files = {"saturn/cd/" + name: read(kit, "cd", name) for name in KIT}
	files["saturn/image.txt"] = read(kit, "image.txt")
	files["Demo TT16bits.exe"] = read(tool, "Demo TT16bits.exe")
	models = read(ROOT, "data", "RUNNERS.BIN")
	piece = files["saturn/cd/A.BIN"][:1001] + models[len(models) // 2:len(models) // 2 + 2 * ROW]
	if with_models({"control": piece}, models) != ["control"]:
		sys.exit("the check doesn't see a piece of the models")
	taken = with_models(files, models)
	if taken:
		sys.exit("the models are in " + ", ".join(taken))
	files.update({name: read(tool, name) for name in ("SDL3.dll", "font.bmp")})
	files["README.txt"] = read(ROOT, "maker", "README.txt").replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
	for name, path in (("Demo", (ROOT, "LICENSE")), ("SDL3", (args.sdl, "LICENSE.txt")), ("Kenney-Mini", (ROOT, "maker", "font.License.txt")),
	    ("Janus", (args.fullset, "LICENSE")), ("Janus-libyaul", (args.fullset, "sdk", "janus", "LICENSE")), ("picolibc", (args.picolibc,))):
		files["licenses/%s.txt" % name] = read(*path)
	os.makedirs(os.path.join(ROOT, "out"), exist_ok=True)
	path = os.path.join(ROOT, "out", "demo-tt16bits-%s-win64.zip" % args.version)
	with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
		for name in sorted(files):
			package.writestr("demo-tt16bits/" + name, files[name])
	print("%s: %d files, %.1f MB" % (path, len(files), os.path.getsize(path) / 1e6))


main()
