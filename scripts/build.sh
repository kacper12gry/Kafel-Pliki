#!/bin/bash
# Kompilacja do build-host/ i testy (--no-tests: bez nich). Kafel-Ui najlepiej obok (../Kafel-Ui); inaczej CMake pobierze je z GitHuba
# Fedora:  sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel cmake gcc-c++
# Debian:  sudo apt install qt6-base-dev qt6-declarative-dev qml6-module-qtquick-shapes cmake g++
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
. scripts/build-jobs.sh        # jedna kompilacja naraz, tyle procesów, ile jest pamięci
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr/local -Wno-dev
cmake --build build-host -j"$JOBS"
[ "${1:-}" = --no-tests ] || ctest --test-dir build-host --output-on-failure -j4
echo "Gotowe: build-host/kafel-pliki  (instalacja: scripts/install.sh)"
