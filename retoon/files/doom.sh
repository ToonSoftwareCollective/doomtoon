#!/bin/sh
# Doom on a Toon that runs ReToon. ReToon's screen is stopped while Doom
# runs and always started again afterwards; the heating control, the
# sensors and everything else go on. Nothing outside this folder is changed.
#
#   doom.sh start [full]   play (4:3, or stretched over the whole screen)
#   doom.sh stop           end the game
#   doom.sh status         running or not
#   doom.sh check          can it run here? starts nothing
#   doom.sh listen         wait for the DOOM app in ReToon (a bootscript)
#
# In the game: quit from the menu, or hold a finger on the screen for three
# seconds. Log: /tmp/doom.log
DIR=$(cd "$(dirname "$0")" && pwd)
MODEL='@MODEL@'
LOG=/tmp/doom.log
PID=/var/run/doom.pid
UI=/etc/init.d/S50toon-ui
SAVE=$DIR/save

running() { [ -s $PID ] && [ -d "/proc/$(cat $PID)" ] && grep -q doom.sh "/proc/$(cat $PID)/cmdline" 2>/dev/null; }

# ReToon keeps /mnt/data read-only: writable while Doom runs (saved games)
made_rw=
snd= radio=
PAUSE=/run/toon/bt-pause
OWNER=/run/toon/screen-owner
PIPE=/tmp/doom-sound
writable() {
	mkdir -p "$SAVE/savegames" 2>/dev/null && touch "$SAVE/.w" 2>/dev/null && { rm -f "$SAVE/.w"; return; }
	mount -o remount,rw /mnt/data && made_rw=1
	mkdir -p "$SAVE/savegames"
}

finish() {
	[ -n "$snd" ] && kill $snd 2>/dev/null
	[ -n "$radio" ] && kill $radio 2>/dev/null && rm -f $PAUSE
	rm -f $PID $PIPE
	if [ -n "$made_rw" ]; then
		sync
		# not while toon-update is writing its download there
		[ -d /run/toon/update.lock ] || mount -o remount,ro /mnt/data
	fi
	rm -f $OWNER
	$UI start
}

# Up to ReToon 1.119 a Toon 1's sound driver had debug interrupts on that
# nothing ended (0x008801a1 is their mask): Doom got 1 picture a second and
# the Toon left the network
old_sound() {
	grep -q "$(printf '\241\001\210')" "/lib/modules/$(uname -r)/kernel/sound/soc/fsl/snd-soc-fsl-ssi.ko"
}

# a Toon 2 has no sound card: SDL writes to a pipe, doomsnd plays it
sound() {
	export SDL_AUDIODRIVER=alsa
	if [ ! -x "$DIR/doomsnd" ]; then
		old_sound || return
		echo "doom.sh: this ReToon's sound driver takes all of the CPU: no sound"
		DOOM_ARGS="$DOOM_ARGS -nosound"
		return
	fi
	export SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=$PIPE SDL_DISKAUDIODELAY=0 PCSOUND_DRIVER=SDL
	v=$(sed -n 's/^volume=//p' /mnt/data/toon-os/config/sound.conf 2>/dev/null)
	rm -f $PIPE; mkfifo $PIPE
	"$DIR/doomsnd" $PIPE "${DOOM_VOLUME:-${v:-70}}" &
	snd=$!
	sleep 0.3
	kill -0 $snd 2>/dev/null || { echo "doom.sh: no sound"; snd=; SDL_AUDIODRIVER=dummy; }
}

# Pairing Bluetooth pads and keyboards from the DOOM app (Toon 2). Not when
# ReToon's bluetoothd is without its input part: they could not work.
pads() {
	[ -x "$DIR/doompad" ] || return
	while ! grep -q profiles/input /usr/libexec/bluetooth/bluetoothd; do
		mosquitto_pub -h 127.0.0.1 -r -t app/doom/pad -m '{"state":"none"}' && return
		sleep 5
	done
	while :; do
		mosquitto_sub -h 127.0.0.1 -R -t app/doom/pad/set | "$DIR/doompad" |
			mosquitto_pub -h 127.0.0.1 -r -l -t app/doom/pad
		sleep 5
	done
}

# The DOOM app sends "normal|full VOLUME" on the Toon's own broker
listen() {
	pads &
	while :; do
		mosquitto_pub -h 127.0.0.1 -r -t app/doom/state -m ready || { sleep 5; continue; }
		m=$(mosquitto_sub -h 127.0.0.1 -R -t app/doom/start -C 1) || { sleep 5; continue; }
		v=${m#* }
		case "$v" in ""|*[!0-9]*) v=15 ;; esac
		case "$m" in
		"full "*)	DOOM_VOLUME=$v "$0" start full ;;
		"normal "*)	DOOM_VOLUME=$v "$0" start ;;
		esac
	done
}

# toon-ui may have dimmed the screen: its normal brightness
bright() {
	b=$(sed -n 's/^brightness=//p' /mnt/data/toon-os/config/ui.conf 2>/dev/null)
	for f in /sys/class/backlight/*/brightness; do echo "${b:-80}" > "$f"; done
}

check() {
	tr '\000' '\n' < /proc/device-tree/compatible 2>/dev/null | grep -qx "$MODEL" ||
		{ echo "This Doom is for another Toon ($MODEL) with ReToon."; return 1; }
	[ -x $UI ] || { echo "ReToon's screen program is not here ($UI)."; return 1; }
	[ "$(cat /sys/class/graphics/fb0/bits_per_pixel 2>/dev/null)" = @BPP@ ] ||
		{ echo "The screen is not in the @BPP@-bit mode expected here."; return 1; }
	[ -f "$DIR/doom1.wad" ] || { echo "doom1.wad is missing in $DIR."; return 1; }
	return 0
}

# USB keyboards and game pads: on a Toon 1 ReToon has the drivers as modules
# (after 1.119), on a Toon 2 they are in the kernel
drivers() {
	[ ! -d /sys/module/usbhid ] || return
	modprobe usbhid 2>/dev/null || { echo "doom.sh: no USB drivers in this ReToon"; return; }
	sleep 2		# a pad needs a moment
}

play() {
	running && { echo "doom.sh: already running"; exit 0; }
	echo $$ > $PID
	trap finish EXIT
	child= stopped=
	trap 'stopped=1; [ -n "$child" ] && kill $child 2>/dev/null' TERM INT
	trap '' HUP
	drivers
	# a newer ReToon brings its screen back when this script is gone
	echo "$$ $(cat /proc/$$/comm)" 2>/dev/null > $OWNER
	$UI stop
	i=0
	while pidof toon-ui > /dev/null && [ $i -lt 50 ]; do usleep 100000; i=$((i + 1)); done

	# newer ReToons then show a shutdown picture, which draws over the game
	usleep 300000
	killall toon-splash 2>/dev/null
	c=/sys/class/vtconsole/vtcon1/bind
	[ ! -e $c ] || echo 0 > $c	# no text console over the game
	bright
	sound
	# a Toon 2's Bluetooth proxy gives way, so that a pad can connect (again)
	if [ -x "$DIR/doompad" ]; then
		while kill -0 $$ 2>/dev/null; do touch $PAUSE; sleep 60; done &
		radio=$!
	fi

	writable
	for f in default.cfg chocolate-doom.cfg; do
		[ -f "$SAVE/$f" ] || cp "$DIR/config/$f" "$SAVE/$f"
	done
	aspect=1; [ "$1" = full ] && aspect=0
	sed "s/^aspect_ratio_correct .*/aspect_ratio_correct          $aspect/" "$SAVE/chocolate-doom.cfg" > "$SAVE/new.cfg" &&
		mv "$SAVE/new.cfg" "$SAVE/chocolate-doom.cfg"

	# a Toon 1 has a sound card: Doom's own volume, 0 to 15
	if [ ! -x "$DIR/doomsnd" ] && [ -n "$DOOM_VOLUME" ]; then
		sed -i '/^sfx_volume /d' "$SAVE/default.cfg"
		echo "sfx_volume $(((DOOM_VOLUME * 15 + 99) / 100))" >> "$SAVE/default.cfg"
	fi

	[ -n "$stopped" ] && return	# stopped before it began
	export HOME="$SAVE" DOOM_FBDEV=/dev/fb0 SDL_VIDEODRIVER=evdev
	export SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1 SDL_NO_SIGNAL_HANDLERS=1
	# as important as ReToon's services: at a lower priority it stutters
	nice -n "${DOOM_NICE:-0}" "$DIR/doomrun" "$DIR/chocolate-doom" -iwad "$DIR/doom1.wad" \
		-config "$SAVE/default.cfg" -extraconfig "$SAVE/chocolate-doom.cfg" \
		-savedir "$SAVE/savegames" $DOOM_ARGS &
	child=$!
	wait $child
	r=$?
	# a signal to this script ends the wait early: wait for the game itself
	while kill -0 $child 2>/dev/null; do wait $child; r=$?; done
	echo "doom.sh: ended ($r)"
}

case "$1" in
start)
	running && { echo "Doom is already running."; exit 0; }
	check || exit 1
	# away from the SSH session, so that closing it does not end the game
	setsid "$0" play "$2" > $LOG 2>&1 < /dev/null &
	echo "Starting Doom (log: $LOG)."
	;;
play)	play "$2" ;;
stop)
	running || { echo "Doom is not running."; exit 0; }
	kill "$(cat $PID)"
	i=0
	while running && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
	running && { echo "Doom does not stop."; exit 1; }
	echo "Doom has stopped."
	;;
status)	running && echo running || echo stopped ;;
listen)	listen ;;
check)	check && echo "Doom can run here." ;;
*)	echo "usage: doom.sh start [full] | stop | status | check | listen" >&2; exit 2 ;;
esac
