#!/bin/bash
# Przeciąganie plików prawdziwą myszą w prawdziwym Kaflu (Xvfb w kontenerze, harness Kafla: scripts/test-headless.sh).
# Wymaga działającego kontenera „debian”, ../Kafel/build (Kafel: scripts/build.sh) i build/ tego projektu:
#   docker exec -u $(id -u) -w $PWD debian bash -c "cmake -S . -B build && cmake --build build -j2"
# Użycie: scripts/test-drag.sh [katalog-na-zrzuty]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
KAFEL_DIR="${KAFEL_DIR:-$PWD/../Kafel}"
T="$(mktemp -d /tmp/kafel-pliki-drag.XXXXXX)" || exit 1; OUT="${1:-$T/wynik}"; mkdir -p "$OUT" "$T/d/Cel"; OUT="$(readlink -f "$OUT")"
trap 'rm -rf "$T"' EXIT
for n in b c d e; do echo "$n" > "$T/d/$n.txt"; done
drag() { printf '%s\n' "down $1 $2" "sleep 0.2" "glide $1 $2 $(($1 + 20)) $(($2 + 10))" "sleep 0.7" "glide $(($1 + 20)) $(($2 + 10)) $3 $4" "sleep 0.3"; [ -n "${5:-}" ] && echo "shot $5"; echo up; echo "sleep 1"; }
{   # Cel: 449,145; pliki b…e co 137 px dalej (okno 1060 px na ekranie 1366×768)
    echo "run $PWD/build/kafel-pliki $T/d"; echo "sleep 3"
    drag 586 145 449 145 1-przeciaganie                                     # b.txt → Cel
    echo "sh ls $T/d $T/d/Cel | tr '\n' ' ' > $T/1"; echo "sleep 0.5"
    printf '%s\n' "move 586 145" "keydown ctrl"; drag 586 145 449 145; echo "keyup ctrl"      # Ctrl: c.txt kopiowany
    echo "sh ls $T/d $T/d/Cel | tr '\n' ' ' > $T/2"; echo "sleep 0.5"
    printf '%s\n' "click 723 145" "keydown ctrl" "click 860 145" "keyup ctrl"
    drag 723 145 449 145                                                    # zaznaczone d i e razem
    echo "sh ls $T/d $T/d/Cel | tr '\n' ' ' > $T/3"; echo "sleep 0.5"
    drag 1000 500 420 120 2-prostokat                                       # puste miejsce: prostokąt zaznaczenia, bez przenoszenia
    echo "shot 3-koniec"
    # dwa panele: po prawej Cel, f.txt przeciągnięty z lewego w puste miejsce prawego
    printf '%s\n' "sh echo f > $T/d/f.txt" "sleep 0.5" "key F3" "sleep 1" "click 868 181" "sleep 0.1" "click 868 181" "sleep 1.5"
    drag 716 181 1000 480 4-dwa-panele
    echo "sh ls $T/d $T/d/Cel | tr '\n' ' ' > $T/4"; echo "sleep 0.5"; echo "shot 5-koniec"
} | KAFEL_TEST_SCHEME=light "$KAFEL_DIR/scripts/test-headless.sh" "$OUT" > /dev/null 2>&1
rc=0
is() { local got; got="$(sed "s#$T/##g" "$T/$2" 2>/dev/null)"; if [ "$got" = "$3" ]; then echo "OK    $1"; else echo "BŁĄD  $1: $got"; rc=1; fi; }
is "przeciągnięcie na katalog przenosi"   1 "d: Cel c.txt d.txt e.txt  d/Cel: b.txt "
is "z Ctrl kopiuje"                       2 "d: Cel c.txt d.txt e.txt  d/Cel: b.txt c.txt "
is "całe zaznaczenie naraz"               3 "d: Cel c.txt  d/Cel: b.txt c.txt d.txt e.txt "
is "z panelu do panelu przenosi"        4 "d: Cel c.txt  d/Cel: b.txt c.txt d.txt e.txt f.txt "
grep -E "TypeError|ReferenceError|Cannot assign|qrc:" "$OUT/clients.log" && { echo "BŁĄD  błędy QML"; rc=1; }
exit $rc
