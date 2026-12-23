# Kafel Pliki

Menedżer plików pulpitu [Kafel](https://github.com/kacper12gry/Kafel). C++ i Qt Quick, bez KIO, gio i Qt Quick Controls;
wygląd i kontrolki to `Kafel.Ui` – ten sam moduł, z którego składają się Ustawienia i powłoka.

## Budowanie

Kod Kafla musi leżeć obok (`../Kafel`), bo `Kafel.Ui` jest brane prosto z niego (`qml/ui`), bez kopii:

```bash
scripts/build.sh                                # build-host/ + testy
KAFEL_DIR=/inna/ścieżka scripts/build.sh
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
| Ctrl+1, Ctrl+2, Ctrl+H, Ctrl+N, F5 | siatka, lista, ukryte pliki, nowe okno, odśwież |
| litery | skok do nazwy |

Przeciąganie w obrębie jednego dysku przenosi, na inny dysk i z innych programów kopiuje; Ctrl zawsze kopiuje.

## Kod

| Plik | Co robi |
|---|---|
| `src/fileops.*` | kopiowanie, przenoszenie, kosz, usuwanie, cofanie – w osobnym wątku; zasady bezpieczeństwa danych na początku nagłówka |
| `src/foldermodel.*` | zawartość katalogu, odświeżanie (inotify), sortowanie, filtr, szukanie, zaznaczenie |
| `src/apps.*` | programy i domyślne programy (`.desktop`, `mimeapps.list`), uruchamianie |
| `src/places.*` | panel boczny, dyski (`/proc/self/mountinfo`), ulubione, okruszki ścieżki |
| `src/shell.*` | wygląd z `~/.config/kafel/system.json`, schowek, teksty, właściwości |
| `src/images.h` | ikony i miniatury |
| `qml/` | okno; `FileView.qml` – mysz, dotyk i klawiatura |

Komponenty wspólne z Kaflem dopisuje się w Kaflu (`qml/ui`), nie tutaj. Komentarze i komunikaty po polsku.

## Testy

`ctest --test-dir build-host` – wyłącznie w tymczasowym katalogu domowym (`tests/home.h`). `tst_ui` obsługuje prawdziwe okno
myszą, klawiaturą i dotykiem (`KAFEL_PLIKI_SHOTS=/katalog` zapisuje zrzuty). `scripts/test-drag.sh` – przeciąganie w Kaflu
na wirtualnym ekranie (kontener).

## Czego jeszcze nie ma

Kart i dwóch paneli, montowania i wysuwania dysków (robi to zasobnik Kafla), archiwów, miniatur filmów i PDF, udziałów
sieciowych, zmiany uprawnień, okna wyboru plików dla innych programów (portal). Kosz pokazuje tylko kosz konta: pliki
wyrzucone z pendrive’a leżą w koszu na nim.
