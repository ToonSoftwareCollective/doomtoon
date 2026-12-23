#!/bin/bash
# Builds Doom for a Toon that runs ReToon: out/doom-toon1.tar.gz or, with
# TOON=2, out/doom-toon2.tar.gz. Needs ReToon's Buildroot tree for that Toon,
# already built (compiler, ALSA, GLib); it is only read. Everything is built
# in ./build and ./build2. Sources that are not in DL yet are downloaded.
#
#   TOON=1|2 RETOON=<ReToon's Buildroot tree> DL=<download folder> ./build.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
TOON=${TOON:-1}
if [ "$TOON" = 2 ]; then
	RETOON=${RETOON:?is not set: the Buildroot tree of ReToon for a Toon 2}
	TARGET=arm-buildroot-linux-gnueabihf B=$HERE/build2 MODEL=quby,nxt-display BPP=32
	ALSA=(--disable-alsa) LIBS="m;dl;pthread;rt"
else
	RETOON=${RETOON:?is not set: the Buildroot tree of ReToon for a Toon 1}
	TARGET=arm-buildroot-linux-gnueabi B=$HERE/build MODEL=quby,toon1 BPP=16
	ALSA=(--enable-alsa --disable-alsa-shared) LIBS="asound;m;dl;pthread;rt"
fi
DL=${DL:-$HERE/dl}
STAGE=$B/stage
HOSTDIR=$RETOON/output/host
X=$HOSTDIR/bin/$TARGET-
LOG=$B/build.log
mkdir -p "$B"
: > "$LOG"
trap 'echo "build.sh: failed, see $LOG" >&2' ERR

. "$HERE/sources.sh"

rm -rf "$B"/{src,sdl2,mixer,doom,stage,wad,pack}
mkdir -p "$B"/{src,sdl2,mixer,stage,wad,pack/doom/{licenses,config}}
for f in sdl2/SDL2-2.30.12 sdl2_mixer/SDL2_mixer-2.6.3 chocolate-doom/chocolate-doom-3.1.1; do
	tar xf "$DL/$f.tar.gz" -C "$B/src"
done
DOOM=$(ls -d "$B"/src/chocolate-doom*)
for p in "$HERE"/patches/*.patch; do patch -s -p1 -d "$DOOM" < "$p"; done
for p in "$HERE"/patches/sdl2/*.patch; do patch -s -p1 -d "$B/src/SDL2-2.30.12" < "$p"; done
# SDL runs its sound thread at nice -20, before the heating control: normal
A=$B/src/SDL2-2.30.12/src/audio/SDL_audio.c
sed -i 's/SDL_SetThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL)/SDL_SetThreadPriority(SDL_THREAD_PRIORITY_NORMAL)/' "$A"
grep -q 'SDL_SetThreadPriority(SDL_THREAD_PRIORITY_NORMAL)' "$A"
# no thread that looks for new sound cards every few seconds
A=$B/src/SDL2-2.30.12/src/audio/alsa/SDL_alsa_audio.c
sed -i 's/^\(#define SDL_ALSA_HOTPLUG_THREAD\) 1$/\1 0/' "$A"
grep -q '^#define SDL_ALSA_HOTPLUG_THREAD 0$' "$A"
for p in "$HERE"/patches/sdl2_mixer/*.patch; do patch -s -p1 -d "$B/src/SDL2_mixer-2.6.3" < "$p"; done

FLAGS="-O2 -ffile-prefix-map=$B=."	# no folder names of this PC in the program
cross=(--host="$TARGET" --prefix="$STAGE" --disable-shared --enable-static
	CC="${X}gcc" AR="${X}ar" RANLIB="${X}ranlib" PKG_CONFIG="$HOSTDIR/bin/pkg-config" CFLAGS="$FLAGS")
echo "SDL2"
(cd "$B/sdl2" && ../src/SDL2-2.30.12/configure "${cross[@]}" \
	"${ALSA[@]}" --disable-pulseaudio --disable-jack --disable-pipewire \
	--disable-sndio --disable-esd --disable-arts --disable-nas --disable-oss \
	--disable-video-x11 --disable-video-wayland --disable-video-kmsdrm --disable-video-opengl \
	--disable-video-opengles --disable-video-vulkan --disable-libudev --disable-hidapi \
	--disable-dbus --disable-ime --disable-ibus --disable-fcitx --disable-haptic --disable-sensor &&
	make -j4 && make install) >> "$LOG" 2>&1
echo "SDL2_mixer"
(cd "$B/mixer" && ../src/SDL2_mixer-2.6.3/configure "${cross[@]}" --with-sdl-prefix="$STAGE" \
	--disable-sdltest --disable-music-cmd --disable-music-mod --disable-music-midi \
	--disable-music-ogg --disable-music-flac --disable-music-mp3 --disable-music-opus &&
	make -j4 && make install) >> "$LOG" 2>&1
echo "Chocolate Doom"
(cmake -S "$DOOM" -B "$B/doom" -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=arm \
	-DCMAKE_C_COMPILER="${X}gcc" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_C_FLAGS="$FLAGS" -DENABLE_SDL2_NET=Off \
	-DCMAKE_PROJECT_INCLUDE="$HERE/src/static-sdl.cmake" -DSTAGE="$STAGE" \
	"-DSDL_LIBS=$LIBS" &&
	make -C "$B/doom" -j4 chocolate-doom) >> "$LOG" 2>&1
"${X}gcc" -O2 -Wall -Wextra -Wno-unused-parameter -o "$B/doomrun" "$HERE/src/doomrun.c"

if [ "$TOON" = 2 ]; then
"${X}gcc" -O2 -Wall -Wextra -o "$B/doomsnd" "$HERE/src/doomsnd.c"
"${X}gcc" -O2 -Wall -Wextra -o "$B/doompad" "$HERE/src/doompad.c" $("$HOSTDIR/bin/pkg-config" --cflags --libs gio-2.0)
fi

echo "Package"
OUT=$B/pack/doom
unzip -p "$DL/doom-wad/doom19s.zip" 'DOOMS_19.[12]' > "$B/wad/doom.zip"
unzip -q -o -d "$B/wad" "$B/wad/doom.zip" DOOM1.WAD
install -m 0644 "$B/wad/DOOM1.WAD" "$OUT/doom1.wad"
install -m 0755 "$B/doom/src/chocolate-doom" "$B/doomrun" "$OUT/"
"${X}strip" "$OUT/chocolate-doom" "$OUT/doomrun"
[ "$TOON" = 1 ] || install -s --strip-program="${X}strip" -m 0755 "$B/doomsnd" "$B/doompad" "$OUT/"
install -m 0644 "$HERE"/files/*.cfg "$OUT/config/"
[ "$TOON" = 1 ] || install -m 0644 "$HERE"/files/toon2/*.cfg "$OUT/config/"
install -m 0644 "$HERE"/licenses/* "$OUT/licenses/"
[ "$TOON" = 1 ] || rm "$OUT/licenses/alsa-lib.txt"
sed "s/@MODEL@/$MODEL/; s/@BPP@/$BPP/" "$HERE/files/doom.sh" > "$OUT/doom.sh"
install -m 0755 "$HERE/files/install.sh" "$OUT/"
mkdir "$OUT/app"; install -m 0644 "$HERE"/files/app/* "$OUT/app/"
chmod 0755 "$OUT/doom.sh"
mkdir -p "$HERE/out"
tar -C "$B/pack" --owner=0 --group=0 -czf "$HERE/out/doom-toon$TOON.tar.gz" doom
ls -l "$HERE/out/doom-toon$TOON.tar.gz"
