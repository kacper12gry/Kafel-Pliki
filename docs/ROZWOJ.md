# Kafel Pliki – dla programistów

## Kod

| Plik | Co robi |
|---|---|
| `src/fileops.*` | kopiowanie, przenoszenie, kosz, usuwanie, archiwa, cofanie – w osobnym wątku; zasady bezpieczeństwa danych na początku nagłówka |
| `src/taskbarprogress.*` | postęp kopiowania na ikonie paska zadań (sygnał `com.canonical.Unity.LauncherEntry`: Kafel, Plasma) |
| `src/foldermodel.*` | zawartość katalogu, odświeżanie (inotify), sortowanie, filtr, szukanie, zaznaczenie |
| `src/apps.*` | programy i domyślne programy (`.desktop`, `mimeapps.list`), uruchamianie |
| `src/places.*` | panel boczny, dyski (`/proc/self/mountinfo`), ulubione, okruszki ścieżki |
| `src/shell.*` | schowek, teksty, właściwości |
| `src/folderlook.*` | kolor i symbol katalogu wybrane przez użytkownika (atrybut `user.kafel.folder` samego katalogu) |
| `Button.tip`, `Accessible.*` w `qml/` | podpowiedzi i nazwy dla czytnika ekranu; sprawdza je `scripts/test-accessibility.sh` w Kaflu |
| `src/thumbs.*` | miniatury obrazów, filmów (ffmpeg) i PDF (pdftoppm) ze wspólną pamięcią `~/.cache/thumbnails` |
| `qml/` | okno; `Pane.qml` – panel z historią i kartami (są dwa, `win.pane` to aktywny), `FileView.qml` – mysz, dotyk i klawiatura |

Wspólne komponenty, ikony i odczyt wyglądu dopisuje się w Kafel-Ui, nie tutaj. Komentarze i napisy w kodzie po polsku;
angielskie tłumaczenie w `i18n/en.json` (zasady: README w Kafel-Ui, braków pilnuje test `i18n`). Język jak w Kaflu: Ustawienia → Język i region.

Nośniki i partycje dysków wbudowanych (montowanie, hasło, wysuwanie) obsługuje `Disks` z Kafel-Ui, wspólne z zasobnikiem Kafla. Telefony i aparaty
montuje program `kafel-mtp` z Kafla; bez niego nie ma ich na liście. Miniatury zdjęć i filmów daje sam telefon,
bez pobierania plików, a postęp kopiowania na telefon liczy to, co naprawdę zostało wysłane. Formatowanie i zmiany partycji otwierają Zarządzanie partycjami KDE.

Budowa (`src/terminal/`): `screen.*` – sekwencje sterujące, siatka znaków, historia; `ptyprocess.*` – program na pseudoterminalu; `painter.*` –
rysowanie (ramki i bloki własne, stykają się bez przerw); `terminal.*` – klawisze, mysz, zaznaczenie. Test `tst_terminal` porównuje też losowe
sekwencje z `tmux`, jeśli jest (inne losowanie: `KAFEL_SEED=7`).

## Budowanie

`scripts/build.sh` buduje do `build-host/` i puszcza testy. Kafel-Ui bierze z katalogu obok, inne miejsce: `-DKAFEL_UI_DIR=…`; gdy go nie ma, CMake pobiera je z GitHuba.

## Testy

`ctest --test-dir build-host` – wyłącznie w tymczasowym katalogu domowym (`tests/home.h`), z podstawioną listą dysków
(`KAFEL_PLIKI_MOUNTINFO`), żeby nie ruszyć prawdziwych koszy. `tst_ui` obsługuje prawdziwe okno
myszą, klawiaturą i dotykiem (`KAFEL_PLIKI_SHOTS=/katalog` zapisuje zrzuty), `tst_diskui` – panel nośników na atrapie UDisks2. `scripts/test-drag.sh` – przeciąganie w Kaflu
na wirtualnym ekranie (kontener; wymaga kodu Kafla w `../Kafel`). `tst_chooser` – okno wyboru plików; `scripts/test-portal.sh` – to samo
przez prawdziwy xdg-desktop-portal i w prawdziwym Kaflu.
