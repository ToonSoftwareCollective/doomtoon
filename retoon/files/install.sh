#!/bin/sh
# Puts Doom on this Toon, with a DOOM app in ReToon to start it.
#   install.sh          install, or update (saved games are kept)
#   install.sh remove   take it off again
# Unpack doom-toon*.tar.gz in /tmp and run it from there.
# With TOON_APP set, ReToon's Apps tab runs this: ReToon then puts the app in
# place itself, restarts its screen, and shows our last line when we fail.
FROM=$(cd "$(dirname "$0")" && pwd)
TO=/mnt/data/doom
OS=/mnt/data/toon-os
BOOT=$OS/bootscripts/doom
SELF=/tmp/doom-remove.sh

fail() { echo "install.sh: $1" >&2; exit 1; }
rw() { mount -o remount,rw /mnt/data || fail "cannot write to /mnt/data"; trap ro EXIT; }
ro() {
	sync
	[ -d /run/toon/update.lock ] && return
	# busy for a moment while a program that was just replaced ends
	for i in 1 2 3 4 5; do mount -o remount,ro /mnt/data 2>/dev/null && return; sleep 1; done
}
listener() {
	# every listener and what it started, also one without a pid file
	for d in /proc/[0-9]*; do
		case "$(tr '\000' ' ' 2>/dev/null < "$d/cmdline")" in
		*"/doom/doom.sh listen "*|mosquitto_[ps]ub*" app/doom/"*|*/doom/doompad*) kill "${d#/proc/}" 2>/dev/null ;;
		esac
	done 2>/dev/null
	rm -f /var/run/bootscripts/doom.pid
}
screen() { [ -n "$TOON_APP" ] || /etc/init.d/S50toon-ui restart; }

[ -d $OS ] || fail "this is not a ReToon"
if [ "$1" = remove ]; then
	if [ "$FROM" = $TO ]; then	# a script can not delete itself and leave /mnt/data read-only
		cp $TO/install.sh $SELF && cd / && exec sh $SELF remove
		fail "cannot write to /tmp"
	fi
	[ "$0" != $SELF ] || rm -f $SELF
	[ ! -x $TO/doom.sh ] || [ "$($TO/doom.sh status)" = stopped ] || fail "Doom is running: stop it first"
	rw
	listener
	mosquitto_pub -h 127.0.0.1 -r -n -t app/doom/state
	mosquitto_pub -h 127.0.0.1 -r -n -t app/doom/pad
	rm -rf $TO $BOOT || fail "deleting failed"
	[ -n "$TOON_APP" ] || rm -rf $OS/apps/doom $OS/config/apps/doom.json
	screen
	echo "Doom is removed."
	exit 0
fi
[ "$FROM" != $TO ] || fail "run it from the unpacked package, not from $TO"
[ "$("$FROM/doom.sh" status)" = stopped ] || fail "Doom is running: stop it first"
m=$("$FROM/doom.sh" check) || fail "$m"
echo "$m"
rw
[ "$(df -k /mnt/data | awk 'END{print $(NF-2)}')" -gt 8000 ] || fail "not enough room on /mnt/data"
rm -rf $TO.new
mkdir -p $TO.new && cp -r "$FROM"/. $TO.new/ && rm -rf $TO.new/app $TO.new/save || { rm -rf $TO.new; fail "copying failed"; }
[ ! -d $TO/save ] || cp -r $TO/save $TO.new/save || { rm -rf $TO.new; fail "copying the saved games failed"; }
listener
rm -rf $TO && mv $TO.new $TO || fail "copying failed"
if [ -z "$TOON_APP" ]; then
	rm -rf $OS/apps/doom
	mkdir -p $OS/apps/doom && cp "$FROM"/app/* $OS/apps/doom/ || fail "copying the app failed"
fi
mkdir -p $OS/bootscripts && printf '#!/bin/sh\n# waits for the DOOM app\nexec %s/doom.sh listen\n' $TO > $BOOT &&
	chmod 755 $BOOT || fail "writing the bootscript failed"
mkdir -p /var/run/bootscripts	# as S90toon-bootscripts does at the next start
start-stop-daemon -S -q -b -m -p /var/run/bootscripts/doom.pid -x $BOOT
screen
echo "Doom is installed. Add an App card with DOOM to a page in the web interface."
