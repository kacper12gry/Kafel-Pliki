# Kafel Pliki

Programy pulpitu [Kafel](https://github.com/kacper12gry/Kafel). C++ i Qt Quick, bez KIO, gio i Qt Quick Controls;
wygląd i kontrolki to `Kafel.Ui` – ten sam moduł, z którego składają się Ustawienia i powłoka.

| Program | Polecenie | Co robi |
|---|---|---|
| [Pliki](#pliki) | `kafel-pliki` | menedżer plików, okno wyboru plików dla innych programów, ikony na pulpicie |
| [Zdjęcia](#zdjęcia) | `kafel-zdjecia` | przeglądarka zdjęć |
| [Edytor tekstu](#edytor-tekstu) | `kafel-edytor` | teksty i kod, w kartach |
| [Terminal](#terminal) | `kafel-terminal` | wiersz poleceń, w kartach |

Są w jednym repozytorium, bo Zdjęcia i Edytor korzystają z kodu Plików. Mają wspólny numer wersji (`project(… VERSION …)` w `CMakeLists.txt`),
taki jak wersja Kafla, z którą powstały. Widać go w oknie „O programie” (menu ⋯ albo menu widoku w Plikach) i po `--version`.

## Budowanie

`Kafel.Ui` pochodzi z repozytorium Kafel-Ui: z katalogu obok (`../Kafel-Ui`, inny: `-DKAFEL_UI_DIR=…`), a gdy go nie ma, CMake
pobiera je z GitHuba.

```bash
scripts/build.sh                                # build-host/ + testy
sudo cmake --install build-host                 # cztery programy w /usr/local/bin i wpisy w menu
```

## Pliki

### Klawisze

| | |
|---|---|
| Enter, Backspace / Alt+↑, Alt+← →, Alt+Home | otwórz, wyżej, wstecz i dalej, katalog domowy |
| Ctrl+L, Ctrl+F | wpisz ścieżkę, szukaj (pisanie zawęża listę, Enter szuka w podkatalogach) |
| Ctrl+C / X / V, Ctrl+Z | kopiuj, wytnij, wklej, cofnij (przeniesienie, zmianę nazwy, wyrzucenie do kosza) |
| Delete, Shift+Delete | do kosza, na zawsze (z pytaniem) |
| spacja | szybki podgląd: obraz, PDF, klatka filmu, tekst; strzałki – następny plik |
| F2, Ctrl+Shift+N, Alt+Enter | zmień nazwę (przy kilku zaznaczonych: zamiana tekstu albo numerowanie), nowy katalog, właściwości |
| Ctrl+T / W, Ctrl+Tab, środkowy przycisk | nowa karta, zamknij, następna; środkowy przycisk otwiera katalog w karcie w tle |
| F3, Tab | dwa panele / jeden, przejście do drugiego |
| Shift+F5, Shift+F6 | kopiuj / przenieś zaznaczone do drugiego panelu |
| Ctrl+1, Ctrl+2, Ctrl+plus / minus (kółko) | siatka, lista, wielkość ikon |
| Ctrl+H, Ctrl+N, F5 | ukryte pliki, nowe okno, odśwież |
| litery | skok do nazwy |

Przeciąganie w obrębie jednego dysku przenosi, na inny dysk i z innych programów kopiuje; Ctrl zawsze kopiuje.

### Archiwa z hasłem

Przy wypakowywaniu zaszyfrowanego archiwum program pyta o hasło; w oknie „Spakuj” można je nadać plikom .zip (AES-256) i .7z (ukrywa też nazwy
plików). Potrzebny jest `7z`, do .rar `unrar`. Hasło idzie do nich standardowym wejściem, nigdy w poleceniu.

### Udziały sieciowe

Menu widoku → **Połącz z serwerem…** albo adres wpisany w pasku ścieżki: `smb://nas/filmy`, `\\nas\filmy`, `sftp://`, `https://` (WebDAV), `ftp://`,
`nfs://`. Połączone serwery zostają w panelu bocznym. Montuje je `kio-fuse` (pakiet o tej nazwie, a do SMB i SFTP także `kio-extras`), bez uprawnień
administratora. Hasło może trafić do portfela systemu, nigdy do ustawień. Na serwerze nie ma kosza – usuwanie jest na zawsze, po pytaniu; miniatury
tylko dla obrazów do 4 MB. Hasła WebDAV z polskimi literami KIO nie obsługuje. Próba: `scripts/test-network.sh`.

### Okno wyboru plików dla innych programów

„Otwórz” i „Zapisz jako” programów korzystających z portalu (`org.freedesktop.portal.FileChooser`, np. z Flatpaka). `kafel-pliki --portal` to
usługa D-Bus uruchamiana na żądanie (kończy się po 30 s bez pracy), a każde okno to osobny proces `kafel-pliki --choose` (prośba i odpowiedź: JSON,
`src/chooser.h`). Zaplecze wybiera `kafel-portals.conf` z Kafla; bez Kafel-Pliki okno daje portal KDE albo GTK. Po instalacji trzeba się zalogować
od nowa. Okno staje nad programem przez `xdg_foreign` – wymaga przy budowaniu `wayland-client`, `wayland-protocols` i prywatnych nagłówków Qt Gui;
bez nich jest samodzielne. W oknie wyboru nie da się usuwać, przenosić ani wklejać plików.

### Ikony

Foldery i pliki mają własne ikony, rysowane przez Kafel-Ui (`fileicons.*`): folder w kolorze akcentu z Ustawień, plik w kolorze
swojego rodzaju z rozszerzeniem na pasku. Menu katalogu → **Wygląd katalogu…** zmienia jego kolor i symbol (także kilku naraz);
wybór idzie za katalogiem przy zmianie nazwy, przenoszeniu i kopiowaniu, ale nie na dyski FAT i exFAT. Kto woli motyw ikon
systemu, wyłącza **Ikony Kafla** w menu widoku.

### Pulpit

`kafel-pliki --desktop` pokazuje katalog Pulpit na pulpicie Kafla (`qml/Desktop.qml`). Uruchamia go Kafel (po włączeniu w Ustawieniach → Wygląd → „Ikony na pulpicie”) i kładzie jego przezroczyste okno
pod innymi oknami; menu i kolejność okien ustalają między sobą przez standardowe wejście i wyjście (`src/desktoplink.*`).

- Lista, przeciąganie, kosz, cofanie i dialogi są te same co w oknie Plików. Katalogi otwierają się w nowym oknie.
- Plik `.desktop` wygląda i działa jak program, jeśli jest taki sam jak zainstalowany. Inny pokazuje swoją nazwę pliku i pierwszy raz pyta,
  czy go uruchomić; po zmianie treści pyta znowu.
- Rozmiar ikon: Ctrl+kółko albo Ctrl i +/−. Kolejność: menu prawego przycisku.

## Zdjęcia

`kafel-zdjecia` – przeglądarka zdjęć na tych samych klockach co Pliki (lista katalogu, kosz, miniatury).
Kod w `src/zdjecia/` i `qml/zdjecia/`. Pokazuje zdjęcie i resztę jego katalogu w kolejności z Plików albo tylko kilka podanych plików.

| Klawisz | Działanie |
|---|---|
| ← → , PageUp PageDown, Home End | poprzednie, następne, pierwsze, ostatnie (w powiększonym strzałki przesuwają) |
| kółko, + −, 0, 1 | powiększenie, dopasowanie do okna, 100% |
| R, Shift+R | obrót w prawo, w lewo; Ctrl+S zapisuje go w pliku |
| spacja, F11 | pokaz slajdów, pełny ekran |
| I | dane zdjęcia i aparatu |
| Delete, Ctrl+Z | do kosza, cofnięcie |
| Ctrl+C | kopiowanie pliku |

Obrót zapisuje się tylko w plikach JPEG i tylko w nagłówku (`exif.*`): obraz nie jest kompresowany od nowa. HEIC, AVIF i zdjęcia RAW wymagają
wtyczek `kf6-kimageformats`.

## Edytor tekstu

`kafel-edytor`. Kod w `src/edytor/` i `qml/edytor/`; pliki wybiera oknem z Plików (`kafel-pliki --choose`).
Karty, numery wierszy, kolorowanie kodu, szukanie i zamiana. Pliki do 8 MB.

| Klawisz | Działanie |
|---|---|
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S | nowy, otwórz, zapisz, zapisz jako |
| Ctrl+W, Ctrl+Tab, Ctrl+Q | zamknij kartę, następna karta, zakończ |
| Ctrl+F, Ctrl+H, F3, Shift+F3 | szukaj, zamień, następne, poprzednie |
| Ctrl+G | przejdź do wiersza |
| Tab, Shift+Tab | wcięcie (także zaznaczonych wierszy), takie jak w reszcie pliku |
| Alt+Z, Ctrl+plus, Ctrl+minus, Ctrl+0 | zawijanie, wielkość tekstu |

- Kodowanie (UTF-8, UTF-16, Windows-1250, ISO-8859-2), BOM i końce wierszy zostają takie, jakie były. Zmienia się je na pasku stanu.
- Plik zmieniony przez inny program wczytuje się sam, a przy niezapisanych zmianach edytor pyta, zanim cokolwiek nadpisze.
- Niezapisane zmiany trafiają co 2 s do `~/.local/state/kafel/edytor/` (tylko dla właściciela). Po awarii następne uruchomienie je otwiera.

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

Programy opcjonalne: `ffmpeg`, `pdftoppm` (poppler-utils), `7z`, `zip`, `unzip`, `zstd`, `unrar`. Bez nich nie ma danej miniatury albo formatu.

## Testy

`ctest --test-dir build-host` – wyłącznie w tymczasowym katalogu domowym (`tests/home.h`), z podstawioną listą dysków
(`KAFEL_PLIKI_MOUNTINFO`), żeby nie ruszyć prawdziwych koszy. `tst_ui` obsługuje prawdziwe okno
myszą, klawiaturą i dotykiem (`KAFEL_PLIKI_SHOTS=/katalog` zapisuje zrzuty), `tst_diskui` – panel nośników na atrapie UDisks2. `scripts/test-drag.sh` – przeciąganie w Kaflu
na wirtualnym ekranie (kontener; wymaga kodu Kafla w `../Kafel`). `tst_chooser` – okno wyboru plików; `scripts/test-portal.sh` – to samo
przez prawdziwy xdg-desktop-portal i w prawdziwym Kaflu.

## Czego jeszcze nie ma

W Plikach: wyszukiwania komputerów w sieci (adres serwera trzeba znać).

## Terminal

`kafel-terminal [--workdir KATALOG] [-e POLECENIE ARGUMENTY…]`. Zgłasza się programom jako `xterm-256color` z pełnymi kolorami.

| | |
|---|---|
| Ctrl+Shift+T / W, Ctrl+Tab, Ctrl+PgUp / PgDn | nowa karta (w tym samym katalogu), zamknij, następna, poprzednia |
| Ctrl+Shift+C / V, Shift+Insert, środkowy przycisk | kopiuj, wklej, wklej zaznaczone |
| dwuklik, trzy kliknięcia, Shift+klik | słowo, cały wiersz, dociągnięcie zaznaczenia |
| Ctrl+Shift+F, Enter / Shift+Enter | szukaj w historii, starsze / nowsze |
| Shift+PgUp / PgDn / Home / End, kółko | przewijanie (10 000 wierszy) |
| Ctrl+plus / minus, Ctrl+kółko, Ctrl+0 | wielkość tekstu, powrót do domyślnej (także w menu ⋯) |
| Ctrl+klik | otwórz adres; dokąd prowadzi, widać na dole okna |
| Ctrl+Shift+K | wyczyść historię |
| Shift+mysz | zaznaczanie, gdy mysz przejął program (vim, htop) |

- Który terminal otwierają Pliki i Kafel, wybiera się w Ustawieniach Kafla → Domyślne aplikacje → Terminal.
- Po zmianie szerokości okna długie wiersze zawijają się na nowo.
- Tekst, który zlałby się z tłem, dostaje jaśniejszy albo ciemniejszy kolor (poza kolorami podanymi przez program wprost).
- Pytania: przed zamknięciem, gdy coś jeszcze działa, i przed wklejeniem kilku wierszy, które powłoka wykonałaby od razu. Z wklejanego tekstu
  znikają znaki sterujące. Program nie odczyta schowka ani tytułu okna.
- Nie ma: dzielenia karty na części, obrazów (sixel), wspólnego schowka przez SSH (OSC 52), wyboru czcionki i kolorów (bierze stałą czcionkę
  systemu i styl Kafla), czytania treści przez czytnik ekranu.

Budowa (`src/terminal/`): `screen.*` – sekwencje sterujące, siatka znaków, historia; `ptyprocess.*` – program na pseudoterminalu; `painter.*` –
rysowanie (ramki i bloki własne, stykają się bez przerw); `terminal.*` – klawisze, mysz, zaznaczenie. Test `tst_terminal` porównuje też losowe
sekwencje z `tmux`, jeśli jest (inne losowanie: `KAFEL_SEED=7`).
