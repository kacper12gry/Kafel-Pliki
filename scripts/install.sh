#!/bin/bash
# Instaluje Pliki, Zdjęcia, Edytor tekstu i Terminal do /usr/local: zależności, budowanie, instalacja. Ponowne uruchomienie jest bezpieczne.
# Użycie: scripts/install.sh [--update] [--no-deps] [-y]
#   --update   najpierw pobierz nowe wersje (git pull)     --no-deps  bez instalowania pakietów
#   -y         pakiety bez pytania                         sudo pyta o hasło tylko do pakietów i kopiowania plików
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
UPDATE=0 DEPS=1 YES=0
for a in "$@"; do case "$a" in --update) UPDATE=1 ;; --no-deps) DEPS=0 ;; -y) YES=1 ;; *) sed -n '2,5s/^# \?//p' "$0"; [ "$a" = --help ]; exit ;; esac; done
[ "$(id -u)" != 0 ] || { echo "Uruchom bez sudo / Run without sudo"; exit 1; }
GIT="${KAFEL_GIT:-https://github.com/kacper12gry}"
command -v git >/dev/null || { echo "Zainstaluj git / Install git"; exit 1; }
[ -d ../Kafel-Ui ] || git clone "$GIT/Kafel-Ui.git" ../Kafel-Ui
[ $UPDATE = 0 ] || [ ! -d ../Kafel-Ui/.git ] || git -C ../Kafel-Ui pull --ff-only -q || true         # instalator bierze listy z nowej wersji
[ -f ../Kafel-Ui/scripts/install-lib.sh ] || { echo "Stare ../Kafel-Ui / Outdated ../Kafel-Ui: git -C ../Kafel-Ui pull"; exit 1; }
. ../Kafel-Ui/scripts/install-lib.sh

if [ $UPDATE = 1 ]; then step "Nowe wersje" "New versions"; update_repo "$PWD/../Kafel-Ui"; update_repo "$PWD"; fi
if [ $DEPS = 1 ]; then step "Zależności" "Dependencies"; install_packages pliki $YES; fi
check_qt
step "Budowanie (kilka minut)" "Building (a few minutes)"
scripts/build.sh --no-tests
step "Instalacja" "Installing"
install_build build-host kafel-pliki
refresh_menus
V="$(sed -n 's/^project([^ ]* VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"      # nie z programu: bez ekranu (TTY) nie wstanie
say "Zainstalowano Kafel-Pliki $V: Pliki, Zdjęcia, Edytor tekstu, Terminal." \
    "Installed Kafel-Pliki $V: Files, Photos, Text Editor, Terminal."
