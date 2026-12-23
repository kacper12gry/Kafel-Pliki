# Dołączany przez build.sh i build-host.sh: dwie kompilacje nigdy naraz, a procesów tyle, ile zmieści się w wolnej
# pamięci (ok. 1 GB na proces, 2 GB zostaje dla programów) – inaczej jądro zamyka np. karty przeglądarki.
exec 9> "${XDG_RUNTIME_DIR:-/tmp}/kafel-build.lock"
flock 9
JOBS=$(( $(awk '/^MemAvailable/ {print int($2 / 1048576)}' /proc/meminfo) - 2 ))
[ "$JOBS" -ge 1 ] || JOBS=1
[ "$JOBS" -le "$(nproc)" ] || JOBS="$(nproc)"
