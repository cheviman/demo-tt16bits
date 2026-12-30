"""Runs the disc in the headless emulator and leaves its pictures.

Name:         run.py
Description:  usage: run.py FRAME [FRAME...] [--input FILE.json]. One picture a frame, in out/; two runs at once, of idle priority. CHEVOZ is the
              emulator (chevoz_headless) and SATURN_BIOS your console's BIOS. Tells how many
              pictures the program made each second, from the frames' hashes of the longest run.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos
"""
import concurrent.futures
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BESIDE = os.path.dirname(ROOT)
EMULATOR = os.environ.get("CHEVOZ", os.path.join(BESIDE, "saturn-chevoz/build/chevoz_headless.exe"))
BIOS = os.environ.get("SATURN_BIOS", "bios.bin")
OUT = os.path.join(ROOT, "out")
STARTS = 900	# the program's first pictures


def run(frame, more):
	base = os.path.join(OUT, os.environ.get("BUILD", "") + "f%05d" % frame)
	command = [EMULATOR, os.path.join(ROOT, os.environ.get("BUILD", "build"), "chase.cue"), str(frame), BIOS, "--cart", "none", "--png", base + ".png", "--frame-hashes", base + ".hashes"]
	done = subprocess.run(command + more, capture_output=True, text=True, creationflags=getattr(subprocess, "IDLE_PRIORITY_CLASS", 0))
	return frame, done.returncode, done.stderr.strip().splitlines()[-2:]


def main():
	more = sys.argv[sys.argv.index("--input"):] if "--input" in sys.argv else []
	frames = [int(a) for a in sys.argv[1:] if a.isdigit()]
	os.makedirs(OUT, exist_ok=True)
	with concurrent.futures.ThreadPoolExecutor(2) as pool:
		for frame, code, words in pool.map(lambda f: run(f, more), frames):
			print(frame, code, *words)
	hashes = [line.split()[1] for line in open(os.path.join(OUT, os.environ.get("BUILD", "") + "f%05d.hashes" % max(frames)))]
	seconds = []
	for at in range(STARTS, len(hashes) - 59, 60):
		seconds.append(sum(a != b for a, b in zip(hashes[at - 1:at + 59], hashes[at:at + 60])))
	print("pictures a second:", seconds)


main()
