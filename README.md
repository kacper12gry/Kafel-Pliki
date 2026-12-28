# Kafel Pliki

Cztery programy pulpitu [Kafel](https://github.com/kacper12gry/Kafel), napisane w C++ i Qt Quick. Interfejs jest po polsku i angielsku.

*File manager, photo viewer, text editor and terminal for the [Kafel](https://github.com/kacper12gry/Kafel) desktop, written in C++ and
Qt Quick. The user interface is in Polish and English. Early version: keep backups of important files.*

![Pliki, Zdjęcia, Edytor tekstu i Terminal na pulpicie Kafla](https://raw.githubusercontent.com/kacper12gry/Kafel/main/docs/zrzuty/programy.png)

| Program | Polecenie | Co robi |
|---|---|---|
| [Pliki](#pliki) | `kafel-pliki` | menedżer plików, okno wyboru plików dla innych programów, ikony na pulpicie |
| [Zdjęcia](#zdjęcia) | `kafel-zdjecia` | przeglądarka zdjęć |
| [Edytor tekstu](#edytor-tekstu) | `kafel-edytor` | teksty i kod, w kartach |
| [Terminal](#terminal) | `kafel-terminal` | wiersz poleceń, w kartach |

> **Stan: wczesna wersja (0.7).** Programy zmieniają prawdziwe pliki, więc miej kopię tych ważnych.

Wersję widać w oknie „O programie” (menu ⋯, w Plikach menu widoku) i po `--version`. Numer jest wspólny i taki sam jak wersja Kafla, z którą powstały.

## Instalacja

[Instalator Kafla](https://github.com/kacper12gry/Kafel#instalacja) instaluje te programy razem z pulpitem. Same, na innym pulpicie:

```bash
mkdir -p ~/kafel && cd ~/kafel          # obok znajdzie się tu jeszcze Kafel-Ui
git clone https://github.com/kacper12gry/Kafel-Pliki.git
cd Kafel-Pliki
scripts/install.sh                      # pakiety, Kafel-Ui, budowanie, instalacja do /usr/local; bez sudo – samo poprosi o hasło
```

Aktualizacja: `scripts/install.sh --update`. Usunięcie: `scripts/uninstall.sh`. Zależności instaluje na Fedorze, Arch, openSUSE, Debianie i Ubuntu;
gdzie indziej zainstaluj je samodzielnie i dodaj `--no-deps`. Wymagane jest Qt 6.5 lub nowsze.

Programy opcjonalne: `ffmpeg`, `pdftoppm` (poppler-utils), `7z`, `zip`, `unzip`, `zstd`, `unrar`. Bez nich nie ma danej miniatury albo formatu.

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
| Alt+Z, Ctrl+plus, Ctrl+minus, Ctrl+0 | zawijanie, wielkość tekstu, powrót do domyślnej (także w menu ⋯) |

- Kodowanie (UTF-8, UTF-16, Windows-1250, ISO-8859-2), BOM i końce wierszy zostają takie, jakie były. Zmienia się je na pasku stanu.
- Plik zmieniony przez inny program wczytuje się sam, a przy niezapisanych zmianach edytor pyta, zanim cokolwiek nadpisze.
- Niezapisane zmiany trafiają co 2 s do `~/.local/state/kafel/edytor/` (tylko dla właściciela). Po awarii następne uruchomienie je otwiera.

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

## Czego jeszcze nie ma

W Plikach: wyszukiwania komputerów w sieci (adres serwera trzeba znać).

## Dla programistów

Budowa kodu i testy: [`docs/ROZWOJ.md`](docs/ROZWOJ.md). Wspólne komponenty i tłumaczenia: [Kafel-Ui](https://github.com/kacper12gry/Kafel-Ui).

## Licencja

GNU GPL w wersji 3 lub (według Twojego wyboru) dowolnej późniejszej (`GPL-3.0-or-later`) – pełny tekst w pliku [`LICENSE`](LICENSE).
