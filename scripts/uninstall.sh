#!/bin/bash
# Usuwa programy zainstalowane przez scripts/install.sh. Twoje pliki i ustawienia (~/.config/kafel) zostają.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -f ../Kafel-Ui/scripts/install-lib.sh ] || { echo "Brak ../Kafel-Ui / Missing ../Kafel-Ui"; exit 1; }
. ../Kafel-Ui/scripts/install-lib.sh
uninstall_files kafel-pliki build-host || die "Kafel-Pliki nie są zainstalowane" "Kafel-Pliki is not installed"
refresh_menus
