#!/bin/bash
# Udziały sieciowe bez dotykania sesji: prawdziwe kio-fuse na prywatnej magistrali z prywatnym XDG_RUNTIME_DIR, mały serwer
# WebDAV z hasłem na 127.0.0.1:18123, atrapa portfela i okno programu poza ekranem (tests/tst_network.cpp).
# Wymaga: build-host/, kio-fuse, python3-gobject. Użycie: scripts/test-network.sh [katalog-na-zrzuty]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
SHOTS="${1:-}"; [ -z "$SHOTS" ] || { mkdir -p "$SHOTS"; SHOTS="$(readlink -f "$SHOTS")"; }
[ -x /usr/libexec/kio-fuse ] || { echo "POMINIĘTO: brak kio-fuse"; exit 0; }
T="$(mktemp -d /tmp/kafel-pliki-siec.XXXXXX)" || exit 1; mkdir -p "$T/run" "$T/srv/Kat" "$T/services"; chmod 700 "$T/run"; echo ala > "$T/srv/a.txt"
clean() {       # tylko procesy i montowania tej próby
    for m in $(findmnt -rno TARGET | grep "^$T/"); do fusermount3 -u "$m" 2>/dev/null || fusermount3 -uz "$m"; done
    for p in $(pgrep -u "$(id -u)"); do { tr '\0' '\n' < "/proc/$p/environ" | grep -qx "XDG_RUNTIME_DIR=$T/run" && kill "$p"; } 2>/dev/null; done
    if findmnt -rno TARGET | grep -q "^$T/"; then echo "zostało montowanie w $T"; else rm -rf "$T"; fi
}
trap clean EXIT
printf '[D-BUS Service]\nName=org.kde.KIOFuse\nExec=/usr/libexec/kio-fuse -f\n' > "$T/services/f.service"
for n in kiod6 kpasswdserver6; do [ -e "/usr/share/dbus-1/services/org.kde.$n.service" ] && cp "/usr/share/dbus-1/services/org.kde.$n.service" "$T/services/"; done
cat > "$T/bus.conf" <<EOF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:tmpdir=$T/run</listen><servicedir>$T/services</servicedir>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
EOF
export SRV="$T/srv" T
env -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS XDG_RUNTIME_DIR="$T/run" HOME="$T" KAFEL_PLIKI_SHOTS="$SHOTS" KAFEL_PLIKI_NET=1 KAFEL_PLIKI_SRV="$SRV" \
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software dbus-run-session --config-file="$T/bus.conf" -- bash -c '
        python3 tests/dav.py "$SRV" 18123 "jan:sekret &?#a" > "$T/dav.log" 2>&1 & D=$!
        python3 tests/secrets.py "$T/portfel" > "$T/portfel.log" 2>&1 & P=$!
        sleep 1; timeout -k 5 70 build-host/tst_network; rc=$?
        [ "$(cat "$T/portfel" 2>/dev/null)" = "[]" ] || { echo "BŁĄD  portfel: $(cat "$T/portfel" "$T/portfel.log")"; rc=1; }
        kill $D $P; exit $rc' > "$T/out" 2>&1 < /dev/null
rc=$?
grep -E "^(FAIL|BŁĄD|PASS|Totals|SKIP|QWARN|   )|kafel-pliki:|ostrz" "$T/out"
[ $rc = 0 ] && echo "OK    udziały sieciowe" || { echo "BŁĄD  udziały sieciowe"; tail -5 "$T/dav.log"; }
exit $rc
