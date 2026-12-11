# KB-Emu PC Monitor Agent

Lekki skrypt w Pythonie, który zbiera dane z **LibreHardwareMonitor** oraz `psutil` i wysyła je na ekran ESP32-S3-GEEK po **USB COM** lub **WiFi (HTTP POST)**.

## 1. Włącz serwer HTTP w LibreHardwareMonitor (Windows)

W oknie LibreHardwareMonitor:
**Options → Remote Web Server → Run** (domyślny port `8085`).

Skrypt sam wykryje `http://127.0.0.1:8085/data.json` (a jeśli uruchomisz go z WSL, automatycznie sprawdzi też IP hosta Windows). Bez LHM skrypt też działa — pobiera wtedy CPU, RAM, sieć, dysk i baterię z `psutil`.

## 2. Instalacja i uruchomienie

```bash
cd pc_agent
pip install -r requirements.txt

# Tryb USB COM (auto-wykrywa płytkę i sam wznawia połączenie po wypięciu):
python kbemu_monitor.py

# Tryb WiFi HTTP POST:
python kbemu_monitor.py --http http://192.168.1.42 --user admin --password TWOJE_HASLO

# Podgląd zbieranych danych bez wysyłania:
python kbemu_monitor.py --dry-run

# Wybór konkretnej karty GPU (gdy masz integrę + dedykowaną) lub podgląd sensorów LHM:
python kbemu_monitor.py --gpu-match RTX
python kbemu_monitor.py --dry-run --lhm-debug
```

## 3. Thunderbird + dodatek NTFNTF

Agent automatycznie szuka profilu Thunderbirda (Windows, WSL przez `/mnt/c/Users/...`, Linux), odczytuje ustawienia dodatku **NTFNTF** (`ntfntf@dan-sullivan.co.uk`) z jego bazy IndexedDB i zlicza nieprzeczytane wiadomości **tylko z folderów włączonych w NTFNTF**.

Liczba nieprzeczytanych w folderze pochodzi z pliku `.msf` albo z `folderCache.json`, zależnie od tego, który plik jest nowszy. Thunderbird zapisuje `.msf` z opóźnieniem, więc oznaczenie maila jako przeczytanego może przez długi czas istnieć tylko w pamięci programu. Bez tego wyboru licznik mógłby pokazywać „wiszącą” nieprzeczytaną wiadomość. Lista maili na karcie **Poczta** zawsze pochodzi z `.msf`.

Możesz szybko sprawdzić wykryte foldery i liczby:

```bash
python thunderbird_ntfntf.py --debug
# albo z ręczną ścieżką profilu:
python thunderbird_ntfntf.py --profile "C:\Users\...\AppData\Roaming\Thunderbird\Profiles\xxxx.default-release"

# w kbemu_monitor.py można też podać profil ręcznie lub wyłączyć sprawdzanie poczty:
python kbemu_monitor.py --tb-profile "C:\Users\...\Profiles\xxxx.default-release"
python kbemu_monitor.py --no-tb
```

- Na górnym pasku każdej karty Monitora na stałe widoczna jest ikonka koperty z liczbą nieprzeczytanych maili (nawet `0`; w trybie DND przekreślona na czerwono).
- Na karcie **Zegar & Media** liczba nieprzeczytanych maili jest dodatkowo widoczna jako duży kafelek obok zegara.
- Na karcie **Poczta** wyświetlana jest lista 4 najnowszych nieprzeczytanych wiadomości (nadawca + temat) z folderów włączonych w NTFNTF.
- **Nowe maile (pełny ekran + kolejka):** gdy przychodzi nowy mail, na **10 s** pojawia się pełnoekranowe powiadomienie (nadawca + temat + pasek odliczania) niezależnie od aktualnego ekranu. Kilka maili naraz ustawia się w kolejce (do 8), a **krótkie kliknięcie `BOOT`** od razu zamyka bieżące powiadomienie i przechodzi do następnego.
- **Tryb gry / DND (wyłączanie powiadomień):**
  - przytrzymaj przycisk `BOOT` (1 s) na karcie **Poczta** (w nagłówku pojawia się czerwona ikonka `⊖ DND`),
  - albo odznacz w panelu WWW `Powiadomienia poczty na innych ekranach`,
  - albo wyślij `POST /api/monitor/mode` z `mailAlert=0` / `mailAlert=1`.

## 4. Sterowanie ekranem na płytce

- **Przycisk BOOT (długo, 1 s)** gdy nic nie pisze:
  - z ekranu KB-Emu → przełącza na **Monitor PC**,
  - z kart 1–4 Monitora → wraca do **KB-Emu**,
  - z karty 5 (**Poczta**) → włącza/wyłącza **DND** (tryb gry).
- **Przycisk BOOT (krótko)** w trybie Monitora: przełącza karty:
  1. **Kokpit** (CPU, GPU, RAM, moc/VRAM, sieć, wentylator/bateria)
  2. **Wykresy** (60 s historii na żywo dla CPU i GPU)
  3. **Temp & IO** (kafelki temperatur CPU/GPU/SSD, paski sieci i dysku)
  4. **Zegar & Media** (duży zegar, kafelek poczty Thunderbird, Now Playing / własny komunikat `--msg`, pasek skrótowy)
  5. **Poczta** (lista 4 najnowszych nieprzeczytanych maili + wskaźnik DND)
- Gdy uruchomisz wpisywanie tekstu ze strony WWW, ekran automatycznie przełączy się na postęp pisania, a po zakończeniu wróci do Monitora.
