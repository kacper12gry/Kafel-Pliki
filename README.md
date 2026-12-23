# Kafel Pliki

Menedżer plików pulpitu [Kafel](https://github.com/kacper12gry/Kafel). C++ i Qt Quick, bez KIO, gio i Qt Quick Controls;
wygląd i kontrolki to `Kafel.Ui` – ten sam moduł, z którego składają się Ustawienia i powłoka.

## Budowanie

`Kafel.Ui` pochodzi z repozytorium Kafel-Ui: z katalogu obok (`../Kafel-Ui`, inny: `-DKAFEL_UI_DIR=…`), a gdy go nie ma, CMake
pobiera je z GitHuba.

```bash
scripts/build.sh                                # build-host/ + testy
sudo cmake --install build-host                 # /usr/local/bin/kafel-pliki i wpis w menu
```

## Klawisze

| | |
|---|---|
| Enter, Backspace / Alt+↑, Alt+← →, Alt+Home | otwórz, wyżej, wstecz i dalej, katalog domowy |
| Ctrl+L, Ctrl+F | wpisz ścieżkę, szukaj (pisanie zawęża listę, Enter szuka w podkatalogach) |
| Ctrl+C / X / V, Ctrl+Z | kopiuj, wytnij, wklej, cofnij (przeniesienie, zmianę nazwy, wyrzucenie do kosza) |
| Delete, Shift+Delete | do kosza, na zawsze (z pytaniem) |
| F2, Ctrl+Shift+N, Alt+Enter | zmień nazwę, nowy katalog, właściwości |
| Ctrl+T / W, Ctrl+Tab, środkowy przycisk | nowa karta, zamknij, następna; środkowy przycisk otwiera katalog w karcie w tle |
| F3, Tab | dwa panele / jeden, przejście do drugiego |
| Shift+F5, Shift+F6 | kopiuj / przenieś zaznaczone do drugiego panelu |
| Ctrl+1, Ctrl+2, Ctrl+plus / minus (kółko) | siatka, lista, wielkość ikon |
| Ctrl+H, Ctrl+N, F5 | ukryte pliki, nowe okno, odśwież |
| litery | skok do nazwy |

Przeciąganie w obrębie jednego dysku przenosi, na inny dysk i z innych programów kopiuje; Ctrl zawsze kopiuje.

## Kod

| Plik | Co robi |
|---|---|
| `src/fileops.*` | kopiowanie, przenoszenie, kosz, usuwanie, archiwa, cofanie – w osobnym wątku; zasady bezpieczeństwa danych na początku nagłówka |
| `src/foldermodel.*` | zawartość katalogu, odświeżanie (inotify), sortowanie, filtr, szukanie, zaznaczenie |
| `src/apps.*` | programy i domyślne programy (`.desktop`, `mimeapps.list`), uruchamianie |
| `src/places.*` | panel boczny, dyski (`/proc/self/mountinfo`), ulubione, okruszki ścieżki |
| `src/shell.*` | schowek, teksty, właściwości |
| `src/thumbs.*` | miniatury obrazów, filmów (ffmpeg) i PDF (pdftoppm) ze wspólną pamięcią `~/.cache/thumbnails` |
| `qml/` | okno; `Pane.qml` – panel z historią i kartami (są dwa, `win.pane` to aktywny), `FileView.qml` – mysz, dotyk i klawiatura |

Wspólne komponenty, ikony i odczyt wyglądu dopisuje się w Kafel-Ui, nie tutaj. Komentarze i napisy w kodzie po polsku;
angielskie tłumaczenie w `i18n/en.json` (zasady: README w Kafel-Ui, braków pilnuje test `i18n`). Język jak w Kaflu: Ustawienia → Język i region.

Nośniki (montowanie, hasło, wysuwanie) obsługuje `Disks` z Kafel-Ui, wspólne z zasobnikiem Kafla.

Programy opcjonalne: `ffmpeg`, `pdftoppm` (poppler-utils), `7z`, `zip`, `unzip`, `zstd`, `unrar`. Bez nich nie ma danej miniatury albo formatu.

## Testy

`ctest --test-dir build-host` – wyłącznie w tymczasowym katalogu domowym (`tests/home.h`), z podstawioną listą dysków
(`KAFEL_PLIKI_MOUNTINFO`), żeby nie ruszyć prawdziwych koszy. `tst_ui` obsługuje prawdziwe okno
myszą, klawiaturą i dotykiem (`KAFEL_PLIKI_SHOTS=/katalog` zapisuje zrzuty), `tst_diskui` – panel nośników na atrapie UDisks2. `scripts/test-drag.sh` – przeciąganie w Kaflu
na wirtualnym ekranie (kontener; wymaga kodu Kafla w `../Kafel`).

## Czego jeszcze nie ma

Archiwów z hasłem, udziałów sieciowych, okna wyboru plików dla innych programów (portal).
