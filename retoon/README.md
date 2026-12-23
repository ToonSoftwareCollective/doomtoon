# Doom for ReToon

[Chocolate Doom](https://www.chocolate-doom.org/) with the shareware episode
of DOOM (1993), for a Toon 1 or Toon 2 that runs ReToon. It runs as an ordinary
program: no other kernel and no restart. ReToon's screen stops while Doom runs
and comes back afterwards; the heating control goes on.

## Install

In ReToon's web interface: Apps, DOOM, Install. Then add an App card with DOOM
to a page. Remove it in the same place; that also deletes the saved games.

By hand, over SSH, with the archive for your Toon in /tmp:

    cd /tmp && gunzip -c doom-toon1.tar.gz | tar x && sh doom/install.sh
    sh /mnt/data/doom/install.sh remove

## Play

Leave the game from its menu, or hold a finger on the screen for three seconds.

| Pad | Doom |
|---|---|
| Left stick | move, strafe |
| Right stick | turn |
| Right trigger (R2 / ZR) | fire; in the menu: select |
| Left trigger (L2 / ZL) | run |
| B | use, open doors; in the menu: back |
| LB / RB (L1 / R1, L / R) | previous / next weapon |
| Y (triangle, X on Switch) | automap |
| Start (Options, +) | menu |

- USB keyboards and game pads: ReToon has the drivers. On a Toon 1 that needs a
  ReToon newer than 1.119. Keyboard or game pad not working on a Toon 1? Restart
  ReToon once; if that does not help, unplug the Toon for 10 seconds.
- Bluetooth keyboards and game pads, Toon 2 only: pair them in the DOOM app,
  under Controllers. That button is only there when ReToon supports them.
- Sound effects only, no music. Toon 1: needs a ReToon newer than 1.119; on
  older ones the sound stays off, because its driver took all of the CPU.
  Toon 2: the buzzer.

Log: /tmp/doom.log. Settings and saved games: /mnt/data/doom/save.
Without the app: `/mnt/data/doom/doom.sh start` (or `start full`) and `stop`.

## Build

Needs the Buildroot tree of ReToon for that Toon, already built.

    TOON=1 RETOON=<tree for Toon 1> ./build.sh     # out/doom-toon1.tar.gz
    TOON=2 RETOON=<tree for Toon 2> ./build.sh     # out/doom-toon2.tar.gz
    RETOON=<either tree> ./source.sh               # out/doom-source.tar.gz

## Licences

The texts are in licenses/, and in every package.

- Chocolate Doom: GPL, version 2 or later. Our changes to it are in patches/.
- The programs and scripts here (src/, files/): the same licence.
- SDL2 and SDL2_mixer: zlib licence. Our changes: patches/sdl2/,
  patches/sdl2_mixer/ and a few lines in build.sh.
- alsa-lib, in the Toon 1 version: LGPL, version 2.1 or later.
- doom1.wad: id Software's shareware episode, unmodified and free of charge.

Each release has the complete source in doom-source.tar.gz.
