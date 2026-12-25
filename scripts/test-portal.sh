#!/bin/bash
# Okno wyboru plików dla innych programów (portal FileChooser), bez dotykania sesji:
#   1. prawdziwy xdg-desktop-portal na prywatnej magistrali z prywatnym XDG_RUNTIME_DIR (okna poza ekranem),
#   2. prawdziwy Kafel w Xvfb (kontener „debian”): okno nad programem, wybór myszą, zapis klawiaturą.
# Obie części idą naraz. Wymaga: build-host/, xdg-desktop-portal, python3-gobject; do 2.: ../Kafel/build i build/.
# Użycie: scripts/test-portal.sh [katalog-na-zrzuty]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
KAFEL_DIR="$(readlink -f "${KAFEL_DIR:-$PWD/../Kafel}")"
T="$(mktemp -d /tmp/kafel-pliki-portal.XXXXXX)" || exit 1; OUT="${1:-$T/wynik}"; mkdir -p "$OUT" "$T/d/Kat"; OUT="$(readlink -f "$OUT")"
rm -f "$OUT/clients.log"           # harness dopisuje do starego
clean() {       # tylko procesy tej próby – po jej prywatnym XDG_RUNTIME_DIR
    for p in $(pgrep -u "$(id -u)"); do { tr '\0' '\n' < "/proc/$p/environ" | grep -qx "XDG_RUNTIME_DIR=$T/run" && kill "$p"; } 2>/dev/null; done
    rm -rf "$T"
}
trap clean EXIT
for n in a.txt b.txt c.bin; do echo x > "$T/d/$n"; done

service() { mkdir -p "$2"; printf '[D-BUS Service]\nName=org.freedesktop.impl.portal.desktop.kafel-pliki\nExec=%s --portal\n' "$1" > "$2/pliki.service"; }

xdp() {
    local X; X="$(ls /usr/libexec/xdg-desktop-portal /usr/lib/xdg-desktop-portal /usr/lib/*/xdg-desktop-portal 2>/dev/null | head -1)"
    [ -n "$X" ] || { echo "POMINIĘTO: brak xdg-desktop-portal"; return 0; }
    mkdir -p "$T/run" "$T/portals" "$T/home"; chmod 700 "$T/run"
    cp data/kafel-pliki.portal "$T/portals/"; cp "$KAFEL_DIR/data/kafel-portals.conf" "$T/portals/"        # przy XDG_DESKTOP_PORTAL_DIR konfiguracja też stamtąd
    service "$PWD/build-host/kafel-pliki" "$T/services"
    # własna magistrala tylko z tą usługą: bez portalu dokumentów i usług prawdziwej sesji
    cat > "$T/bus.conf" <<EOF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:tmpdir=$T/run</listen><servicedir>$T/services</servicedir>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
EOF
    env -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS XDG_RUNTIME_DIR="$T/run" HOME="$T/home" XDG_CONFIG_HOME="$T/home/.config" XDG_DATA_HOME="$T/home/.local/share" \
        XDG_CACHE_HOME="$T/home/.cache" XDG_CURRENT_DESKTOP=Kafel XDG_DESKTOP_PORTAL_DIR="$T/portals" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
        dbus-run-session --config-file="$T/bus.conf" -- bash -c "'$X' > '$OUT/xdp.log' 2>&1 & P=\$!; sleep 1.5; timeout 50 python3 tests/portal.py xdp; rc=\$?; grep -q \"Choosing kafel-pliki.portal.*deprecated\" '$OUT/xdp.log' && { echo 'BŁĄD  portal wybrany przez UseIn, nie przez kafel-portals.conf'; rc=1; }; kill \$P; exit \$rc"
}

kafel() {
    docker ps --format '{{.Names}}' 2>/dev/null | grep -qx "${CONTAINER:-debian}" && [ -x "$KAFEL_DIR/build/kafel" ] && [ -x build/kafel-pliki ] || { echo "POMINIĘTO: próba w Kaflu (kontener, build/)"; return 0; }
    local A="KAFEL_PLIKI_TEST_DIR=$T/d python3 $PWD/tests/portal.py ask" rc=0
    {
        echo "run $PWD/build/kafel-pliki --portal"
        echo "run $KAFEL_DIR/build/kafel-proto-test foreign-export Program $T/uchwyt"; echo "sleep 1.5"
        echo "sh $A open $T/otwarte wayland:\$(sed 's/^handle //' $T/uchwyt)"; echo "sleep 3"; echo "shot 1-otworz"
        echo "sh cp $T/stan.json $T/stan-otworz.json"
        echo "key ctrl+a"; echo "sleep 0.3"; echo "key Return"; echo "sleep 1.5"
        echo "sh $A save $T/zapisane"; echo "sleep 3"; echo "shot 2-zapisz"
        echo "type nowy"; echo "sleep 0.3"; echo "key Return"; echo "sleep 1.5"
        echo "sh $A save $T/zrezygnowane"; echo "sleep 3"; echo "key Escape"; echo "sleep 1.5"
    } | KAFEL_WM_STATE="$T/stan.json" KAFEL_TEST_SCHEME=light "$KAFEL_DIR/scripts/test-headless.sh" "$OUT" > /dev/null 2>&1
    is() { if grep -qF -- "$3" "$T/$2" 2>/dev/null; then echo "OK    $1"; else echo "BŁĄD  $1: $(cat "$T/$2" 2>/dev/null)"; rc=1; fi; }
    is "Kafel: wybrane dwa pliki tekstowe" otwarte "'uris': ['file://$T/d/a.txt', 'file://$T/d/b.txt']"
    is "Kafel: filtr wraca do programu" otwarte "'current_filter': ('Tekst', [(1, 'text/plain')])"
    is "Kafel: zapis pod wpisaną nazwą" zapisane "'uris': ['file://$T/d/nowy.txt']"
    is "Kafel: opcje programu wracają" zapisane "[('enc', 'l2'), ('ro', 'true')]"
    is "Kafel: Escape to rezygnacja" zrezygnowane "(1, {})"
    if python3 -c "import json,sys; w=json.load(open(sys.argv[1]))['windows']; sys.exit(not any(x['title']=='Okno testowe' and x['parent']=='Program' for x in w))" "$T/stan-otworz.json" 2>/dev/null
    then echo "OK    Kafel: okno stoi nad programem, który o nie prosił"; else echo "BŁĄD  Kafel: okno bez rodzica: $(cut -c1-3000 "$T/stan-otworz.json" 2>&1)"; rc=1; fi
    grep -E "TypeError|ReferenceError|Cannot assign|qrc:" "$OUT/clients.log" && { echo "BŁĄD  błędy QML"; rc=1; }
    return $rc
}

xdp > "$T/1.txt" 2>&1 & P1=$!
kafel > "$T/2.txt" 2>&1 & P2=$!
rc=0; wait $P1 || rc=1; wait $P2 || rc=1
cat "$T/1.txt" "$T/2.txt"
exit $rc
