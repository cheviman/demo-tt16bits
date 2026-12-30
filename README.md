# demo-tt16bits

[![Made with Janus](https://img.shields.io/badge/Sega_Saturn-made_with_Janus-2b4c9b)](https://github.com/cheviman/saturn-fullset)
[![Tested on chevoz](https://img.shields.io/badge/tested_on-chevoz-e07a1f)](https://github.com/cheviman/saturn-chevoz)

A short chase in 3D for the Sega Saturn: Sonic and Tails seen from behind, on a raised road over the sea, after a raider that drops bombs. It is a
small fan demo inspired by the special stage of [Noah Copeland](https://x.com/NoahNCopeland)'s Sonic Triple Trouble 16-Bit, made to see what one
like it would be on the console. **Nothing of his game is in it, and he has no part in it**: the course, the rules, the pictures and the raider are
the demo's own.

![Sonic and Tails run after the raider](docs/chase.png)

- It plays by itself until you press a button, and START gives it back. Left and right move; A, B or C jump.
- 320 x 224, with no RAM cartridge, at 60 pictures a second in [chevoz](https://github.com/cheviman/saturn-chevoz), our emulator. It has not been
  run on a console yet.
- It has no sound yet.

## Play it

The disc needs Sonic Mania's 3D models of Sonic and Tails, which are SEGA's and aren't here. A tool for Windows makes the disc on your computer with
the ones you download:

1. Download `demo-tt16bits-<version>-win64.zip` from the [releases](https://github.com/cheviman/demo-tt16bits/releases) and unzip it whole.
2. Download Sonic's and Tails's models from [The Models Resource](https://models.spriters-resource.com/pc_computer/sonicmania/): the `.zip`s with
   `SonicJog0.DAE` and `TailsJog0.DAE` in them. The tool has a button for the page.
3. Start `Demo TT16bits.exe` and drop the two `.zip`s on its window. If Windows says that it protected your PC: More info, Run anyway.
4. Make the disc. It leaves the folder `DemoTT16`, with a `.cue` and its `.iso`: open the `.cue` in an emulator with your own BIOS, copy the folder to
   an optical drive emulator (SAROO: `SAROO\ISO`), or burn it.

![The tool's window](docs/tool.png)

The disc has SEGA's models in it: it is yours alone, don't share it.

## Build

With [Janus](https://github.com/cheviman/saturn-fullset), our open SDK for the Sega Saturn. The road and the raider are drawn by its libmic3d on the
second SH-2, and the first one writes the players, the rings and the bombs as commands of its lists.

    cmake -S maker -B build-maker -DSATDISC=<Janus>/share/janus/disc -DSDL3_DIR=<SDL 3>/cmake     # the tool
    cmake --build build-maker --config Release
    "build-maker/bin/Release/Demo TT16bits" --runners <the models' folder> data/RUNNERS.BIN       # Sonic and Tails, for the build's own disc
    JANUS=<Janus> sh tools/build.sh                                                               # build/chase.cue
    cmake --build build --target chase_kit                                                        # the disc without them, for the package
    python tools/package.py --fullset <saturn-fullset> --sdl <SDL 3> --picolibc <COPYING.picolibc> --version <version>

The tool's disc and the build's are the same byte for byte with the same `SOURCE_DATE_EPOCH`.

## Credits

The code is under the BSD 3-Clause licence. The letters are Kenney's (www.kenney.nl), CC0: Kenney Future in the demo and Kenney Mini in the tool.

Sonic, Tails and Sega Saturn are SEGA's. This is a free fan demo, not affiliated with SEGA nor with the authors of Sonic Triple Trouble 16-Bit.
