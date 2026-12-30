"""Draws the letters of tools/font.txt from Kenney's font.

Name:         make_font.py
Description:  usage: make_font.py kenvector_future.ttf. Needs Pillow, so what it writes is in the repository and the build doesn't need it. The font is
              Kenney's (www.kenney.nl), CC0: https://opengameart.org/content/kenney-fonts. Each letter is its name and its width in dots, and
              HEIGHT rows: "#" is all letter, "o" is half of it.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

LETTERS = "0123456789ACDEGHINOPRSTUY!"
HEIGHT, FINE, LEAN = 13, 16, 0.18	# dots, parts of a dot, and dots to the right for each one up

R_ROWS = [
	"..#########o.", "..##########o", "..##oooooo###", "..##......o##", ".o##......o##", ".o##oooooo##o", ".##########o.", ".########oo..",
	".##....o##o..", "o##.....o##o.", "o#o......o##.", "##o.......##o", "##.........##"]

font = ImageFont.truetype(sys.argv[1], 400)
top, foot = font.getbbox("H")[1], font.getbbox("H")[3]
font = ImageFont.truetype(sys.argv[1], round(400 * HEIGHT * FINE / (foot - top)))
top = font.getbbox("H")[1]
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "font.txt"), "w", newline="\n") as f:
	for which in LETTERS:
		left, _, right, _ = font.getbbox(which)
		wide = right - left
		big = Image.new("L", (wide + HEIGHT * FINE, HEIGHT * FINE), 0)
		ImageDraw.Draw(big).text((-left, -top), which, fill=255, font=font)
		# Narrower, and leant: a row's place is by how far it is from the foot
		narrow = 0.86
		leant = big.transform(big.size, Image.AFFINE, (1 / narrow, LEAN / narrow, -LEAN * HEIGHT * FINE / narrow, 0, 1, 0), Image.BILINEAR)
		dots = leant.resize((big.width // FINE, HEIGHT), Image.BOX)
		rows = ["".join("#" if dots.getpixel((x, y)) > 165 else "o" if dots.getpixel((x, y)) > 80 else "." for x in range(dots.width)) for y in range(HEIGHT)]
		# At this size the R's bar is an A's: it gets its bowl's corner and a leg that leaves from the middle.
		rows = R_ROWS if which == "R" else rows
		width = max(len(row.rstrip(".")) for row in rows)
		f.write("%s %d\n" % (which, width) + "".join(row[:width].ljust(width, ".") + "\n" for row in rows))
