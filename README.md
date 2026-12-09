# KB-Emu

Klawiatura i mysz USB, która sama wpisuje tekst. Wpinasz ją do komputera, wklejasz tekst na stronie WWW albo wrzucasz plik, a ona przepisuje go znak po znaku, razem z polskimi literami. Na komputerze niczego nie trzeba instalować.

Działa na **Waveshare ESP32-S3-GEEK** (ESP32-S3, wtyk USB-A, ekran 1,14").

![Ekrany urządzenia KB-Emu](docs/screens.png)

## Co potrafi

- **Polskie znaki** dla układu „Polski (programisty)”, do tego €, całe ASCII i zamiana znaków typograficznych (`„”`, `–`, `…`) na zwykłe.
- **Tryb Live (klawiatura i mysz bezprzewodowa):** zakładka **Live** w panelu WWW wysyła klawisze od razu po naciśnięciu (WebSocket `/ws/live`), zawiera modyfikatory (`Ctrl`, `Shift`, `Alt`, `AltGr`, `Win`), klawisze specjalne/skróty oraz touchpad i sterowanie myszą.
- **Trzy źródła tekstu:** pole na stronie (do 32 KB), pliki w pamięci urządzenia lub na microSD oraz pendrive widoczny w Eksploratorze.
- **Regulowane tempo i tryb człowieka (jedne wspólne ustawienia, zoptymalizowane pod kod i IDE):** w sekcji **Ustawienia pisania** (podzielonej na *Tempo pisania*, *Powtarzanie*, *Symulacja człowieka* oraz *Kod, wcięcia i układ klawiatury*) możesz wybrać gotowy profil (*IDE – Programista*, *IDE – Spokojny*, *Zamyślony / notatki*, *Szybki bez błędów*) albo ręcznie ustawić tempo, rozrzut (`± ms`), czas wciśnięcia, przerwę po `Enter`, odliczanie, zamianę spacji na `Tab`, reset auto-wcięcia IDE oraz parametry symulacji człowieka: literówki z opóźnionym wykrywaniem, transpozycje, double-tap, pomyłki `Shift`, kontekstowe falstarty oparte na właściwym kodzie, falowanie tempa i mikro-pauzy IDE (`humanBurstPct`), 2-key rollover z płynnym trzymaniem `Shift` (`humanRollover`), przestoje na końcu linii/bloku oraz płynne ruchy myszą po krzywej Béziera z nieregularnym scrollem. Te same parametry działają w trybie w locie (dla tekstu i plików) oraz dla konwertera **Humanizuj**.
- **Powtarzanie:** raz, N razy, bez końca albo przez określony czas.
- **Makra:** klawisze, skróty, pauzy, ruch i kliknięcia myszy.
- **Pauza i stop** w każdej chwili, ze strony albo przyciskiem.
- **Strona Konfiguracja (`/config`):** ustawienia samego urządzenia przeniesione do osobnej zakładki w nagłówku — **Sprzęt i interfejsy** (obrót ekranu o 180° bez restartu, włączanie/wyłączanie pendrive'a USB), **Tożsamość urządzenia (USB i sieć)** (producent, produkt, `VID`/`PID` z gotowymi profilami lub własne, nazwa hosta mDNS/DHCP `.local` — także przez `GET`/`POST /api/identity`, deskryptory USB działają w `env:prod`) oraz **WiFi** (do 10 zapisanych sieci + ustawienia własnego AP).
- **Monitor PC (5 ekranów) i Zegar + DS18B20:** gdy klawiatura nie pisze, ekran może wyświetlać statystyki z komputera (CPU, GPU, RAM, wykresy 60 s, temperatury, sieć, dysk, zegar, Now Playing), **nieprzeczytane maile z Thunderbirda** (zgodnie z ustawieniami dodatku **NTFNTF**) z trybem **DND** (cisza podczas grania) albo samodzielny ekran **Zegar & Temperatura** (czas z **NTP** po WiFi + odczyt z czujnika **DS18B20** na `GPIO16`), który działa także gdy komputer jest wyłączony lub ekran oczekuje na dane z PC. Dane z PC lecą po USB COM (równolegle z klawiaturą) albo przez HTTP POST.

## Szybki start

Potrzebny jest [PlatformIO](https://platformio.org/) Core **6.2.0 lub nowszy**.

**1. Ustaw hasła.** Skopiuj szablon i wpisz własne wartości:

```bash
cp include/secrets.example.h include/secrets.h
```

**2. Wgraj firmware.** Wepnij płytkę z wciśniętym przyciskiem BOOT, a potem:

```bash
pio run -e prod -t upload
```

Po wgraniu odłącz płytkę i wepnij ją ponownie, już bez BOOT.

**3. Połącz się.** Wejdź do sieci `KB-Emu-XXXX` i otwórz <http://192.168.4.1> (po podłączeniu do domowego WiFi także <http://keychron-v3-max.local>). Login i hasło są w `secrets.h`. W systemie komputer widzi urządzenie po USB jako klawiaturę **Keychron V3 Max** (`3434:0933`, tylko w `env:prod`; zmiana w `include/config.h`).

**4. Wpisz tekst.** Wklej go na stronie, kliknij „Wpisz” i podczas odliczania kliknij w okno docelowe.

<details>
<summary><b>Wgrywanie z WSL</b></summary>

WSL nie widzi portów USB, więc płytkę trzeba przekazać przez [usbipd-win](https://github.com/dorssel/usbipd-win). W PowerShellu:

```powershell
usbipd list                        # płytka w trybie BOOT to 303a:1001
usbipd bind --busid X-Y            # tylko raz, jako administrator
usbipd attach --wsl --busid X-Y
```

Po wgraniu koniecznie `usbipd detach --busid X-Y`. Inaczej klawiatura zostanie w WSL i Windows jej nie zobaczy.

</details>

## Przycisk BOOT

| Naciśnięcie | KB-Emu (gotowy) | Monitor PC (karty 1–4 / offline) | Monitor PC (karta 5: Poczta) | Zegar (DS18B20) | Powiadomienie o nowym mailu | W trakcie pisania |
|---|---|---|---|---|---|---|
| krótkie | wpisuje plik ★ (bez ★: tekst testowy) | następna karta monitora | następna karta monitora | odświeża temperaturę | usuwa mail z kolejki (następny / zamknij) | pauza / wznowienie |
| długie (1 s) | przełącz na Monitor PC | przełącz na **Zegar** | włącz / wyłącz **DND** (tryb gry) | powrót do KB-Emu | – | stop |

## Monitor PC i poczta (Thunderbird / NTFNTF)

Gdy klawiatura nie pisze, urządzenie może przełączyć ekran na 5-kartowy dashboard zasilany skryptem z [pc_agent/](pc_agent/README.md):

1. **Kokpit** – CPU (`%`, `°C`, `W`/`GHz`), GPU (`%`, `°C`, `VRAM`/`W`), RAM (`%`, `GB/GB`), prędkość sieci i obroty wentylatora / bateria.
2. **Wykresy (60 s)** – dwa wykresy historii na żywo dla CPU i GPU.
3. **Temp & IO** – kafelki temperatur CPU / GPU / SSD, moc, RPM wentylatora, paski sieci (DOWN / UP) i zajętości dysku.
4. **Zegar & Media** – duży zegar z datą, kafelek liczby nieprzeczytanych maili z Thunderbirda, Now Playing / własny komunikat (`--msg`) i dolny pasek `CPU / GPU / RAM`.
5. **Poczta** – lista 4 najnowszych nieprzeczytanych wiadomości (nadawca + temat) z folderów włączonych w dodatku **NTFNTF** (*Notify on This Folder Not That Folder*).

- **Tryb ekranu (`Auto` / `KB-Emu` / `Monitor PC` / `Zegar`):** domyślnie `Auto` pokazuje Monitor, gdy spływają dane z PC, a w trakcie wpisywania tekstu sam wraca na widok postępu klawiatury. Tryb **`Zegar`** wyświetla duży zegar z datą (synchronizowany automatycznie z **NTP** po połączeniu z WiFi, strefa PL z letnim/zimowym czasem) oraz temperaturę z czujnika **DS18B20** (1-Wire na **`GPIO16`**, czyli pin `SDA` 4-pinowego złącza I2C z zasilaniem `3V3` i `GND`; dla gołego czujnika wymagany rezystor pull-up 4,7 kΩ między `DATA` a `3V3`). Ten sam widok zegara i temperatury pojawia się w trybie **`Monitor PC`**, gdy komputer nie wysyła danych (*Czekam na PC*). Tryb i kartę można przełączać przyciskiem `BOOT` lub ze strony WWW (zapisywane w NVS), a przez API ustawia się je parametrem `mode=auto|kbemu|monitor|clock` w `POST /api/monitor/mode`. Aktualna temperatura z DS18B20 jest też widoczna w panelu WWW oraz w `GET /api/status` i `GET /api/monitor` (`temp`, `tempOk`, `ntpSynced`).
- **Licznik poczty na górnym pasku:** na każdej karcie Monitora w górnym pasku wyświetlana jest ikonka koperty i aktualna liczba nieprzeczytanych maili (nawet `0`; przy aktywnym DND koperta jest przekreślona na czerwono).
- **Pełnoekranowe powiadomienia o nowych mailach (kolejka) i tryb gry (DND):** gdy przychodzi nowy mail w folderze włączonym w NTFNTF, na całym ekranie (niezależnie od aktualnej karty, poza aktywnym pisaniem klawiatury) pojawia się na **10 s** nadawca i temat z paskiem odliczania. Kilka maili naraz trafia do kolejki (do 8), a **krótkie naciśnięcie `BOOT`** usuwa bieżące powiadomienie z kolejki. Możesz wyciszyć powiadomienia (tryb **DND**):
  - przytrzymując `BOOT` przez 1 s na ekranie **Poczta** (w nagłówku pojawia się czerwona ikonka `⊖ DND`),
  - odznaczając checkbox w sekcji **Ekran / Monitor PC** na stronie WWW,
  - albo przez API: `POST /api/monitor/mode` z parametrem `mailAlert=0` / `mailAlert=1`.
- **Uruchomienie agenta na PC (Windows / WSL / Linux):** włącz w LibreHardwareMonitor *Options → Remote Web Server → Run* (opcjonalnie — bez LHM działa `psutil`), a potem:

```bash
cd pc_agent
pip install -r requirements.txt
python kbemu_monitor.py              # auto-wykrywa port USB COM, LHM i Thunderbird/NTFNTF
python thunderbird_ntfntf.py --debug # diagnostyka wykrytych folderów NTFNTF i maili
```

Szczegóły konfiguracji (w tym tryb WiFi `POST /api/monitor`) są w [pc_agent/README.md](pc_agent/README.md).

## Tryb Live (klawiatura i mysz bezprzewodowa)

W sekcji **Tekst** na stronie WWW możesz przełączyć zakładkę z **Tekst (Statyczny)** na **Live (Klawiatura & Mysz)**. Połączenie zestawiane jest przez WebSocket (`/ws/live`, za tym samym logowaniem Basic Auth i kontrolą nagłówka `Origin`), wyłącznie gdy zakładka Live jest otwarta.

- **Pisanie na żywo:** kliknij pole na górze zakładki Live i pisz — na PC przesyłane są surowe kody klawiszy USB HID (6-key rollover, działają m.in. `AltGr`, strzałki, `Tab`, `F1–F12`), a na telefonie obsługiwana jest też klawiatura ekranowa i polskie znaki.
- **Modyfikatory (`Ctrl`, `Shift`, `Alt`, `AltGr`, `Win`):** działają 3-stanowo — **1× klik** nakłada modyfikator na następny klawisz (np. `Ctrl` + `W` bez zamykania karty przeglądarki), **2× klik** przytrzymuje go po stronie USB (np. `Alt` + kolejne kliknięcia `Tab`), **3× klik** zwalnia.
- **Klawisze specjalne i skróty:** przyciski `Esc`, `Tab`, `Enter`, `Bksp`, `Del`, `Ins`, `PrtSc`, `Menu`, `Caps`, nawigacja, zwijana sekcja `F1–F12` oraz gotowe skróty (`Ctrl+C/V/X/Z/A`, `Alt+Tab`, `Alt+F4`, `Win`, `Win+R`, `Win+L`, `Ctrl+Shift+Esc`, `Ctrl+Alt+Del`).
- **Mysz / Touchpad:** przesuwanie palcem lub przeciąganie myszą, 1 palec klik = LPM, 2 palce klik = PPM, 2 palce góra/dół = scroll, suwak czułości, przyciski `LPM`/`Środ.`/`PPM` (obsługują też przytrzymanie przy przeciąganiu) oraz przycisk **Przechwyć kursor** (Pointer Lock na PC — przechwytuje jednocześnie ruch myszy, kliknięcia, kółko i klawiaturę; wyjście klawiszem `Esc`).
- **Ograniczenia i bezpieczeństwo:** tryb Live działa, gdy statyczne pisanie tekstu jest bezczynne (`gotowy`). Przy przełączeniu zakładki, utracie fokusu karty, rozłączeniu WebSocket lub uruchomieniu wpisywania tekstu wszystkie przytrzymane klawisze i przyciski myszy są automatycznie zwalniane (jest też ręczny przycisk **Puść wszystko**). Przeglądarka nie przechwytuje części własnych skrótów systemowych/przeglądarki (`Alt+Tab`, `Ctrl+W`, `Win+L`) z fizycznej klawiatury — do nich używaj modyfikatorów lub przycisków skrótów na ekranie.

## Makra

| Komenda | Działanie |
|---|---|
| `{ENTER}` `{TAB}` `{ESC}` `{UP}` `{F5}` | pojedyncze klawisze |
| `{TAB 3}` | trzy razy Tab |
| `{CTRL+C}` `{ALT+TAB}` `{WIN+R}` | skróty |
| `{DELAY 500}` | pauza 500 ms |
| `{MOUSE 100 -50}` | przesunięcie kursora |
| `{CLICK}` `{CLICK RIGHT}` `{DBLCLICK}` | kliknięcia |
| `{MOUSEDOWN}` … `{MOUSEUP}` | przeciąganie |
| `{SCROLL -3}` | kółko myszy w dół |
| `{REPEAT 5}` | powtórz cały tekst 5 razy |
| `{REPEAT INF}` | powtarzaj bez końca |
| `{REPEAT 30S}` `{REPEAT 10M}` `{REPEAT 2H}` | powtarzaj przez podany czas |
| `{REPEAT 5 2000}` | 5 razy, z przerwą 2000 ms |
| `{{` | zwykły znak `{` |

Komendy pisze się wielkimi literami. Wszystko inne w nawiasach, np. `{x}`, zostaje wpisane dosłownie, więc kod źródłowy się nie psuje. Makra można też wyłączyć w ustawieniach, a w panelu WWW bloki w **Makra – ściąga** są klikalne i wstawiają się w miejscu kursora w polu tekstu.

`{REPEAT ...}` najlepiej wpisać w pierwszej linii pliku. Ma pierwszeństwo przed ustawieniem ze strony.

Przykłady oraz konwerter **Humanizuj**:
- W sekcji **Ustawienia pisania** możesz jednym kliknięciem wczytać profil (**IDE – Programista**, **IDE – Spokojny**, **Zamyślony / notatki**, **Szybki bez błędów**) lub samodzielnie dostroić parametry **Symulacji człowieka**:
  - **Mikro-dynamika klawiszy (firmware):** prawoskośny rozkład przerw z falowaniem tempa (*bursts/flow*, parametr **Falowanie tempa i mikro-pauzy IDE** `humanBurstPct`), ergonomia układu QWERTY (szybsze pary naprzemiennych rąk, wolniejsze powtórzenia tym samym palcem, rzędy cyfr/symboli i `AltGr`), mikro-pauzy przy interpunkcji i operatorach kodu, zmienny czas przytrzymania klawisza (`holdMs` z automatycznym podniesieniem z dawnego 10 ms do naturalnych ~58 ms), naturalny lead-in/tail dla `Shift`/`AltGr` z przytrzymaniem `Shift` przy seriach wielkich liter, opcjonalny **2-key rollover** (`humanRollover`) dla naprzemiennych liter oraz przyspieszający rytm serii `Backspace`.
  - **Płynna mysz i scroll:** ruchy myszą podczas dłuższych przestojów (oraz makra `{MOUSE dx dy}` do 1200 px przy włączonym trybie człowieka) są prowadzone po krzywej Béziera z profilem przyspieszenia/hamowania i lekkim overshootem w miękkich granicach okna edytora (bez symetrycznej teleportacji), a scroll leci pojedynczymi tikami z nieregularnym odstępem.
  - **Błędy i przestoje (IDE-safe):** oprócz zwykłych literówek z sąsiadów QWERTY silnik generuje opóźnione zauważenie błędu (pęd 1–3 kolejnych liter + wielokrotny `Backspace`), transpozycje (`teh` → `the`), podwójne wciśnięcia, pomyłki `Shift` oraz kontekstowe falstarty oparte na prawdziwych identyfikatorach z wpisywanego kodu (bez nawiasów i cudzysłowów, więc nie psują auto-domykania w IDE). Przestoje reagują na puste linie, końce bloków (`}`, `]`, `)`) i zmianę wcięcia.
- Zaznaczenie **Stosuj automatycznie w locie** uruchamia pełną symulację bezpośrednio na urządzeniu (również dla dużych plików z pamięci/microSD/pendrive'a). Jeśli tekst ma już makra z „Humanizuj”, silnik wstrzymuje wyłącznie wstrzykiwanie kolejnych błędów i długich pauz (bez dublowania), ale nadal stosuje mikro-dynamikę klawiszy, 2KRO, przyspieszający `Backspace` i płynną mysz.
- Przycisk **Humanizuj** w zakładce **Tekst (Statyczny)** używa dokładnie tych samych parametrów z **Ustawień pisania**, aby zamienić tekst w polu na gotowe makra (do podglądu, edycji albo zapisania przez **Pobierz .txt**). Przycisk **Cofnij** przywraca oryginał, a ponowna humanizacja już przekonwertowanego tekstu jest blokowana.
- Przycisk **Skrypt myszy** w zakładce **Tekst (Statyczny)** generuje gotowy skrypt samych naturalnych ruchów kursora (obszar `±240×150 px`, bez kliknięć i bez wysyłania klawiszy) oraz okazjonalnego scrolla z powrotem i zerowym dryfem netto na koniec pętli (domyślnie `{REPEAT INF}` albo wybrany tryb z sekcji **Powtarzanie**). Można go od razu uruchomić przez **Wpisz** lub zapisać jako `kbemu_mysz.txt` przez **Pobierz .txt** (np. na pamięć flash pod przycisk `BOOT`). Aby ruchy `{MOUSE}` szły płynnie po krzywej Béziera zamiast liniowych skoków, zostaw zaznaczone **Stosuj automatycznie w locie**.
- **Ograniczenia:** w środowiskach RDP/VM, które źle obsługują nakładające się klawisze, odznacz opcję **2-key rollover** (`humanRollover=0`). Bardzo duże skoki myszy (`> 1200 px`, np. `{MOUSE -5000 -5000}`) celowo pozostają szybkie i liniowe.

Przykład, który otwiera Notatnik i coś w nim pisze:

```
{WIN+R}{DELAY 800}notepad{ENTER}{DELAY 1500}Dzień dobry!{ENTER}
```

## Pliki

| Miejsce | Pojemność | Jak dodać plik |
|---|---|---|
| Pamięć wewnętrzna | 2 MB | przez stronę |
| Pendrive `KEYCHRON` | ok. 7,8 MB | z Eksploratora |
| Karta microSD | zależnie od karty | przez stronę albo czytnik |

Pliki muszą być zapisane w **UTF-8**. Na pendrive zapisuje tylko komputer, a urządzenie wyłącznie czyta, żeby nie uszkodzić systemu plików.

## Gdy coś nie działa

| Objaw | Co zrobić |
|---|---|
| Ginie Enter lub 1. znak nowej linii | Zwiększ „Przerwa po Enter (ms)” (domyślnie 120 ms) i wyłącz w Windows podpowiedzi tekstu dla klawiatury fizycznej (Ustawienia → Czas i język → Pisanie). |
| Podwójna spacja po `~` | Odznacz „Tylda jako klawisz martwy”. |
| Złe litery | Ustaw w systemie układ „Polski (programisty)”. |
| Pominięte polskie znaki z pliku | Zapisz plik w UTF-8. |
| Obraz do góry nogami | Zaznacz „Obróć ekran urządzenia o 180°” na stronie **Konfiguracja** (`/config`). |
| Nie wiadomo, co poszło do komputera | Link „Co wysłano?” pokazuje ostatnie 128 znaków i kody klawiszy. |

## Ograniczenia

- Ruch myszy jest względny, więc przy włączonej akceleracji kursora odległości są przybliżone.
- Ukryte sieci WiFi nie są obsługiwane.
- Po wyłączeniu pendrive'a dysk znika, ale komputer nadal widzi pusty czytnik pamięci USB.
- Obsługa microSD nie była sprawdzana z prawdziwą kartą.

## Bezpieczeństwo

Kto ma dostęp do strony, może pisać na Twoim komputerze. Dlatego sieć urządzenia ma WPA2, a strona wymaga logowania. Połączenie to jednak zwykłe HTTP bez szyfrowania, więc nie podłączaj urządzenia do sieci, którym nie ufasz. Używaj go tylko na komputerach, na których masz do tego prawo.

## Dla programistów

```
include/          konfiguracja, piny, hasła (secrets.h poza gitem)
lib/textproc/     UTF-8, mapa klawiszy i parser makr – czysty C++, bez Arduino
src/hid/          USB, silnik pisania i tryb Live HID (zadania FreeRTOS)
src/monitor/      Monitor PC: odbiór telemetrii (USB CDC / HTTP POST), historia, stan DND
src/net/          WiFi, zegar NTP, API i strona WWW
src/sensor/       czujnik temperatury DS18B20 (1-Wire, nieblokujący)
src/storage/      pamięć wewnętrzna, microSD, pendrive
src/settings/     ustawienia zapisywane w NVS
src/ui/           ekran (KB-Emu + 5 kart Monitora PC) i przycisk
pc_agent/         skrypt Python na PC (LibreHardwareMonitor, psutil, Thunderbird/NTFNTF)
test/             testy uruchamiane na PC
```

| Polecenie | Działanie |
|---|---|
| `pio run -e dev` | wersja z logami i komendami przez port szeregowy (`?` = pomoc) |
| `pio run -e prod` | wersja do codziennego użytku |
| `pio test -e native` | testy na PC, bez płytki |

Lista endpointów API jest w [src/net/web_server.h](src/net/web_server.h), a układ pamięci flash w [partitions.csv](partitions.csv).
