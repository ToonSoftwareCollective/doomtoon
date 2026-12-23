# The sources Doom is built from, for build.sh and source.sh: downloaded to DL
# when they are not there yet, and always checked.
fetched() {	# file, sha256, url
	if [ ! -f "$DL/$1" ]; then
		mkdir -p "$DL/${1%/*}"
		curl -fsSL -o "$DL/$1.part" "$3" && mv "$DL/$1.part" "$DL/$1"
	fi
	echo "$2  $DL/$1" | sha256sum -c --quiet
}
fetched sdl2/SDL2-2.30.12.tar.gz ac356ea55e8b9dd0b2d1fa27da40ef7e238267ccf9324704850d5d47375b48ea \
	https://www.libsdl.org/release/SDL2-2.30.12.tar.gz
fetched sdl2_mixer/SDL2_mixer-2.6.3.tar.gz 7a6ba86a478648ce617e3a5e9277181bc67f7ce9876605eea6affd4a0d6eea8f \
	https://www.libsdl.org/projects/SDL_mixer/release/SDL2_mixer-2.6.3.tar.gz
fetched chocolate-doom/chocolate-doom-3.1.1.tar.gz 1edcc41254bdc194beb0d33e267fae306556c4d24110a1d3d3f865717f25da23 \
	https://github.com/chocolate-doom/chocolate-doom/archive/refs/tags/chocolate-doom-3.1.1.tar.gz
fetched alsa-lib/alsa-lib-1.2.13.tar.bz2 8c4ff37553cbe89618e187e4c779f71a9bb2a8b27b91f87ed40987cc9233d8f6 \
	https://www.alsa-project.org/files/pub/lib/alsa-lib-1.2.13.tar.bz2
fetched doom-wad/doom19s.zip cacf0142b31ca1af00796b4a0339e07992ac5f21bc3f81e7532fe1b5e1b486e6 \
	http://www.jbserver.com/downloads/games/doom/misc/shareware/doom19s.zip
