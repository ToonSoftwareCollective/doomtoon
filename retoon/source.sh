#!/bin/bash
# Packs the complete source for a release: out/doom-source.tar.gz. This folder,
# the original sources, and Buildroot's patches for alsa-lib (linked into the
# Toon 1 version).
#
#   RETOON=<ReToon's Buildroot tree> DL=<download folder> ./source.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
RETOON=${RETOON:?is not set: a Buildroot tree of ReToon}
DL=${DL:-$HERE/dl}
. "$HERE/sources.sh"
S=$HERE/build/source/doom-source
rm -rf "$S"
mkdir -p "$S/dl"/{sdl2,sdl2_mixer,chocolate-doom,alsa-lib,doom-wad} "$S/alsa-lib-buildroot" "$HERE/out"
cp -r "$HERE"/{README.md,build.sh,source.sh,sources.sh,files,licenses,patches,src} "$S/"
for f in sdl2/SDL2-2.30.12.tar.gz sdl2_mixer/SDL2_mixer-2.6.3.tar.gz chocolate-doom/chocolate-doom-3.1.1.tar.gz \
	alsa-lib/alsa-lib-1.2.13.tar.bz2 doom-wad/doom19s.zip; do cp "$DL/$f" "$S/dl/$f"; done
cp "$RETOON"/package/alsa-lib/{*.patch,alsa-lib.mk} "$S/alsa-lib-buildroot/"
tar -C "${S%/*}" --owner=0 --group=0 -czf "$HERE/out/doom-source.tar.gz" doom-source
ls -l "$HERE/out/doom-source.tar.gz"
