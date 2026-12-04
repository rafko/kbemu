# KB-Emu

Klawiatura i mysz USB, która sama wpisuje tekst. Wpinasz ją do komputera, wklejasz tekst na stronie WWW albo wrzucasz plik, a ona przepisuje go znak po znaku, razem z polskimi literami. Na komputerze niczego nie trzeba instalować.

Działa na **Waveshare ESP32-S3-GEEK** (ESP32-S3, wtyk USB-A, ekran 1,14").

```
┌──────────────────────┐
│ PISZE 45%            │
│ ██████████░░░░░░░░░░ │
│ notatki.txt          │
│ 12.3k/27.4k #2/5     │
│ DomoweWiFi           │
│ 192.168.1.42         │
└──────────────────────┘
```

## Co potrafi

- **Polskie znaki** dla układu „Polski (programisty)”, do tego €, całe ASCII i zamiana znaków typograficznych (`„”`, `–`, `…`) na zwykłe.
- **Trzy źródła tekstu:** pole na stronie (do 32 KB), pliki w pamięci urządzenia lub na microSD oraz pendrive widoczny w Eksploratorze.
- **Regulowane tempo:** przerwa między znakami, losowy rozrzut, czas wciśnięcia klawisza, odliczanie przed startem.
- **Powtarzanie:** raz, N razy, bez końca albo przez określony czas.
- **Makra:** klawisze, skróty, pauzy, ruch i kliknięcia myszy.
- **Pauza i stop** w każdej chwili, ze strony albo przyciskiem.
- **Do 10 sieci WiFi:** urządzenie samo wybiera najsilniejszą znaną. Jego własna sieć działa zawsze.
- **Monitor PC (5 ekranów):** gdy klawiatura nie pisze, ekran może wyświetlać statystyki z komputera (CPU, GPU, RAM, wykresy 60 s, temperatury, sieć, dysk, zegar, Now Playing) oraz **nieprzeczytane maile z Thunderbirda** (zgodnie z ustawieniami dodatku **NTFNTF**) z trybem **DND** (cisza podczas grania). Dane lecą po USB COM (równolegle z klawiaturą) albo przez HTTP POST.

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

**3. Połącz się.** Wejdź do sieci `KB-Emu-XXXX` i otwórz <http://192.168.4.1>. Login i hasło są w `secrets.h`.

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

| Naciśnięcie | KB-Emu (gotowy) | Monitor PC (karty 1–4) | Monitor PC (karta 5: Poczta) | Powiadomienie o nowym mailu | W trakcie pisania |
|---|---|---|---|---|---|
| krótkie | wpisuje plik ★ (bez ★: tekst testowy) | następna karta monitora | następna karta monitora | usuwa mail z kolejki (następny / zamknij) | pauza / wznowienie |
| długie (1 s) | przełącz na Monitor PC | powrót do KB-Emu | włącz / wyłącz **DND** (tryb gry) | – | stop |

## Monitor PC i poczta (Thunderbird / NTFNTF)

Gdy klawiatura nie pisze, urządzenie może przełączyć ekran na 5-kartowy dashboard zasilany skryptem z [pc_agent/](pc_agent/README.md):

1. **Kokpit** – CPU (`%`, `°C`, `W`/`GHz`), GPU (`%`, `°C`, `VRAM`/`W`), RAM (`%`, `GB/GB`), prędkość sieci i obroty wentylatora / bateria.
2. **Wykresy (60 s)** – dwa wykresy historii na żywo dla CPU i GPU.
3. **Temp & IO** – kafelki temperatur CPU / GPU / SSD, moc, RPM wentylatora, paski sieci (DOWN / UP) i zajętości dysku.
4. **Zegar & Media** – duży zegar z datą, kafelek liczby nieprzeczytanych maili z Thunderbirda, Now Playing / własny komunikat (`--msg`) i dolny pasek `CPU / GPU / RAM`.
5. **Poczta** – lista 4 najnowszych nieprzeczytanych wiadomości (nadawca + temat) z folderów włączonych w dodatku **NTFNTF** (*Notify on This Folder Not That Folder*).

- **Tryb ekranu (`Auto` / `KB-Emu` / `Monitor PC`):** domyślnie `Auto` pokazuje Monitor, gdy spływają dane z PC, a w trakcie wpisywania tekstu sam wraca na widok postępu klawiatury. Tryb i kartę można przełączać przyciskiem `BOOT` lub ze strony WWW (zapisywane w NVS).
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

Komendy pisze się wielkimi literami. Wszystko inne w nawiasach, np. `{x}`, zostaje wpisane dosłownie, więc kod źródłowy się nie psuje. Makra można też wyłączyć w ustawieniach.

`{REPEAT ...}` najlepiej wpisać w pierwszej linii pliku. Ma pierwszeństwo przed ustawieniem ze strony.

Przykład, który otwiera Notatnik i coś w nim pisze:

```
{WIN+R}{DELAY 800}notepad{ENTER}{DELAY 1500}Dzień dobry!{ENTER}
```

## Pliki

| Miejsce | Pojemność | Jak dodać plik |
|---|---|---|
| Pamięć wewnętrzna | 2 MB | przez stronę |
| Pendrive `KBEMU` | ok. 7,8 MB | z Eksploratora |
| Karta microSD | zależnie od karty | przez stronę albo czytnik |

Pliki muszą być zapisane w **UTF-8**. Na pendrive zapisuje tylko komputer, a urządzenie wyłącznie czyta, żeby nie uszkodzić systemu plików.

## Gdy coś nie działa

| Objaw | Co zrobić |
|---|---|
| Ginie Enter | Wyłącz w Windows podpowiedzi tekstu dla klawiatury fizycznej (Ustawienia → Czas i język → Pisanie). |
| Podwójna spacja po `~` | Odznacz „Tylda jako klawisz martwy”. |
| Złe litery | Ustaw w systemie układ „Polski (programisty)”. |
| Pominięte polskie znaki z pliku | Zapisz plik w UTF-8. |
| Obraz do góry nogami | Zaznacz „Obróć ekran urządzenia o 180°”. |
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
src/hid/          USB i silnik pisania (osobne zadanie FreeRTOS)
src/monitor/      Monitor PC: odbiór telemetrii (USB CDC / HTTP POST), historia, stan DND
src/net/          WiFi, API i strona WWW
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
