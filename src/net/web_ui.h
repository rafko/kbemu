#pragma once
// Strona sterująca – wbudowana w firmware (zawsze zgodna z wersją API).
// Podzielona na HTML (/ i /config), CSS (/app.css) i JS (/app.js) dla ścisłej polityki CSP.

static const char kIndexHtml[] = R"KBEMU(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>KB-Emu</title>
<link rel="stylesheet" href="/app.css">
</head>
<body>
<main>
<header>
  <span class="dot" id="live" title="połączenie na żywo"></span>
  <h1>KB-Emu</h1>
  <nav class="pnav" aria-label="Nawigacja">
    <a href="/" class="navbtn on" data-page="panel">Panel</a>
    <a href="/config" class="navbtn" data-page="config">Konfiguracja</a>
  </nav>
  <div class="net" id="net"></div>
</header>

<section id="cfgActiveBanner" class="banner" hidden>
  <div class="row">
    <span class="badge" id="bState">…</span>
    <span class="meta" id="bInfo"></span>
    <div class="row ml-a">
      <button type="button" class="sec sm" id="bPause">Pauza</button>
      <button type="button" class="stop sm" id="bStop">Stop</button>
      <a href="/" class="lnk sm" data-page="panel">Przejdź do panelu</a>
    </div>
  </div>
</section>

<div id="pagePanel">
  <section>
    <div class="row">
      <span class="badge" id="state">…</span>
      <span class="meta" id="countdown"></span>
      <span class="meta warn" id="usbWarn"></span>
    </div>
    <div class="bar"><i id="bar"></i></div>
    <div class="meta" id="progress">&nbsp;</div>
    <div class="row mt-10">
      <button type="button" class="sec" id="btnPause" disabled>Pauza</button>
      <button type="button" class="stop" id="btnStop" disabled>Stop</button>
    </div>
  </section>

  <section>
    <h2>Ekran / Monitor PC</h2>
    <div class="row">
      <button type="button" class="sec" data-mmode="auto">Auto</button>
      <button type="button" class="sec" data-mmode="kbemu">KB-Emu</button>
      <button type="button" class="sec" data-mmode="monitor">Monitor PC</button>
      <button type="button" class="sec" data-mmode="clock">Zegar</button>
      <span class="meta ml-a" id="monState"></span>
    </div>
    <div class="row mt-8">
      <button type="button" class="sec" data-mpage="0">Kokpit</button>
      <button type="button" class="sec" data-mpage="1">Wykresy</button>
      <button type="button" class="sec" data-mpage="2">Temp &amp; IO</button>
      <button type="button" class="sec" data-mpage="3">Zegar &amp; Media</button>
      <button type="button" class="sec" data-mpage="4">Poczta</button>
    </div>
    <div class="row mt-8">
      <label class="chk-inline">
        <input type="checkbox" id="mailAlert">
        Powiadomienia poczty na innych ekranach (odznacz w trybie gry)
      </label>
      <span class="meta ml-a" id="mailCount"></span>
    </div>
  </section>

  <section>
    <div class="tabs">
      <button type="button" class="tab on" data-tab="static">Tekst (Statyczny)</button>
      <button type="button" class="tab" data-tab="live">Live (Klawiatura &amp; Mysz)</button>
      <span class="meta ml-a" id="liveBadge" hidden><span class="live-dot" id="liveDot"></span><span id="liveStat">rozłączono</span></span>
    </div>

    <div id="tabStatic">
      <textarea id="text" placeholder="Wklej tekst do wpisania…" spellcheck="false"></textarea>
      <div class="row mt-8">
        <button type="button" id="btnType">Wpisz</button>
        <button type="button" class="sec" id="btnHumanize" title="Zamienia tekst na makra według parametrów z sekcji Ustawienia pisania">Humanizuj</button>
        <button type="button" class="sec" id="btnMouseScript" title="Generuje skrypt samych naturalnych ruchów myszy i scrolla (bez pisania i kliknięć)">Skrypt myszy</button>
        <button type="button" class="sec" id="btnUndoHuman" hidden>Cofnij</button>
        <button type="button" class="sec" id="btnDlText">Pobierz .txt</button>
        <span class="meta" id="textInfo"></span>
      </div>
      <div class="row mt-6">
        <span class="meta" id="repInfo"></span>
        <a href="#secTyping" class="lnk meta ml-a" id="lnkTyping">Zmień ustawienia pisania ↓</a>
      </div>
      <p class="meta">Po kliknięciu „Wpisz” kliknij okno docelowe na komputerze – masz czas odliczania. „Humanizuj” zamienia tekst na makra, a „Skrypt myszy” generuje sam ruch kursora i scroll (bez pisania i kliknięć, gotowy do zapisu jako .txt). <a href="/api/trace" target="_blank" rel="noopener" class="lnk">Co wysłano?</a></p>
      <details>
        <summary>Makra – ściąga (kliknij, aby wstawić)</summary>
        <table class="files macro">
          <tr><td><code>{ENTER}</code> <code>{TAB}</code> <code>{ESC}</code> <code>{BACKSPACE}</code> <code>{DELETE}</code> <code>{SPACE}</code></td><td>klawisze</td></tr>
          <tr><td><code>{UP}</code> <code>{DOWN}</code> <code>{LEFT}</code> <code>{RIGHT}</code> <code>{HOME}</code> <code>{END}</code> <code>{PGUP}</code> <code>{PGDN}</code></td><td>nawigacja</td></tr>
          <tr><td><code>{F1}</code>…<code>{F12}</code> <code>{INSERT}</code> <code>{CAPSLOCK}</code> <code>{PRINTSCREEN}</code> <code>{MENU}</code></td><td>inne</td></tr>
          <tr><td><code>{TAB 3}</code></td><td>powtórz 3 razy</td></tr>
          <tr><td><code>{CTRL+C}</code> <code>{ALT+TAB}</code> <code>{CTRL+SHIFT+ESC}</code> <code>{WIN+R}</code> <code>{WIN}</code></td><td>skróty: CTRL SHIFT ALT ALTGR WIN</td></tr>
          <tr><td><code>{DELAY 500}</code></td><td>pauza (ms)</td></tr>
          <tr><td><code>{MOUSE 100 -50}</code></td><td>przesuń kursor o dx dy</td></tr>
          <tr><td><code>{CLICK}</code> <code>{CLICK RIGHT}</code> <code>{CLICK MIDDLE 2}</code> <code>{DBLCLICK}</code></td><td>klik</td></tr>
          <tr><td><code>{MOUSEDOWN}</code> … <code>{MOUSEUP}</code></td><td>przeciąganie</td></tr>
          <tr><td><code>{SCROLL 3}</code> <code>{SCROLL -3}</code></td><td>kółko (+ w górę)</td></tr>
          <tr><td><code>{REPEAT 5}</code> <code>{REPEAT INF}</code> <code>{REPEAT 10M}</code></td><td>powtarzaj cały tekst: razy / bez końca / czas (S, M, H)</td></tr>
          <tr><td><code>{REPEAT 5 2000}</code></td><td>…z przerwą 2000 ms</td></tr>
          <tr><td><code>{{</code></td><td>dosłowne „{”</td></tr>
        </table>
        <p class="meta">Nazwy tylko WIELKIMI literami – <code>{x}</code>, <code>{left}</code> czy nieznane komendy zostają wpisane jak tekst. Ruch myszy jest względny; przy włączonym „Zwiększ precyzję wskaźnika” w Windows odległości nie są dokładne. <code>{MOUSE -5000 -5000}</code> zawsze trafia w lewy górny róg.</p>
      </details>
    </div>

    <div id="tabLive" hidden>
      <input id="liveInput" class="live-inp" type="text" autocomplete="off" autocorrect="off" autocapitalize="off" spellcheck="false" placeholder="Kliknij tutaj i pisz na żywo (PC i telefon)…">
      <div class="row mt-6">
        <span class="meta" id="liveLog">Kliknij pole powyżej, aby wysyłać klawisze od razu</span>
        <button type="button" class="sec sm ml-a" id="btnLiveRel">Puść wszystko</button>
      </div>

      <div class="kgrp">
        <div class="klbl"><span>Modyfikatory</span><span>1× = następny klawisz · 2× = przytrzymaj · 3× = wył.</span></div>
        <div class="krow">
          <button type="button" class="kbtn" data-mod="1">Ctrl</button>
          <button type="button" class="kbtn" data-mod="2">Shift</button>
          <button type="button" class="kbtn" data-mod="4">Alt</button>
          <button type="button" class="kbtn" data-mod="64">AltGr</button>
          <button type="button" class="kbtn" data-mod="8">Win</button>
        </div>
      </div>

      <div class="kgrp">
        <div class="klbl"><span>Klawisze specjalne i nawigacja</span></div>
        <div class="krow">
          <button type="button" class="kbtn" data-key="41">Esc</button>
          <button type="button" class="kbtn" data-key="43">Tab</button>
          <button type="button" class="kbtn" data-key="40">Enter</button>
          <button type="button" class="kbtn" data-key="42">Bksp</button>
          <button type="button" class="kbtn" data-key="76">Del</button>
          <button type="button" class="kbtn" data-key="73">Ins</button>
          <button type="button" class="kbtn" data-key="70">PrtSc</button>
          <button type="button" class="kbtn" data-key="101">Menu</button>
          <button type="button" class="kbtn" data-key="57">Caps</button>
        </div>
        <div class="krow mt-5">
          <button type="button" class="kbtn" data-key="80">←</button>
          <button type="button" class="kbtn" data-key="82">↑</button>
          <button type="button" class="kbtn" data-key="81">↓</button>
          <button type="button" class="kbtn" data-key="79">→</button>
          <button type="button" class="kbtn" data-key="74">Home</button>
          <button type="button" class="kbtn" data-key="77">End</button>
          <button type="button" class="kbtn" data-key="75">PgUp</button>
          <button type="button" class="kbtn" data-key="78">PgDn</button>
        </div>
      </div>

      <div class="kgrp">
        <div class="klbl"><span>Skróty</span></div>
        <div class="krow">
          <button type="button" class="kbtn" data-combo="1,6">Ctrl+C</button>
          <button type="button" class="kbtn" data-combo="1,25">Ctrl+V</button>
          <button type="button" class="kbtn" data-combo="1,27">Ctrl+X</button>
          <button type="button" class="kbtn" data-combo="1,29">Ctrl+Z</button>
          <button type="button" class="kbtn" data-combo="1,4">Ctrl+A</button>
          <button type="button" class="kbtn" data-combo="4,43">Alt+Tab</button>
          <button type="button" class="kbtn" data-combo="4,61">Alt+F4</button>
          <button type="button" class="kbtn" data-combo="8,0">Win</button>
          <button type="button" class="kbtn" data-combo="8,21">Win+R</button>
          <button type="button" class="kbtn" data-combo="8,15">Win+L</button>
          <button type="button" class="kbtn" data-combo="3,41">Ctrl+Shift+Esc</button>
          <button type="button" class="kbtn" data-combo="5,76">Ctrl+Alt+Del</button>
        </div>
      </div>

      <details class="mt-10">
        <summary>Klawisze funkcyjne (F1–F12)</summary>
        <div class="krow">
          <button type="button" class="kbtn" data-key="58">F1</button>
          <button type="button" class="kbtn" data-key="59">F2</button>
          <button type="button" class="kbtn" data-key="60">F3</button>
          <button type="button" class="kbtn" data-key="61">F4</button>
          <button type="button" class="kbtn" data-key="62">F5</button>
          <button type="button" class="kbtn" data-key="63">F6</button>
          <button type="button" class="kbtn" data-key="64">F7</button>
          <button type="button" class="kbtn" data-key="65">F8</button>
          <button type="button" class="kbtn" data-key="66">F9</button>
          <button type="button" class="kbtn" data-key="67">F10</button>
          <button type="button" class="kbtn" data-key="68">F11</button>
          <button type="button" class="kbtn" data-key="69">F12</button>
        </div>
      </details>

      <div class="kgrp mouse-grp">
        <div class="row">
          <span class="subhead">Mysz / Touchpad</span>
          <label class="meta sens-lbl ml-a">
            Czułość <input type="range" id="mouseSens" min="0.5" max="4" step="0.25" value="1.5" class="sens-rng">
            <span id="sensVal">1.5×</span>
          </label>
          <button type="button" class="sec sm" id="btnLock">Przechwyć kursor</button>
        </div>
        <div id="pad" class="pad">
          <span id="padHint">Przesuwaj palcem lub przeciągaj myszą · 1 palec klik = LPM · 2 palce klik = PPM · 2 palce = scroll</span>
        </div>
        <div class="mbtns">
          <button type="button" class="sec" data-mbtn="1">Lewy (LPM)</button>
          <button type="button" class="sec" data-mbtn="4">Środ.</button>
          <button type="button" class="sec" data-mbtn="2">Prawy (PPM)</button>
          <button type="button" class="sec" data-mscr="3" title="Scroll w górę">▲</button>
          <button type="button" class="sec" data-mscr="-3" title="Scroll w dół">▼</button>
        </div>
      </div>
    </div>
  </section>

  <section>
    <h2>Pliki</h2>
    <div id="vols"><p class="meta">wczytywanie…</p></div>
    <div class="row mt-6">
      <input type="file" id="upFile" accept=".txt,text/plain">
      <select id="upVol"></select>
      <button type="button" id="btnUp" disabled>Wyślij</button>
    </div>
    <div class="bar" id="upBarWrap" hidden><i id="upBar"></i></div>
    <p class="meta">Pliki tekstowe w UTF-8. ★ = plik wpisywany po krótkim naciśnięciu BOOT (bez gwiazdki: tekst testowy).</p>
    <div class="row">
      <button type="button" class="sec" id="btnRefresh">Odśwież listę</button>
      <a href="/config" class="lnk meta ml-a" data-page="config">Ustawienia pendrive’a USB →</a>
    </div>
  </section>

  <section id="secTyping">
    <h2>Ustawienia pisania</h2>
    <p class="meta mb-10">Wspólne ustawienia dla wpisywania z pola tekstu, plików, przycisku BOOT oraz konwertera „Humanizuj”.</p>
    <form id="fSettings">
      <fieldset class="sgrp">
        <legend>Tempo pisania</legend>
        <div class="grid">
          <label>Przerwa między znakami (ms)<input type="number" name="charDelayMs" min="0" max="5000"></label>
          <label>Rozrzut między znakami ± (ms)<input type="number" name="jitterMs" min="0" max="5000"></label>
          <label>Czas wciśnięcia klawisza (ms)<input type="number" name="holdMs" min="1" max="500"></label>
          <label>Przerwa po Enter (ms)<input type="number" name="enterDelayMs" min="0" max="5000"></label>
          <label>Opóźnienie startu / odliczanie (s)<input type="number" name="startDelayS" min="0" max="60" step="0.5"></label>
        </div>
      </fieldset>

      <fieldset class="sgrp">
        <legend>Powtarzanie</legend>
        <div class="grid">
          <label>Tryb powtarzania<select name="repeatMode">
            <option value="once">raz</option>
            <option value="count">określoną liczbę razy</option>
            <option value="infinite">bez końca (do Stop)</option>
            <option value="duration">przez określony czas</option>
          </select></label>
          <label data-rep="count">Ile razy<input type="number" name="repeatCount" min="1" max="10000"></label>
          <label data-rep="duration">Jak długo (min)<input type="number" name="repeatDurationMin" min="0.1" max="10080" step="0.1"></label>
          <label data-rep="count infinite duration">Przerwa między powtórzeniami (s)<input type="number" name="repeatGapS" min="0" max="3600" step="0.1"></label>
        </div>
        <p class="meta mt-6 mb-0">Makro <code>{REPEAT …}</code> w treści tekstu lub pliku ma pierwszeństwo. Przycisk „Humanizuj” wstawia wybrane tutaj powtarzanie jako makro.</p>
      </fieldset>

      <fieldset class="sgrp">
        <legend>Symulacja człowieka (w locie i „Humanizuj”)</legend>
        <div class="row mb-10">
          <span class="meta">Profile:</span>
          <button type="button" class="sec sm" data-hpreset="ide_fast">IDE – Programista</button>
          <button type="button" class="sec sm" data-hpreset="ide_calm">IDE – Spokojny</button>
          <button type="button" class="sec sm" data-hpreset="notes">Zamyślony / notatki</button>
          <button type="button" class="sec sm" data-hpreset="clean">Szybki bez błędów</button>
        </div>
        <div class="grid">
          <label class="check full chk-strong"><input type="checkbox" name="humanize"> Stosuj automatycznie w locie (rytm, ergonomia QWERTY, 2KRO, płynna mysz + błędy i pauzy dla czystego tekstu)</label>
          <label>Literówki i poprawki (%)<input type="number" name="humanTypoPct" min="0" max="15"></label>
          <label>Przestoje na końcu linii/bloku (%)<input type="number" name="humanPausePct" min="0" max="100"></label>
          <label>Losowość czasu przestojów ± (%)<input type="number" name="humanJitterPct" min="0" max="80"></label>
          <label>Falowanie tempa i mikro-pauzy IDE (%)<input type="number" name="humanBurstPct" min="0" max="100"></label>
          <label class="check full"><input type="checkbox" name="humanRollover"> 2-key rollover (lekkie nachodzenie naprzemiennych liter) i płynne trzymanie Shift</label>
          <label class="check full"><input type="checkbox" name="humanMouse"> Płynne ruchy myszą (krzywa Béziera) i scroll podczas dłuższych przestojów (bez kliknięć i Alt+Tab)</label>
        </div>
        <p class="meta mt-6 mb-0">Gdy tekst ma już makra z „Humanizuj”, silnik w locie automatycznie wstrzymuje tylko błędy i długie pauzy (bez dublowania), ale nadal zachowuje ludzki rytm klawiszy, zmienny czas wciśnięcia, 2KRO i płynną mysz.</p>
      </fieldset>

      <fieldset class="sgrp">
        <legend>Kod, wcięcia i układ klawiatury</legend>
        <div class="grid">
          <label>Spacje na początku linii → Tab<select name="spacesToTab">
            <option value="0">wyłączone</option>
            <option value="2">2 spacje → Tab</option>
            <option value="4">4 spacje → Tab</option>
          </select></label>
          <label class="check full"><input type="checkbox" name="resetIndent"> Resetuj auto-wcięcie IDE po Enter (naprawia rozjeżdżanie wcięć Pythona w VS Code / PyCharm)</label>
          <label class="check full"><input type="checkbox" name="macros"> Interpretuj makra w tekście – {ENTER}, {DELAY 500}, {MOUSE 10 0}… (wyłącz, by wpisać tekst dosłownie)</label>
          <label class="check full"><input type="checkbox" name="tildeDeadKey"> Tylda (~) jako klawisz martwy (Polski programisty w Windows)</label>
        </div>
        <p class="meta mt-6 mb-0">Wcięcia (Spacje → Tab i reset auto-wcięcia IDE) działają w locie oraz są stosowane przez przycisk „Humanizuj”.</p>
      </fieldset>

      <div class="row mt-10">
        <button type="submit">Zapisz ustawienia pisania</button>
        <span class="meta" id="speed"></span>
        <span class="meta warn ml-a" id="dirtyHint" hidden>niezapisane zmiany</span>
      </div>
    </form>
  </section>
</div>

<div id="pageConfig" hidden>
  <section>
    <h2>Sprzęt i interfejsy</h2>
    <div class="stack">
      <label class="chk-inline">
        <input type="checkbox" id="cfgLcdFlip">
        <span>Obróć ekran urządzenia o 180° <span class="meta">(zapisywane od razu, bez restartu)</span></span>
      </label>
      <label class="chk-inline">
        <input type="checkbox" id="usbDisk">
        <span>Pendrive USB widoczny w komputerze <span class="meta">(wymaga restartu urządzenia)</span></span>
      </label>
    </div>
  </section>

  <section>
    <h2>Tożsamość urządzenia (USB i sieć)</h2>
    <form id="fIdent" class="grid">
      <label class="full">Gotowy profil
        <select id="idPreset">
          <option value="">Własne</option>
          <option value="keychron">Keychron V3 Max (3434:0933)</option>
          <option value="logik120">Logitech K120 Keyboard (046D:C31C)</option>
          <option value="dell216">Dell KB216 Wired Keyboard (413C:2113)</option>
          <option value="cherry">Cherry KC 1000 (046A:0023)</option>
          <option value="g502">Logitech G502 HERO (046D:C08B)</option>
        </select>
      </label>
      <label>Producent (USB)<input type="text" name="manufacturer" maxlength="32" required autocomplete="off"></label>
      <label>Nazwa produktu (USB)<input type="text" name="product" maxlength="32" required autocomplete="off"></label>
      <label>VID (hex)<input type="text" name="vid" maxlength="4" pattern="[0-9a-fA-F]{1,4}" required autocomplete="off"></label>
      <label>PID (hex)<input type="text" name="pid" maxlength="4" pattern="[0-9a-fA-F]{1,4}" required autocomplete="off"></label>
      <label class="full">Nazwa w sieci (mDNS .local / DHCP)<input type="text" name="hostname" maxlength="32" pattern="[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?" required autocomplete="off"></label>
      <div class="row full"><button type="submit">Zapisz i uruchom ponownie</button></div>
    </form>
    <p class="meta" id="idHint">Zmiana wymaga restartu (urządzenie ponownie zgłosi się po USB). Deskryptory USB działają w wersji prod.</p>
  </section>

  <section>
    <h2>WiFi</h2>
    <p class="meta" id="staState"></p>
    <div id="nets"></div>
    <form id="fNet" class="grid">
      <label>Nazwa sieci<input type="text" name="ssid" maxlength="32" required list="scanList" autocomplete="off"></label>
      <label>Hasło<input type="password" name="password" maxlength="63" placeholder="puste = otwarta / bez zmian" autocomplete="new-password"></label>
      <div class="row full"><button type="submit">Dodaj / zmień hasło</button><button type="button" class="sec" id="btnScan">Skanuj okolicę</button></div>
    </form>
    <datalist id="scanList"></datalist>
    <div id="scanRes"></div>
    <p class="meta">Urządzenie samo łączy się z najsilniejszą zapisaną siecią w zasięgu. Własna sieć urządzenia działa zawsze (192.168.4.1).</p>
    <details class="mt-10">
      <summary>Własna sieć urządzenia (AP)</summary>
      <form id="fAp" class="grid">
        <label>Nazwa<input type="text" name="apSsid" maxlength="32" required></label>
        <label>Hasło<input type="password" name="apPassword" minlength="8" maxlength="63" placeholder="bez zmian" autocomplete="new-password"></label>
        <div class="row full"><button type="submit">Zapisz i uruchom ponownie</button></div>
      </form>
    </details>
  </section>
</div>
</main>

<div id="toast"></div>
<dialog id="dlg">
  <p id="dlgMsg"></p>
  <div class="row dlg-act">
    <button type="button" class="sec" id="dlgCancel">Anuluj</button>
    <button type="button" id="dlgOk">Potwierdź</button>
  </div>
</dialog>
<script src="/app.js" defer></script>
</body>
</html>
)KBEMU";

static const char kAppCss[] = R"KBEMU(:root{--bg:#f4f4f1;--card:#fff;--fg:#1c1c1a;--mute:#6b6b66;--line:#dcdcd6;--acc:#1f6f5c;--warn:#b5651d;--err:#b3261e;--ok:#2e7d32}
@media(prefers-color-scheme:dark){:root{--bg:#141413;--card:#1e1e1c;--fg:#ececea;--mute:#9a9a94;--line:#34342f;--acc:#4fb39a;--warn:#e0a060;--err:#ef6b62;--ok:#6cc070}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif}
main{max-width:680px;margin:0 auto;padding:16px}
header{display:flex;align-items:center;gap:10px;margin:4px 0 14px;flex-wrap:wrap}
h1{font-size:20px;margin:0;letter-spacing:.02em}
h2{font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--mute);margin:0 0 10px}
.dot{width:9px;height:9px;border-radius:50%;background:var(--err);flex:none}
.dot.on{background:var(--ok)}
.pnav{display:flex;gap:4px;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:3px}
.navbtn{text-decoration:none;color:var(--mute);padding:4px 10px;border-radius:6px;font-size:13px;font-weight:600}
.navbtn.on{background:var(--acc);color:#fff}
.net{margin-left:auto;color:var(--mute);font-size:13px;text-align:right}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:12px}
.banner{border-color:var(--warn)}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.stack{display:flex;flex-direction:column;gap:10px}
.ml-a{margin-left:auto}
.mt-5{margin-top:5px}.mt-6{margin-top:6px}.mt-8{margin-top:8px}.mt-10{margin-top:10px}
.mb-0{margin-bottom:0}.mb-10{margin-bottom:10px}
.lnk{color:inherit}
.sm{padding:5px 10px;font-size:13px}
.badge{font-weight:600;padding:3px 10px;border-radius:99px;background:var(--line)}
.badge.typing{background:var(--acc);color:#fff}.badge.countdown,.badge.paused{background:var(--warn);color:#fff}
.bar{height:8px;background:var(--line);border-radius:99px;overflow:hidden;margin:10px 0 6px}
.bar>i{display:block;height:100%;width:0;background:var(--acc);transition:width .25s}
.meta{color:var(--mute);font-size:13px;font-variant-numeric:tabular-nums}
.warn{color:var(--warn)}
textarea{width:100%;min-height:180px;resize:vertical;font:14px/1.4 ui-monospace,Consolas,monospace}
textarea,select,input[type=number],input[type=text],input[type=password]{background:var(--bg);color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:8px}
button{font:inherit;font-weight:600;border:0;border-radius:6px;padding:9px 16px;background:var(--acc);color:#fff;cursor:pointer}
button.sec{background:var(--line);color:var(--fg)}
button.stop{background:var(--err)}
button:disabled{opacity:.4;cursor:default}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px 14px}
.grid label{display:flex;flex-direction:column;gap:4px;font-size:13px;color:var(--mute)}
.grid label[hidden]{display:none}
.grid input,.grid select{width:100%}
.grid input[type=checkbox]{width:auto;flex:none;margin:0}
.full{grid-column:1/-1}
.check{flex-direction:row!important;align-items:center;gap:8px!important;cursor:pointer}
.chk-strong{color:var(--fg)!important;font-weight:600}
.chk-inline{display:flex;align-items:center;gap:8px;font-size:13px;color:var(--fg);cursor:pointer}
.chk-inline input[type=checkbox]{width:auto;margin:0;flex:none}
.sgrp{border:1px solid var(--line);border-radius:8px;padding:12px;margin:0 0 12px}
.sgrp legend{font-size:12px;font-weight:700;text-transform:uppercase;letter-spacing:.06em;color:var(--acc);padding:0 6px}
details summary{cursor:pointer;font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--mute)}
details[open] summary{margin-bottom:10px}
#toast{position:fixed;left:50%;bottom:18px;transform:translateX(-50%);background:var(--fg);color:var(--bg);padding:9px 16px;border-radius:8px;opacity:0;transition:opacity .2s;pointer-events:none;max-width:90vw;z-index:20}
#toast.show{opacity:1}#toast.err{background:var(--err);color:#fff}
dialog{background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:16px;max-width:420px;width:calc(100% - 32px)}
dialog::backdrop{background:rgba(0,0,0,.45)}
#dlgMsg{margin:0 0 14px;font-size:15px}
.dlg-act{justify-content:flex-end}
.files{width:100%;border-collapse:collapse;margin:4px 0 12px;font-size:14px}
.files td{padding:6px 4px;border-top:1px solid var(--line);vertical-align:middle}
.files td.name{word-break:break-all}
.files td.num{text-align:right;color:var(--mute);white-space:nowrap;font-variant-numeric:tabular-nums}
.files td.act{text-align:right;white-space:nowrap}
.files td.act a{color:inherit;font-size:13px;margin-right:6px}
.files button{padding:4px 9px;font-size:13px}
button.star{background:none;color:var(--mute);font-size:18px;padding:2px 6px}
button.star.on{color:var(--warn)}
.vh{display:flex;justify-content:space-between;align-items:baseline;font-weight:600;margin-top:6px}
input[type=file]{max-width:100%;font-size:13px}
code{font:13px ui-monospace,Consolas,monospace;background:var(--bg);border:1px solid var(--line);border-radius:4px;padding:0 4px;white-space:nowrap}
.macro td{font-size:13px;line-height:1.9}.macro td:last-child{color:var(--mute);text-align:right}
.macro code{cursor:pointer;padding:2px 5px;transition:background .12s,border-color .12s,color .12s}
.macro code:hover{background:var(--acc);border-color:var(--acc);color:#fff}
.macro code:active{opacity:.75}
.tabs{display:flex;gap:4px;align-items:center;border-bottom:1px solid var(--line);margin:-4px 0 12px;padding-bottom:6px;flex-wrap:wrap}
.tab{background:none;color:var(--mute);padding:6px 12px;border-radius:6px;font-size:13px;text-transform:uppercase;letter-spacing:.06em}
.tab.on{background:var(--acc);color:#fff}
.live-inp{width:100%;font:15px/1.4 ui-monospace,Consolas,monospace;padding:12px;border:2px dashed var(--line);border-radius:8px;background:var(--bg);color:var(--fg);outline:none;transition:border-color .15s}
.live-inp:focus{border-style:solid;border-color:var(--acc)}
.kgrp{margin-top:10px}
.mouse-grp{margin-top:14px;padding-top:12px;border-top:1px solid var(--line)}
.subhead{font-size:13px;font-weight:600;text-transform:uppercase;letter-spacing:.06em;color:var(--mute)}
.sens-lbl{display:flex;align-items:center;gap:6px}
.sens-rng{width:90px}
.klbl{font-size:12px;color:var(--mute);margin-bottom:5px;display:flex;align-items:center;justify-content:space-between;gap:8px}
.krow{display:flex;gap:5px;flex-wrap:wrap}
.kbtn{padding:6px 10px;font-size:13px;background:var(--line);color:var(--fg);border-radius:6px;user-select:none;-webkit-user-select:none;touch-action:manipulation;min-width:36px}
.kbtn.latch{background:var(--warn);color:#fff}
.kbtn.lock{background:var(--acc);color:#fff;box-shadow:inset 0 0 0 2px var(--fg)}
.kbtn.down{background:var(--acc);color:#fff}
.pad{height:175px;border:2px dashed var(--line);border-radius:8px;background:var(--bg);touch-action:none;user-select:none;-webkit-user-select:none;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;padding:12px;color:var(--mute);font-size:13px;cursor:crosshair;margin-top:8px}
.pad.locked{border-style:solid;border-color:var(--acc);color:var(--fg)}
.mbtns{display:grid;grid-template-columns:1fr auto 1fr auto auto;gap:6px;margin-top:8px}
.mbtns button{padding:10px 10px;font-size:13px;user-select:none;-webkit-user-select:none;touch-action:manipulation}
.live-dot{display:inline-block;width:8px;height:8px;border-radius:50%;background:var(--mute);margin-right:5px;vertical-align:middle}
.live-dot.on{background:var(--ok)}.live-dot.warn{background:var(--warn)}.live-dot.err{background:var(--err)}
@media(max-width:480px){.grid{grid-template-columns:1fr}.files td.act a{display:none}.pad{height:150px}.net{width:100%;text-align:left;margin-left:0}}
)KBEMU";

static const char kAppJs[] = R"KBEMU(const $ = id => document.getElementById(id);
const H = {'X-KBEmu': '1'};
let state = 'idle', usb = false, toastT, curPage = 'panel';

function toast(msg, err) {
  const t = $('toast'); t.textContent = msg; t.className = 'show' + (err ? ' err' : '');
  clearTimeout(toastT); toastT = setTimeout(() => t.className = '', 3000);
}

function askConfirm(msg) {
  return new Promise(resolve => {
    const dlg = $('dlg'), ok = $('dlgOk'), cancel = $('dlgCancel');
    $('dlgMsg').textContent = msg;
    const finish = val => {
      ok.onclick = cancel.onclick = dlg.oncancel = null;
      if (dlg.open) dlg.close();
      resolve(val);
    };
    ok.onclick = () => finish(true);
    cancel.onclick = () => finish(false);
    dlg.oncancel = e => { e.preventDefault(); finish(false); };
    dlg.showModal();
  });
}

function el(tag, props = {}, ...kids) {
  const e = document.createElement(tag);
  Object.assign(e, props);
  e.append(...kids);
  return e;
}

async function api(url, body, type) {
  const opt = {method: body === undefined ? 'GET' : 'POST', headers: {...H}};
  if (body !== undefined) { opt.body = body; if (type) opt.headers['Content-Type'] = type; }
  const r = await fetch(url, opt);
  const j = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(j.error || ('HTTP ' + r.status));
  return j;
}

// --- Nawigacja: Panel (/) vs Konfiguracja (/config) ---
function pageFromPath() {
  return location.pathname === '/config' || location.hash === '#config' ? 'config' : 'panel';
}

function setPage(page, push) {
  curPage = page === 'config' ? 'config' : 'panel';
  $('pagePanel').hidden = curPage !== 'panel';
  $('pageConfig').hidden = curPage !== 'config';
  document.querySelectorAll('.navbtn[data-page]').forEach(a => a.classList.toggle('on', a.dataset.page === curPage));
  document.title = curPage === 'config' ? 'KB-Emu · Konfiguracja' : 'KB-Emu';
  updateConfigBanner();
  if (curPage !== 'panel' && liveActive) setLiveMode(false);
  if (push) {
    const target = curPage === 'config' ? '/config' : '/';
    if (location.pathname !== target) history.pushState({page: curPage}, '', target);
  }
}

document.addEventListener('click', e => {
  const link = e.target.closest('a[data-page]');
  if (!link || e.metaKey || e.ctrlKey || e.shiftKey || e.altKey || e.button !== 0) return;
  e.preventDefault();
  setPage(link.dataset.page, true);
  window.scrollTo({top: 0, behavior: 'smooth'});
});
window.addEventListener('popstate', () => setPage(pageFromPath(), false));

function updateConfigBanner() {
  const show = curPage === 'config' && state !== 'idle';
  $('cfgActiveBanner').hidden = !show;
}

function renderNet(w) {
  const box = $('net');
  box.replaceChildren();
  box.append(document.createTextNode(`AP ${w.apSsid}: ${w.apIp}`));
  if (w.staConnected) {
    box.append(document.createElement('br'), document.createTextNode(`${w.staSsid}: ${w.staIp} (${w.hostname}.local)`));
  }
}

function render(s) {
  state = s.state; usb = s.usb;
  const b = $('state'); b.textContent = s.label; b.className = 'badge ' + s.state;
  $('bar').style.width = s.percent + '%';
  const rep = s.timeLeftMs ? ` · zostało ${fmtTime(s.timeLeftMs)}`
    : (s.passes !== 1 && s.state !== 'idle' ? ` · przejście ${s.pass}/${s.passes || '∞'}` : '');
  const progTxt = s.total
    ? `${s.source} · ${s.percent}%${rep} · ${s.position}/${s.total} B · wpisano ${s.typed}` + (s.skipped ? ` · pominięto ${s.skipped}` : '')
    : '\u00A0';
  $('progress').textContent = progTxt;
  $('countdown').textContent = s.state === 'countdown' ? `start za ${(s.countdownMs / 1000).toFixed(1)} s` : '';
  $('usbWarn').textContent = !s.usb ? 'komputer nie widzi klawiatury' : (s.caps ? 'Caps Lock włączony (zostanie wyłączony)' : '');
  const pauseLabel = s.state === 'paused' ? 'Wznów' : 'Pauza';
  $('btnPause').textContent = pauseLabel;
  $('btnPause').disabled = $('btnStop').disabled = s.state === 'idle';
  $('bState').textContent = s.label;
  $('bState').className = 'badge ' + s.state;
  $('bInfo').textContent = s.state === 'countdown'
    ? `${s.source} · start za ${(s.countdownMs / 1000).toFixed(1)} s`
    : `${s.source} · ${s.percent}%${rep}`;
  $('bPause').textContent = pauseLabel;
  updateConfigBanner();
  $('btnType').disabled = s.state !== 'idle' || !s.usb;
  updateTypeButtons();
  updateLiveStatus();
  const w = s.wifi;
  renderNet(w);
  $('staState').textContent = 'Sieć: ' + w.staState;
  if (w.staConnected !== lastConn) { lastConn = w.staConnected; loadWifi(); }
  if (s.monitor) {
    const m = s.monitor;
    $('monState').textContent = m.online ? `dane z PC: aktywne (${m.pageName})` : 'dane z PC: brak';
    document.querySelectorAll('[data-mmode]').forEach(btn => btn.className = btn.dataset.mmode === m.mode ? '' : 'sec');
    document.querySelectorAll('[data-mpage]').forEach(btn => btn.className = +btn.dataset.mpage === m.page ? '' : 'sec');
    $('mailAlert').checked = !!m.mailAlert;
    const infoParts = [];
    if (m.tempOk && typeof m.temp === 'number') infoParts.push(`Temp: ${m.temp.toFixed(1)} °C`);
    if (m.mail >= 0) infoParts.push(`Poczta: ${m.mail}`);
    $('mailCount').textContent = infoParts.join(' · ');
  }
}

function connect() {
  const es = new EventSource('/events');
  es.addEventListener('status', e => render(JSON.parse(e.data)));
  es.onopen = () => $('live').classList.add('on');
  es.onerror = () => $('live').classList.remove('on');
}

function fillSettings(d) {
  const f = $('fSettings'), t = d.typer;
  f.charDelayMs.value = t.charDelayMs; f.jitterMs.value = t.jitterMs; f.holdMs.value = t.holdMs;
  f.enterDelayMs.value = t.enterDelayMs ?? 120;
  f.startDelayS.value = t.startDelayMs / 1000;
  f.tildeDeadKey.checked = !!t.tildeDeadKey;
  f.macros.checked = !!t.macros;
  f.repeatMode.value = t.repeatMode; f.repeatCount.value = t.repeatCount;
  f.repeatDurationMin.value = +(t.repeatDurationS / 60).toFixed(1); f.repeatGapS.value = t.repeatGapMs / 1000;
  f.humanize.checked = !!t.humanize;
  f.humanTypoPct.value = t.humanTypoPct ?? 3;
  f.humanPausePct.value = t.humanPausePct ?? 35;
  f.humanJitterPct.value = t.humanJitterPct ?? 45;
  f.humanBurstPct.value = t.humanBurstPct ?? 40;
  f.humanRollover.checked = t.humanRollover !== false;
  f.humanMouse.checked = t.humanMouse !== false;
  f.spacesToTab.value = String(t.spacesToTab ?? 0);
  f.resetIndent.checked = !!t.resetIndent;
  $('cfgLcdFlip').checked = !!d.lcdFlip;
  $('dirtyHint').hidden = true;
  updateRepeatFields();
  updateTypingSummary();
  updateSpeed();
}

function fmtTime(ms) {
  const t = Math.ceil(ms / 1000), h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60, s = t % 60;
  return (h ? h + ':' + String(m).padStart(2, '0') : m) + ':' + String(s).padStart(2, '0');
}

function updateTypingSummary() {
  const f = $('fSettings');
  const parts = [];
  switch (f.repeatMode.value) {
    case 'count': parts.push(`powtarzanie: ${Math.max(1, parseInt(f.repeatCount.value || '1', 10))}×`); break;
    case 'infinite': parts.push('powtarzanie: bez końca'); break;
    case 'duration': {
      const sec = Math.max(1, Math.round(parseFloat(f.repeatDurationMin.value || '1') * 60));
      parts.push(`powtarzanie: ${fmtTime(sec * 1000)}`);
      break;
    }
  }
  if (f.humanize.checked) parts.push(f.humanRollover.checked ? 'człowiek w locie (2KRO)' : 'człowiek w locie');
  if (+f.spacesToTab.value > 0) parts.push(`${f.spacesToTab.value} spacje→Tab`);
  if (f.resetIndent.checked) parts.push('reset wcięcia IDE');
  if (!f.macros.checked) parts.push('makra WYŁ');
  $('repInfo').textContent = parts.length ? 'Aktywne: ' + parts.join(' · ') : 'Tryb standardowy (raz, bez symulacji w locie)';
}

function updateRepeatFields() {
  const mode = $('fSettings').repeatMode.value;
  document.querySelectorAll('[data-rep]').forEach(l => l.hidden = !l.dataset.rep.split(' ').includes(mode));
}

function updateSpeed() {
  const f = $('fSettings'), per = (+f.charDelayMs.value || 0) + (+f.holdMs.value || 0);
  $('speed').textContent = per > 0 ? `≈ ${Math.round(60000 / per)} znaków/min` : '';
}

let rawBeforeHuman = null;
function isAlreadyHumanized(t) {
  return /\{(DELAY|SLEEP|WAIT)\s+\d+\}|\{(BKSP|BACKSPACE)\s+\d+\}|\{(MOUSE|MOVE)\s+-?\d+|\{SCROLL\s+-?\d+\}|\{CTRL\+BKSP\}|\{SHIFT\+(HOME\s+2|END)\}/.test(t);
}

const enc = new TextEncoder();
function updateTextInfo() {
  const t = $('text').value, bytes = enc.encode(t).length;
  const hum = isAlreadyHumanized(t);
  $('textInfo').textContent = t ? `${[...t].length} znaków · ${(bytes / 1024).toFixed(1)} KB` +
    (bytes > 32768 ? ' – za dużo (max 32 KB)' : '') + (hum ? ' · zhumanizowany' : '') : '';
  $('btnHumanize').disabled = !t || hum;
  if (!t || !hum) $('btnUndoHuman').hidden = !rawBeforeHuman || t === rawBeforeHuman;
}

$('text').addEventListener('input', updateTextInfo);
function insertMacro(snippet) {
  const ta = $('text');
  const start = ta.selectionStart ?? ta.value.length;
  const end = ta.selectionEnd ?? ta.value.length;
  ta.value = ta.value.slice(0, start) + snippet + ta.value.slice(end);
  const pos = start + snippet.length;
  ta.focus();
  ta.setSelectionRange(pos, pos);
  updateTextInfo();
}
document.querySelectorAll('.macro code').forEach(c => {
  c.title = 'Kliknij, aby wstawić do tekstu';
  c.setAttribute('role', 'button');
  c.tabIndex = 0;
  c.addEventListener('mousedown', e => e.preventDefault());
  c.addEventListener('click', () => insertMacro(c.textContent));
  c.addEventListener('keydown', e => {
    if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); insertMacro(c.textContent); }
  });
});

$('fSettings').addEventListener('input', () => {
  updateSpeed();
  updateTypingSummary();
  $('dirtyHint').hidden = false;
});
$('fSettings').addEventListener('change', () => {
  updateRepeatFields();
  updateTypingSummary();
  $('dirtyHint').hidden = false;
});

const HUMAN_PRESETS = {
  ide_fast: { label: 'IDE – Programista', charDelayMs: 55, jitterMs: 25, holdMs: 65, enterDelayMs: 140,
    humanize: true, humanTypoPct: 3, humanPausePct: 35, humanJitterPct: 45, humanBurstPct: 45, humanRollover: true, humanMouse: true },
  ide_calm: { label: 'IDE – Spokojny', charDelayMs: 85, jitterMs: 35, holdMs: 75, enterDelayMs: 180,
    humanize: true, humanTypoPct: 2, humanPausePct: 50, humanJitterPct: 55, humanBurstPct: 50, humanRollover: true, humanMouse: true },
  notes: { label: 'Zamyślony / notatki', charDelayMs: 115, jitterMs: 45, holdMs: 85, enterDelayMs: 220,
    humanize: true, humanTypoPct: 4, humanPausePct: 65, humanJitterPct: 60, humanBurstPct: 55, humanRollover: false, humanMouse: true },
  clean: { label: 'Szybki bez błędów', charDelayMs: 38, jitterMs: 18, holdMs: 52, enterDelayMs: 120,
    humanize: true, humanTypoPct: 0, humanPausePct: 20, humanJitterPct: 35, humanBurstPct: 30, humanRollover: true, humanMouse: false }
};
document.querySelectorAll('[data-hpreset]').forEach(btn => {
  btn.addEventListener('click', () => {
    const p = HUMAN_PRESETS[btn.dataset.hpreset];
    if (!p) return;
    const f = $('fSettings');
    f.charDelayMs.value = p.charDelayMs;
    f.jitterMs.value = p.jitterMs;
    f.holdMs.value = p.holdMs;
    f.enterDelayMs.value = p.enterDelayMs;
    f.humanize.checked = p.humanize;
    f.humanTypoPct.value = p.humanTypoPct;
    f.humanPausePct.value = p.humanPausePct;
    f.humanJitterPct.value = p.humanJitterPct;
    f.humanBurstPct.value = p.humanBurstPct;
    f.humanRollover.checked = p.humanRollover;
    f.humanMouse.checked = p.humanMouse;
    updateSpeed();
    updateTypingSummary();
    $('dirtyHint').hidden = false;
    toast(`Wczytano profil: ${p.label} – kliknij „Zapisz ustawienia pisania”`);
  });
});

const QWERTY_NBR = {
  a:'qwsz',b:'vghn',c:'xdfv',d:'serfcx',e:'wsdr',f:'drtgvc',g:'ftyhbv',h:'gyujnb',i:'ujko',
  j:'huikmn',k:'jiolm',l:'kop',m:'njk',n:'bhjm',o:'iklp',p:'ol',q:'wa',r:'edft',s:'awedxz',
  t:'rfgy',u:'yhji',v:'cfgb',w:'qase',x:'zsdc',y:'tghu',z:'asx'
};
function randInt(lo, hi) { return lo + Math.floor(Math.random() * (hi - lo + 1)); }
function randBell() { return ((Math.random() + Math.random() + Math.random() + Math.random()) - 2) * 0.5; }
function randJitter(base, jitPct) {
  if (!jitPct) return base;
  const span = base * jitPct / 100;
  return Math.max(70, Math.round(base + (randBell() * 0.85 + (Math.random() - 0.45) * 0.35) * span));
}
function pickNeighbor(ch) {
  const lo = ch.toLowerCase(), nbrs = QWERTY_NBR[lo];
  if (!nbrs) return ch;
  const w = nbrs[Math.floor(Math.random() * nbrs.length)];
  return ch !== lo ? w.toUpperCase() : w;
}
function escBraces(s) { return s.replace(/\{(?=[A-Z])/g, '{{'); }

function buildRepeatMacroFromForm(f) {
  const mode = f.repeatMode.value;
  if (mode === 'once') return '';
  let spec = '';
  if (mode === 'count') {
    spec = String(Math.min(10000, Math.max(1, parseInt(f.repeatCount.value || '1', 10))));
  } else if (mode === 'infinite') {
    spec = 'INF';
  } else if (mode === 'duration') {
    const sec = Math.max(1, Math.round(parseFloat(f.repeatDurationMin.value || '1') * 60));
    if (sec % 3600 === 0) spec = (sec / 3600) + 'H';
    else if (sec % 60 === 0) spec = (sec / 60) + 'M';
    else spec = sec + 'S';
  }
  if (!spec) return '';
  const gapMs = Math.max(0, Math.round(parseFloat(f.repeatGapS.value || '0') * 1000));
  return gapMs > 0 ? `{REPEAT ${spec} ${gapMs}}` : `{REPEAT ${spec}}`;
}

function createMouseIdleHelper() {
  let driftX = 0, driftY = 0;
  return {
    pick(boundX = 240, boundY = 150, minD = 50, maxD = 240) {
      let tx = 0, ty = 0;
      for (let k = 0; k < 8; k++) {
        tx = Math.round(randInt(-boundX, boundX) * 0.85);
        ty = Math.round(randInt(-boundY, boundY) * 0.85);
        const dx = tx - driftX, dy = ty - driftY;
        const d2 = dx * dx + dy * dy;
        if (d2 >= minD * minD && d2 <= maxD * maxD) break;
      }
      let dx = tx - driftX, dy = ty - driftY;
      if (Math.abs(dx) < 25 && Math.abs(dy) < 20) {
        dx = (driftX > 0 ? -1 : 1) * randInt(55, 130);
        dy = (driftY > 0 ? -1 : 1) * randInt(25, 75);
      }
      driftX += dx; driftY += dy;
      return [dx, dy];
    },
    drift() { return [driftX, driftY]; }
  };
}
function scrollSeq(dir, ticks) {
  let s = '';
  for (let k = 0; k < ticks; k++) {
    s += `{SCROLL ${dir}}`;
    if (k + 1 < ticks) s += `{DELAY ${randInt(105, 255)}}`;
  }
  return s;
}

function generateMouseScript(opts) {
  const rep = opts.repeatMacro || '{REPEAT INF}';
  const mh = createMouseIdleHelper();
  const steps = randInt(16, 22);
  let body = '';

  for (let i = 0; i < steps; i++) {
    const pauseBase = Math.random() < 0.28 ? randInt(3200, 6800) : randInt(1200, 3100);
    body += `{DELAY ${randJitter(pauseBase, opts.jitter)}}`;

    const [dx, dy] = mh.pick(240, 150, 55, 240);
    body += `{MOUSE ${dx} ${dy}}`;

    // Czasem krótki drugi ruch po chwili (np. zerknięcie na panel boczny/terminal i powrót na kod)
    if (Math.random() < 0.25) {
      body += `{DELAY ${randJitter(randInt(380, 950), opts.jitter)}}`;
      const [dx2, dy2] = mh.pick(240, 150, 45, 180);
      body += `{MOUSE ${dx2} ${dy2}}`;
    }

    // Okazjonalne płynne scrollowanie (czytanie kodu i powrót tą samą liczbą tików)
    if (Math.random() < 0.36) {
      const ticks = randInt(1, 4);
      const dir = Math.random() < 0.6 ? 1 : -1;
      body += `{DELAY ${randInt(260, 620)}}` + scrollSeq(dir, ticks);
      body += `{DELAY ${randJitter(randInt(1400, 3600), opts.jitter)}}` + scrollSeq(-dir, ticks);
    }
  }

  // Domknięcie pętli z zerowym dryfem netto (bez uciekania kursora przy {REPEAT INF})
  const [rx, ry] = mh.drift();
  if (rx !== 0 || ry !== 0) {
    body += `{DELAY ${randJitter(randInt(900, 2100), opts.jitter)}}`;
    const dist = Math.hypot(rx, ry);
    if (dist > 220) {
      const hx = Math.round(-rx * (0.45 + Math.random() * 0.15));
      const hy = Math.round(-ry * (0.45 + Math.random() * 0.15));
      body += `{MOUSE ${hx} ${hy}}{DELAY ${randInt(350, 800)}}{MOUSE ${-rx - hx} ${-ry - hy}}`;
    } else {
      body += `{MOUSE ${-rx} ${-ry}}`;
    }
  }
  body += `{DELAY ${randJitter(randInt(1400, 2800), opts.jitter)}}`;
  return rep + '\n' + body;
}

function humanizeScript(raw, opts) {
  const lines = raw.replace(/\r\n?/g, '\n').split('\n');
  const out = [];
  if (opts.repeatMacro) out.push(opts.repeatMacro);
  let cooldown = 0;
  const mh = createMouseIdleHelper();
  let prevIndent = 0;

  for (let li = 0; li < lines.length; li++) {
    let line = lines[li];
    let prefix = opts.resetIndent ? '0{HOME 2}{SHIFT+END}{BKSP}' : '';
    let curIndent = 0;
    const leadMatch = line.match(/^([ \t]+)/);
    if (leadMatch) {
      let lead = leadMatch[1];
      for (const c of lead) curIndent += c === '\t' ? 4 : 1;
      if (opts.sp2tab > 0) {
        lead = lead.replace(/ +/g, sp => {
          const tabs = Math.floor(sp.length / opts.sp2tab);
          const rem = sp.length % opts.sp2tab;
          return (tabs > 0 ? (tabs === 1 ? '{TAB}' : `{TAB ${tabs}}`) : '') + ' '.repeat(rem);
        });
      }
      prefix += lead;
      line = line.slice(leadMatch[1].length);
    }

    let built = '';
    // Kontekstowy falstart początku linii oparty na prawdziwym kodzie (tylko bezpieczne znaki bez nawiasów/cudzysłowów)
    if (opts.typoPct > 0 && cooldown === 0 && line.length >= 8) {
      const safePart = line.slice(0, 12).match(/^[A-Za-z][A-Za-z0-9_ ]{5,11}/);
      if (safePart && Math.random() * 100 < Math.min(opts.typoPct * 2, 14)) {
        let draft = safePart[0].slice(0, randInt(4, Math.min(safePart[0].length, 10))).trimEnd();
        if (draft.length >= 4) {
          const last = draft[draft.length - 1];
          if (/[A-Za-z]/.test(last)) draft = draft.slice(0, -1) + pickNeighbor(last);
          built += escBraces(draft) + `{DELAY ${randJitter(randInt(520, 1050), opts.jitter)}}{BKSP ${draft.length}}{DELAY ${randJitter(randInt(220, 440), opts.jitter)}}`;
          cooldown = randInt(10, 18);
        }
      }
    }

    const tokens = line.split(/([A-Za-z0-9_]+)/);
    for (let ti = 0; ti < tokens.length; ti++) {
      const tok = tokens[ti];
      if (!tok) continue;
      const isIdent = /^[A-Za-z][A-Za-z0-9_]*$/.test(tok);
      // Kontekstowy falstart dłuższego identyfikatora (np. zawahanie przy nazwie zmiennej/metody)
      if (opts.typoPct > 0 && cooldown === 0 && isIdent && tok.length >= 5 && ti > 0 &&
          Math.random() * 100 < Math.min(opts.typoPct + 1, 10)) {
        const preLen = randInt(2, Math.min(tok.length - 1, 5));
        let pre = tok.slice(0, preLen);
        if (/[A-Za-z]/.test(pre[pre.length - 1])) pre = pre.slice(0, -1) + pickNeighbor(pre[pre.length - 1]);
        built += pre + `{DELAY ${randJitter(randInt(320, 680), opts.jitter)}}{BKSP ${pre.length}}{DELAY ${randJitter(randInt(160, 320), opts.jitter)}}`;
        cooldown = randInt(8, 15);
      }

      for (let i = 0; i < tok.length; i++) {
        const ch = tok[i];
        if (ch === '{') {
          const rest = tok.slice(i + 1) + (ti + 1 < tokens.length ? tokens[ti + 1] : '');
          if (/^[A-Z{]/.test(rest)) { built += '{{'; continue; }
        }
        if (cooldown > 0) { built += ch; cooldown--; continue; }

        if (opts.typoPct > 0 && /[A-Za-z]/.test(ch) && Math.random() * 100 < opts.typoPct) {
          const next = i + 1 < tok.length ? tok[i + 1] : '';
          const next2 = i + 2 < tok.length ? tok[i + 2] : '';
          const roll = Math.random() * 100;

          if (/[A-Z]/.test(ch) && /[a-z]/.test(next) && roll < 30) {
            if (Math.random() < 0.55) {
              // Przeciągnięty Shift na 2. literę
              built += ch + next.toUpperCase() + `{DELAY ${randJitter(randInt(210, 420), opts.jitter)}}{BKSP 1}`;
            } else {
              // Zgubiony Shift na 1. literze
              built += ch.toLowerCase() + `{DELAY ${randJitter(randInt(170, 340), opts.jitter)}}{BKSP 1}` + ch;
            }
            cooldown = randInt(5, 11);
          } else if (/[A-Za-z]/.test(next) && ch.toLowerCase() !== next.toLowerCase() && roll < 26) {
            // Transpozycja 2 liter (ew. + 3. z rozpędu)
            const extra = (/[A-Za-z0-9_]/.test(next2) && Math.random() < 0.4) ? next2 : '';
            built += next + ch + extra + `{DELAY ${randJitter(randInt(230, 480), opts.jitter)}}{BKSP ${2 + extra.length}}` + ch;
            cooldown = randInt(6, 12);
          } else if (roll >= 26 && roll < 38) {
            // Double-tap
            built += ch + ch + `{DELAY ${randJitter(randInt(170, 330), opts.jitter)}}{BKSP 1}`;
            cooldown = randInt(5, 10);
          } else if (roll >= 38 && roll < 74 && isIdent && i + 1 < tok.length) {
            // Opóźnione zauważenie błędu (pęd palców + 1..3 kolejne znaki słowa)
            const extraCnt = randInt(1, Math.min(3, tok.length - 1 - i));
            const tail = tok.slice(i + 1, i + 1 + extraCnt);
            built += pickNeighbor(ch) + tail + `{DELAY ${randJitter(randInt(250, 560), opts.jitter)}}{BKSP ${1 + extraCnt}}` + ch;
            cooldown = randInt(6, 13);
          } else {
            // Klasyczna literówka sąsiadem QWERTY
            built += pickNeighbor(ch) + `{DELAY ${randJitter(randInt(160, 320), opts.jitter)}}{BKSP 1}` + ch;
            cooldown = randInt(4, 9);
          }
        } else {
          built += ch;
        }
      }
    }

    const trimmed = line.trim();
    const blankLine = trimmed.length === 0;
    const endedBlock = /[}\])]$/.test(trimmed);
    const indentChanged = !blankLine && curIndent !== prevIndent;
    prevIndent = curIndent;

    let suffix = (opts.resetIndent && li < lines.length - 1) ? '{ESC}' : '';
    if (opts.pausePct > 0) {
      let effPct = opts.pausePct;
      if (blankLine || endedBlock) effPct = Math.min(95, effPct + 20);
      else if (indentChanged) effPct = Math.min(90, effPct + 10);
      else if (trimmed.length < 4) effPct = Math.floor(effPct / 2);

      if (Math.random() * 100 < effPct) {
        let base;
        if (blankLine || endedBlock) base = Math.random() < 0.42 ? randInt(2600, 6200) : randInt(950, 2400);
        else if (indentChanged) base = Math.random() < 0.25 ? randInt(2200, 4800) : randInt(650, 1900);
        else base = Math.random() < 0.18 ? randInt(2000, 4600) : randInt(420, 1500);
        const d = randJitter(base, opts.jitter);

        if (opts.mouse && d >= 1600) {
          const pre = Math.round(d * randInt(18, 34) / 100);
          const [dx, dy] = mh.pick();
          const doScr = d >= 2600 && Math.random() < 0.42;
          let ms = `{DELAY ${pre}}{MOUSE ${dx} ${dy}}`;
          if (doScr) {
            const ticks = randInt(1, 3);
            const dir = Math.random() < 0.65 ? 1 : -1;
            const readD = Math.max(450, Math.round((d - pre) * 0.55));
            const tailD = Math.max(250, d - pre - readD);
            ms += scrollSeq(dir, ticks) + `{DELAY ${readD}}` + scrollSeq(-dir, ticks) + `{DELAY ${tailD}}`;
          } else {
            ms += `{DELAY ${Math.max(250, d - pre)}}`;
          }
          suffix += ms;
        } else {
          suffix += `{DELAY ${d}}`;
        }
      }
    }
    if (suffix.startsWith('{')) {
      let trail = 0;
      for (let k = built.length - 1; k >= 0 && built[k] === '{'; k--) trail++;
      if (trail % 2 === 1) built += '{';
    }
    out.push(prefix + built + suffix);
  }
  return out.join('\n');
}

$('btnHumanize').onclick = () => {
  const raw = $('text').value;
  if (!raw) return toast('Wpisz albo wklej tekst', true);
  if (isAlreadyHumanized(raw)) return toast('Tekst jest już zhumanizowany – kliknij Cofnij lub wklej czysty tekst', true);
  const f = $('fSettings');
  rawBeforeHuman = raw;
  $('text').value = humanizeScript(raw, {
    repeatMacro: buildRepeatMacroFromForm(f),
    sp2tab: parseInt(f.spacesToTab.value, 10) || 0,
    resetIndent: f.resetIndent.checked,
    typoPct: Math.min(15, Math.max(0, parseInt(f.humanTypoPct.value || '0', 10))),
    pausePct: Math.min(100, Math.max(0, parseInt(f.humanPausePct.value || '0', 10))),
    jitter: Math.min(80, Math.max(0, parseInt(f.humanJitterPct.value || '0', 10))),
    mouse: f.humanMouse.checked
  });
  $('btnUndoHuman').hidden = false;
  updateTextInfo();
  toast('Przekonwertowano na makra według ustawień pisania');
};

$('btnMouseScript').onclick = () => {
  const f = $('fSettings');
  const cur = $('text').value;
  if (cur && !isAlreadyHumanized(cur)) {
    rawBeforeHuman = cur;
    $('btnUndoHuman').hidden = false;
  }
  const rep = buildRepeatMacroFromForm(f);
  $('text').value = generateMouseScript({
    repeatMacro: rep,
    jitter: Math.min(80, Math.max(0, parseInt(f.humanJitterPct.value || '45', 10)))
  });
  updateTextInfo();
  toast(f.humanize.checked
    ? 'Wygenerowano skrypt myszy (płynne łuki Béziera, bez kliknięć)'
    : 'Wygenerowano skrypt myszy – włącz „Stosuj automatycznie w locie”, aby ruchy były płynne');
};

$('btnUndoHuman').onclick = () => {
  if (rawBeforeHuman === null) return;
  $('text').value = rawBeforeHuman;
  rawBeforeHuman = null;
  $('btnUndoHuman').hidden = true;
  updateTextInfo();
  toast('Przywrócono oryginalny tekst');
};

$('btnDlText').onclick = () => {
  const t = $('text').value;
  if (!t) return toast('Brak tekstu do pobrania', true);
  const isMouseOnly = /^(\{REPEAT [^}]+\}\n)?(\{(MOUSE|SCROLL|DELAY) [^}]+\})+$/.test(t.trim());
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([t], {type: 'text/plain;charset=utf-8'}));
  a.download = isMouseOnly ? 'kbemu_mysz.txt' : 'kbemu_skrypt.txt';
  a.click();
  URL.revokeObjectURL(a.href);
};

$('btnType').onclick = async () => {
  const t = $('text').value;
  if (!t) return toast('Wpisz albo wklej tekst', true);
  try { await api('/api/type', t, 'application/octet-stream'); toast('Start – kliknij w okno docelowe'); }
  catch (e) { toast(e.message, true); }
};
const doTogglePause = () => api('/api/cmd', new URLSearchParams({c: 'toggle'})).catch(e => toast(e.message, true));
const doStop = () => api('/api/cmd', new URLSearchParams({c: 'stop'})).catch(e => toast(e.message, true));
$('btnPause').onclick = $('bPause').onclick = doTogglePause;
$('btnStop').onclick = $('bStop').onclick = doStop;

$('fSettings').onsubmit = async e => {
  e.preventDefault();
  const f = e.target;
  const p = new URLSearchParams({
    charDelayMs: f.charDelayMs.value, jitterMs: f.jitterMs.value, holdMs: f.holdMs.value,
    enterDelayMs: f.enterDelayMs.value,
    startDelayMs: Math.round(parseFloat(f.startDelayS.value || 0) * 1000),
    tildeDeadKey: f.tildeDeadKey.checked ? '1' : '0',
    macros: f.macros.checked ? '1' : '0',
    repeatMode: f.repeatMode.value, repeatCount: f.repeatCount.value,
    repeatDurationS: Math.max(1, Math.round(parseFloat(f.repeatDurationMin.value || 1) * 60)),
    repeatGapMs: Math.round(parseFloat(f.repeatGapS.value || 0) * 1000),
    humanize: f.humanize.checked ? '1' : '0',
    humanTypoPct: f.humanTypoPct.value || '0',
    humanPausePct: f.humanPausePct.value || '0',
    humanJitterPct: f.humanJitterPct.value || '0',
    humanBurstPct: f.humanBurstPct.value || '0',
    humanRollover: f.humanRollover.checked ? '1' : '0',
    humanMouse: f.humanMouse.checked ? '1' : '0',
    spacesToTab: f.spacesToTab.value || '0',
    resetIndent: f.resetIndent.checked ? '1' : '0'
  });
  try { fillSettings(await api('/api/settings', p)); toast('Zapisano ustawienia pisania'); }
  catch (err) { toast(err.message, true); }
};

$('cfgLcdFlip').onchange = async e => {
  const on = e.target.checked;
  try {
    await api('/api/settings', new URLSearchParams({lcdFlip: on ? '1' : '0'}));
    toast(on ? 'Ekran obrócony o 180°' : 'Ekran: orientacja domyślna');
  } catch (err) {
    toast(err.message, true);
    e.target.checked = !on;
  }
};

// --- WiFi ---
let lastConn = null, scanShown = false;

async function loadWifi() {
  try { renderWifi(await api('/api/wifi')); } catch (e) { toast(e.message, true); }
}

function signal(rssi) {
  if (rssi === undefined) return 'poza zasięgiem';
  const bars = rssi > -60 ? '▂▄▆█' : rssi > -70 ? '▂▄▆' : rssi > -80 ? '▂▄' : '▂';
  return `${bars} ${rssi} dBm`;
}

async function netCmd(cmd, params, okMsg) {
  try {
    await api('/api/wifi/networks/' + cmd, new URLSearchParams(params));
    if (okMsg) toast(okMsg);
    loadWifi();
  } catch (e) { toast(e.message, true); }
}

function renderWifi(d) {
  const ap = $('fAp').apSsid;
  if (document.activeElement !== ap) ap.value = d.apSsid;

  const box = $('nets');
  box.replaceChildren();
  if (!d.networks.length) {
    box.append(el('p', {className: 'meta', textContent: 'Brak zapisanych sieci – dodaj poniżej albo wybierz ze skanu.'}));
  } else {
    const t = el('table', {className: 'files'});
    for (const n of d.networks) {
      const del = el('button', {type: 'button', className: 'sec', textContent: 'Usuń'});
      del.onclick = async () => { if (await askConfirm(`Usunąć sieć ${n.ssid}?`)) netCmd('delete', {ssid: n.ssid}); };
      t.append(el('tr', {},
        el('td', {className: 'name', textContent: n.ssid + (n.open ? ' (otwarta)' : '')}),
        el('td', {className: 'num', textContent: n.connected ? 'połączono' : signal(n.rssi)}),
        el('td', {className: 'act'}, del)));
    }
    box.append(t);
  }

  const results = d.scan.results || [];
  $('scanList').replaceChildren(...results.map(r => el('option', {value: r.ssid})));
  const sr = $('scanRes');
  sr.replaceChildren();
  if (!scanShown) return;
  if (d.scan.scanning) return sr.append(el('p', {className: 'meta', textContent: 'skanowanie…'}));
  const unknown = results.filter(r => !r.known);
  if (!unknown.length) return sr.append(el('p', {className: 'meta', textContent: 'Brak innych sieci w zasięgu.'}));
  const t = el('table', {className: 'files'});
  for (const r of unknown) {
    const pick = el('button', {type: 'button', className: 'sec', textContent: 'Wybierz'});
    pick.onclick = () => { const f = $('fNet'); f.ssid.value = r.ssid; f.password.value = ''; f.password.focus(); };
    t.append(el('tr', {},
      el('td', {className: 'name', textContent: r.ssid + (r.open ? ' (otwarta)' : '')}),
      el('td', {className: 'num', textContent: signal(r.rssi)}),
      el('td', {className: 'act'}, pick)));
  }
  sr.append(el('div', {className: 'vh'}, el('span', {textContent: 'W zasięgu'})), t);
}

$('btnScan').onclick = async () => {
  scanShown = true;
  try { await api('/api/wifi/scan', new URLSearchParams()); } catch (e) { return toast(e.message, true); }
  $('scanRes').replaceChildren(el('p', {className: 'meta', textContent: 'skanowanie… (połączenie z AP może na chwilę zniknąć)'}));
  let tries = 0;
  const poll = async () => {
    try {
      const d = await api('/api/wifi');
      const fresh = !d.scan.scanning && d.scan.ageMs !== undefined && d.scan.ageMs < 5000;
      if (fresh || ++tries >= 20) return renderWifi(d);
    } catch (_) { if (++tries >= 20) return toast('Brak odpowiedzi', true); }
    setTimeout(poll, 1000);
  };
  setTimeout(poll, 1500);
};

$('fNet').onsubmit = async e => {
  e.preventDefault();
  const f = e.target;
  await netCmd('add', {ssid: f.ssid.value.trim(), password: f.password.value}, 'Zapisano – urządzenie połączy się samo');
  f.reset();
};

$('fAp').onsubmit = async e => {
  e.preventDefault();
  if (!(await askConfirm('Zapisać ustawienia sieci AP i uruchomić urządzenie ponownie? Pisanie zostanie przerwane, a USB podłączy się na nowo.'))) return;
  try { await api('/api/wifi/ap', new URLSearchParams(new FormData(e.target))); toast('Zapisano – restart…'); }
  catch (err) { toast(err.message, true); }
};

// --- Tożsamość urządzenia (USB / mDNS) ---
const ID_PRESETS = {
  keychron: {vid: '3434', pid: '0933', manufacturer: 'Keychron', product: 'Keychron V3 Max', hostname: 'keychron-v3-max'},
  logik120: {vid: '046D', pid: 'C31C', manufacturer: 'Logitech', product: 'USB Keyboard', hostname: 'logitech-k120'},
  dell216:  {vid: '413C', pid: '2113', manufacturer: 'Dell', product: 'Dell KB216 Wired Keyboard', hostname: 'dell-kb216'},
  cherry:   {vid: '046A', pid: '0023', manufacturer: 'Cherry', product: 'CHERRY Keyboard', hostname: 'cherry-kc1000'},
  g502:     {vid: '046D', pid: 'C08B', manufacturer: 'Logitech', product: 'G502 HERO Gaming Mouse', hostname: 'logitech-g502'},
};

function syncIdPreset() {
  const f = $('fIdent');
  const v = f.vid.value.trim().toUpperCase(), p = f.pid.value.trim().toUpperCase();
  const m = f.manufacturer.value.trim(), pr = f.product.value.trim();
  let match = '';
  for (const [k, d] of Object.entries(ID_PRESETS)) {
    if (d.vid === v && d.pid === p && d.manufacturer === m && d.product === pr) { match = k; break; }
  }
  $('idPreset').value = match;
}

async function loadIdentity() {
  try {
    const d = await api('/api/identity');
    const f = $('fIdent');
    f.vid.value = d.vid || '';
    f.pid.value = d.pid || '';
    f.manufacturer.value = d.manufacturer || '';
    f.product.value = d.product || '';
    f.hostname.value = d.hostname || '';
    syncIdPreset();
    $('idHint').textContent = d.usbActive
      ? 'Zmiana wymaga restartu (urządzenie ponownie zgłosi się po USB). Nowy adres w sieci: http://' + (d.hostname || 'keychron-v3-max') + '.local'
      : 'Uwaga: w trybie dev (CDC_ON_BOOT=1) VID/PID i nazwa USB są stałe (303A:1001). Wgraj env:prod, aby aktywować deskryptory USB.';
  } catch (e) { toast(e.message, true); }
}

$('idPreset').onchange = () => {
  const d = ID_PRESETS[$('idPreset').value];
  if (!d) return;
  const f = $('fIdent');
  f.vid.value = d.vid;
  f.pid.value = d.pid;
  f.manufacturer.value = d.manufacturer;
  f.product.value = d.product;
  f.hostname.value = d.hostname;
};
$('fIdent').oninput = syncIdPreset;

$('fIdent').onsubmit = async e => {
  e.preventDefault();
  if (!(await askConfirm('Zapisać tożsamość urządzenia i uruchomić ponownie? Urządzenie ponownie zgłosi się po USB i w sieci.'))) return;
  const f = e.target;
  const body = new URLSearchParams({
    vid: f.vid.value.trim(),
    pid: f.pid.value.trim(),
    manufacturer: f.manufacturer.value.trim(),
    product: f.product.value.trim(),
    hostname: f.hostname.value.trim().toLowerCase(),
  });
  try {
    await api('/api/identity', body);
    toast('Zapisano – restart urządzenia…');
  } catch (err) { toast(err.message, true); }
};

// --- Pliki ---
function fmtB(b) {
  if (b < 1024) return b + ' B';
  if (b < 1048576) return (b / 1024).toFixed(1) + ' KB';
  if (b < 1073741824) return (b / 1048576).toFixed(1) + ' MB';
  return (b / 1073741824).toFixed(1) + ' GB';
}

function updateTypeButtons() {
  document.querySelectorAll('.typeBtn').forEach(b => b.disabled = state !== 'idle' || !usb);
}

async function loadFiles() {
  try { renderFiles(await api('/api/files')); } catch (e) { toast(e.message, true); }
}

async function fileCmd(cmd, params, okMsg) {
  try {
    await api('/api/files/' + cmd, new URLSearchParams(params));
    if (okMsg) toast(okMsg);
    if (cmd !== 'type') loadFiles();
  } catch (e) { toast(e.message, true); }
}

function renderFiles(d) {
  const box = $('vols'), sel = $('upVol'), prev = sel.value;
  box.replaceChildren(); sel.replaceChildren();
  for (const v of d.volumes) {
    const info = !v.available ? 'niedostępna'
      : (v.used !== undefined ? `wolne ${fmtB(v.total - v.used)} z ${fmtB(v.total)}` : fmtB(v.total));
    box.append(el('div', {className: 'vh'}, el('span', {textContent: v.label}), el('span', {className: 'meta', textContent: info})));
    if (!v.available) continue;
    if (v.writable) sel.append(el('option', {value: v.id, textContent: v.label}));
    if (v.id === 'usb') {
      if (d.usbDisk) {
        box.append(el('p', {className: 'meta', textContent: 'Kopiuj pliki z Eksploratora Windows (dysk KEYCHRON). Urządzenie tylko czyta – usuwanie też z Eksploratora.'}));
      } else {
        const cfgLnk = el('a', {href: '/config', className: 'lnk', textContent: 'Konfiguracja'});
        cfgLnk.dataset.page = 'config';
        box.append(el('p', {className: 'meta'}, 'Pendrive wyłączony – możesz go włączyć na stronie ', cfgLnk, '.'));
      }
    }
    if (!v.files.length) { box.append(el('p', {className: 'meta', textContent: 'brak plików'})); continue; }
    const t = el('table', {className: 'files'});
    for (const f of v.files) {
      const isBtn = d.button.vol === v.id && d.button.name === f.name;
      const star = el('button', {type: 'button', className: 'star' + (isBtn ? ' on' : ''), textContent: isBtn ? '★' : '☆', title: 'plik dla przycisku BOOT'});
      star.onclick = () => fileCmd('button', isBtn ? {name: ''} : {vol: v.id, name: f.name});
      const typeB = el('button', {type: 'button', className: 'typeBtn', textContent: 'Wpisz'});
      typeB.onclick = () => fileCmd('type', {vol: v.id, name: f.name}, 'Start – kliknij w okno docelowe');
      const del = el('button', {type: 'button', className: 'sec', textContent: 'Usuń'});
      del.onclick = async () => { if (await askConfirm(`Usunąć ${f.name}?`)) fileCmd('delete', {vol: v.id, name: f.name}); };
      const view = el('a', {href: `/api/files/raw?vol=${encodeURIComponent(v.id)}&name=${encodeURIComponent(f.name)}`, target: '_blank', rel: 'noopener', textContent: 'podgląd'});
      t.append(el('tr', {},
        el('td', {}, star),
        el('td', {className: 'name', textContent: f.name}),
        el('td', {className: 'num', textContent: fmtB(f.size)}),
        el('td', {className: 'act'}, view, typeB, ...(v.writable ? [' ', del] : []))));
    }
    box.append(t);
  }
  $('usbDisk').checked = d.usbDisk;
  if ([...sel.options].some(o => o.value === prev)) sel.value = prev;
  $('btnUp').disabled = !sel.options.length;
  updateTypeButtons();
}

$('btnUp').onclick = () => {
  const f = $('upFile').files[0];
  if (!f) return toast('Wybierz plik', true);
  const fd = new FormData();
  fd.append('file', f, f.name);
  const x = new XMLHttpRequest(), wrap = $('upBarWrap');
  x.open('POST', '/api/upload?vol=' + encodeURIComponent($('upVol').value));
  x.setRequestHeader('X-KBEmu', '1');
  wrap.hidden = false; $('upBar').style.width = '0';
  x.upload.onprogress = e => { if (e.lengthComputable) $('upBar').style.width = (e.loaded / e.total * 100) + '%'; };
  x.onload = () => {
    wrap.hidden = true;
    let j = {}; try { j = JSON.parse(x.responseText); } catch (_) {}
    if (x.status === 200) { toast('Wysłano ' + f.name); $('upFile').value = ''; loadFiles(); }
    else toast(j.error || ('HTTP ' + x.status), true);
  };
  x.onerror = () => { wrap.hidden = true; toast('Błąd połączenia', true); };
  x.send(fd);
};

$('btnRefresh').onclick = loadFiles;
$('usbDisk').onchange = async e => {
  const on = e.target.checked;
  if (!(await askConfirm((on ? 'Włączyć' : 'Wyłączyć') + ' pendrive? Urządzenie uruchomi się ponownie i podłączy do USB na nowo.'))) {
    e.target.checked = !on;
    return;
  }
  try { await api('/api/usbdisk', new URLSearchParams({enabled: on ? '1' : '0'})); toast('Zapisano – restart…'); }
  catch (err) { toast(err.message, true); e.target.checked = !on; }
};
setInterval(() => { if (document.visibilityState === 'visible' && state === 'idle' && curPage === 'panel') loadFiles(); }, 15000);

document.querySelectorAll('[data-mmode]').forEach(b => b.onclick = async () => {
  try { await api('/api/monitor/mode', new URLSearchParams({mode: b.dataset.mmode})); toast('Tryb ekranu: ' + b.textContent); }
  catch (e) { toast(e.message, true); }
});
document.querySelectorAll('[data-mpage]').forEach(b => b.onclick = async () => {
  try { await api('/api/monitor/mode', new URLSearchParams({mode: 'monitor', page: b.dataset.mpage})); toast('Karta: ' + b.textContent); }
  catch (e) { toast(e.message, true); }
});
$('mailAlert').onchange = async e => {
  const on = e.target.checked;
  try { await api('/api/monitor/mode', new URLSearchParams({mailAlert: on ? '1' : '0'})); toast(on ? 'Powiadomienia poczty: WŁ' : 'Tryb gry: powiadomienia WYŁ'); }
  catch (err) { toast(err.message, true); e.target.checked = !on; }
};

// --- Live (Klawiatura & Mysz przez WebSocket /ws/live) ---
let liveActive = false, ws = null, wsReconT = null, wsPingT = null;
let physMod = 0, latchMod = 0, lockMod = 0, lastCtrlLT = 0;
const physKeys = new Set();

const MOD_CODE = {
  ControlLeft: 1, ShiftLeft: 2, AltLeft: 4, MetaLeft: 8,
  ControlRight: 16, ShiftRight: 32, AltRight: 64, MetaRight: 128
};
const CODE_HID = {
  Digit0: 39, Enter: 40, Escape: 41, Backspace: 42, Tab: 43, Space: 44,
  Minus: 45, Equal: 46, BracketLeft: 47, BracketRight: 48, Backslash: 49, IntlHash: 50,
  Semicolon: 51, Quote: 52, Backquote: 53, Comma: 54, Period: 55, Slash: 56, CapsLock: 57,
  PrintScreen: 70, ScrollLock: 71, Pause: 72, Insert: 73, Home: 74, PageUp: 75,
  Delete: 76, End: 77, PageDown: 78, ArrowRight: 79, ArrowLeft: 80, ArrowDown: 81, ArrowUp: 82,
  NumLock: 83, NumpadDivide: 84, NumpadMultiply: 85, NumpadSubtract: 86, NumpadAdd: 87,
  NumpadEnter: 88, Numpad0: 98, NumpadDecimal: 99, IntlBackslash: 100, ContextMenu: 101
};
for (let i = 0; i < 26; i++) CODE_HID['Key' + String.fromCharCode(65 + i)] = 4 + i;
for (let i = 1; i <= 9; i++) { CODE_HID['Digit' + i] = 29 + i; CODE_HID['Numpad' + i] = 88 + i; }
for (let i = 1; i <= 12; i++) CODE_HID['F' + i] = 57 + i;

function updateLiveStatus() {
  if (!liveActive) return;
  const dot = $('liveDot'), txt = $('liveStat');
  const open = ws && ws.readyState === 1;
  if (!usb) { dot.className = 'live-dot err'; txt.textContent = 'brak USB'; }
  else if (state !== 'idle') { dot.className = 'live-dot warn'; txt.textContent = 'zajęty (pisze)'; }
  else if (open) { dot.className = 'live-dot on'; txt.textContent = 'połączono'; }
  else { dot.className = 'live-dot warn'; txt.textContent = 'łączenie…'; }
}

function wsSend(obj) {
  if (!ws || ws.readyState !== 1) return false;
  if (obj.t !== 'rel' && obj.t !== 'ping' && (!usb || state !== 'idle')) return false;
  ws.send(JSON.stringify(obj));
  return true;
}

function wsClose() {
  clearTimeout(wsReconT); wsReconT = null;
  clearInterval(wsPingT); wsPingT = null;
  if (ws) {
    const old = ws; ws = null;
    old.onclose = old.onerror = old.onopen = null;
    try { if (old.readyState === 1) old.send('{"t":"rel"}'); old.close(); } catch (_) {}
  }
}

function wsConnect() {
  if (!liveActive) return;
  wsClose();
  updateLiveStatus();
  const proto = location.protocol === 'https:' ? 'wss://' : 'ws://';
  const s = new WebSocket(proto + location.host + '/ws/live');
  ws = s;
  s.onopen = () => {
    updateLiveStatus();
    if (lockMod) sendHeldReport();
    wsPingT = setInterval(() => wsSend({t: 'ping'}), 5000);
  };
  s.onclose = s.onerror = () => {
    if (ws !== s) return;
    clearInterval(wsPingT); wsPingT = null;
    ws = null;
    updateLiveStatus();
    if (liveActive) wsReconT = setTimeout(wsConnect, 1500);
  };
}

function renderModBtns() {
  document.querySelectorAll('[data-mod]').forEach(b => {
    const bit = +b.dataset.mod;
    b.classList.toggle('latch', !!(latchMod & bit));
    b.classList.toggle('lock', !!(lockMod & bit));
  });
}

function setLiveLog(msg) { $('liveLog').textContent = msg; }

function sendHeldReport(extraMod = 0) {
  wsSend({t: 'kr', m: (physMod | lockMod | extraMod) & 255, k: [...physKeys].slice(0, 6)});
}

function liveReleaseAll(silent) {
  physMod = 0; latchMod = 0; lockMod = 0;
  physKeys.clear();
  renderModBtns();
  wsSend({t: 'rel'});
  if (!silent) setLiveLog('zwolniono wszystkie klawisze i przyciski');
}

function setLiveMode(isLive) {
  if (isLive === liveActive) return;
  liveActive = isLive;
  document.querySelectorAll('[data-tab]').forEach(x => x.classList.toggle('on', (x.dataset.tab === 'live') === isLive));
  $('tabStatic').hidden = isLive;
  $('tabLive').hidden = !isLive;
  $('liveBadge').hidden = !isLive;
  if (isLive) {
    wsConnect();
    updateLiveStatus();
  } else {
    if (document.pointerLockElement === $('pad')) document.exitPointerLock();
    liveReleaseAll(true);
    wsClose();
  }
}

document.querySelectorAll('[data-tab]').forEach(b => b.onclick = () => setLiveMode(b.dataset.tab === 'live'));
document.querySelectorAll('#tabLive .kbtn').forEach(b => b.addEventListener('mousedown', e => e.preventDefault()));

document.querySelectorAll('[data-mod]').forEach(b => b.onclick = () => {
  const bit = +b.dataset.mod;
  if (lockMod & bit) {
    lockMod &= ~bit;
    sendHeldReport();
    setLiveLog(b.textContent + ': wyłączony');
  } else if (latchMod & bit) {
    latchMod &= ~bit;
    lockMod |= bit;
    sendHeldReport();
    setLiveLog(b.textContent + ': przytrzymany (kliknij ponownie, aby puścić)');
  } else {
    latchMod |= bit;
    setLiveLog(b.textContent + ': aktywny dla następnego klawisza');
  }
  renderModBtns();
});

document.querySelectorAll('[data-key]').forEach(b => b.onclick = () => {
  const key = +b.dataset.key, m = latchMod;
  wsSend({t: 'kt', m, k: key});
  setLiveLog('wysłano: ' + (m ? modNames(m) + '+' : '') + b.textContent);
  if (latchMod) { latchMod = 0; renderModBtns(); }
});

document.querySelectorAll('[data-combo]').forEach(b => b.onclick = () => {
  const [m0, k] = b.dataset.combo.split(',').map(Number);
  wsSend({t: 'kt', m: (m0 | latchMod) & 255, k});
  setLiveLog('wysłano: ' + b.textContent);
  if (latchMod) { latchMod = 0; renderModBtns(); }
});

function modNames(m) {
  const n = [];
  if (m & 17) n.push('Ctrl');
  if (m & 34) n.push('Shift');
  if (m & 4) n.push('Alt');
  if (m & 64) n.push('AltGr');
  if (m & 136) n.push('Win');
  return n.join('+');
}

$('btnLiveRel').onclick = () => liveReleaseAll(false);

const liveInp = $('liveInput');
const SENTINEL = ' ';
function resetLiveInp() {
  liveInp.value = SENTINEL;
  try { liveInp.setSelectionRange(1, 1); } catch (_) {}
}
liveInp.addEventListener('focus', () => { resetLiveInp(); setLiveLog('aktywne – pisz na żywo'); });
liveInp.addEventListener('blur', () => {
  if (physMod || physKeys.size) { physMod = 0; physKeys.clear(); sendHeldReport(); }
  setLiveLog('nieaktywne – kliknij pole powyżej, aby pisać');
});

function onLiveKeyDown(e) {
  if (!liveActive) return;
  if (e.isComposing || e.key === 'Unidentified' || e.key === 'Process' || e.keyCode === 229) return;
  const code = e.code || '';
  if (code in MOD_CODE) {
    e.preventDefault();
    if (e.repeat) return;
    if (code === 'ControlLeft') lastCtrlLT = e.timeStamp;
    if (code === 'AltRight' && e.timeStamp - lastCtrlLT < 20) physMod &= ~1;
    physMod |= MOD_CODE[code];
    sendHeldReport();
    setLiveLog('przytrzymano: ' + modNames(physMod | lockMod));
    return;
  }
  if (code in CODE_HID) {
    e.preventDefault();
    if (e.repeat) return;
    const hid = CODE_HID[code];
    const lm = latchMod;
    if (lm) sendHeldReport(lm);
    physKeys.add(hid);
    sendHeldReport(lm);
    const mAll = physMod | lockMod | lm;
    setLiveLog('klawisz: ' + (mAll ? modNames(mAll) + '+' : '') + (e.key === ' ' ? 'Space' : e.key));
    if (latchMod) { latchMod = 0; renderModBtns(); }
    return;
  }
  if (e.key === 'Enter') { e.preventDefault(); wsSend({t: 'kt', m: latchMod, k: 40}); if (latchMod) { latchMod = 0; renderModBtns(); } }
  else if (e.key === 'Backspace') { e.preventDefault(); wsSend({t: 'kt', m: latchMod, k: 42}); if (latchMod) { latchMod = 0; renderModBtns(); } }
}

function onLiveKeyUp(e) {
  if (!liveActive) return;
  const code = e.code || '';
  let changed = false;
  if (code in MOD_CODE) {
    e.preventDefault();
    if (physMod & MOD_CODE[code]) { physMod &= ~MOD_CODE[code]; changed = true; }
  } else if (code in CODE_HID) {
    e.preventDefault();
    if (physKeys.delete(CODE_HID[code])) changed = true;
  }
  if (changed) sendHeldReport();
}

liveInp.addEventListener('keydown', onLiveKeyDown);
liveInp.addEventListener('keyup', onLiveKeyUp);
window.addEventListener('keydown', e => { if (document.pointerLockElement === pad) onLiveKeyDown(e); });
window.addEventListener('keyup', e => { if (document.pointerLockElement === pad) onLiveKeyUp(e); });

liveInp.addEventListener('input', () => {
  if (!liveActive) return;
  const v = liveInp.value;
  if (v.length === 0) {
    wsSend({t: 'kt', m: latchMod, k: 42});
    setLiveLog('klawisz: Bksp');
    if (latchMod) { latchMod = 0; renderModBtns(); }
  } else {
    const s = v.startsWith(SENTINEL) ? v.slice(1) : v;
    if (s) {
      wsSend({t: 'txt', s: s.slice(0, 64), m: latchMod});
      setLiveLog('tekst: ' + (latchMod ? modNames(latchMod) + '+' : '') + s.slice(0, 20));
      if (latchMod) { latchMod = 0; renderModBtns(); }
    }
  }
  resetLiveInp();
});

liveInp.addEventListener('paste', e => {
  e.preventDefault();
  const s = (e.clipboardData || window.clipboardData).getData('text');
  if (s) {
    wsSend({t: 'txt', s: s.slice(0, 64), m: 0});
    setLiveLog('wklejono (' + Math.min(s.length, 64) + ' zn.)');
  }
  resetLiveInp();
});

// --- Mysz / Touchpad ---
const pad = $('pad'), sensEl = $('mouseSens'), sensVal = $('sensVal');
let sens = parseFloat(localStorage.getItem('kbemu_sens') || '1.5');
if (!isFinite(sens) || sens < 0.5 || sens > 4) sens = 1.5;
sensEl.value = sens; sensVal.textContent = sens + '×';
sensEl.oninput = () => {
  sens = parseFloat(sensEl.value);
  sensVal.textContent = sens + '×';
  try { localStorage.setItem('kbemu_sens', String(sens)); } catch (_) {}
};

let accX = 0, accY = 0, moveRaf = 0;
function queueMove(dx, dy) {
  accX += dx * sens;
  accY += dy * sens;
  if (moveRaf) return;
  moveRaf = requestAnimationFrame(() => {
    moveRaf = 0;
    const x = Math.trunc(accX), y = Math.trunc(accY);
    if (x || y) {
      accX -= x; accY -= y;
      wsSend({t: 'mm', x: Math.max(-500, Math.min(500, x)), y: Math.max(-500, Math.min(500, y))});
    }
  });
}

function sendWheel(deltaY, deltaX) {
  const v = deltaY ? Math.max(-15, Math.min(15, -Math.sign(deltaY) * Math.max(1, Math.round(Math.abs(deltaY) / 40)))) : 0;
  const h = deltaX ? Math.max(-15, Math.min(15, Math.sign(deltaX) * Math.max(1, Math.round(Math.abs(deltaX) / 40)))) : 0;
  if (v || h) wsSend({t: 'ms', v, h});
}

const MB_MAP = [1, 4, 2];
$('btnLock').onclick = () => {
  if (document.pointerLockElement === pad) document.exitPointerLock();
  else if (pad.requestPointerLock) pad.requestPointerLock();
  else toast('Przeglądarka nie obsługuje przechwytywania kursora', true);
};
document.addEventListener('pointerlockchange', () => {
  const locked = document.pointerLockElement === pad;
  pad.classList.toggle('locked', locked);
  $('btnLock').textContent = locked ? 'Zwolnij kursor (Esc)' : 'Przechwyć kursor';
  $('padHint').textContent = locked
    ? 'Kursor i klawiatura przechwycone – ruszaj myszą, klikaj, przewijaj i pisz (Esc aby wyjść)'
    : 'Przesuwaj palcem lub przeciągaj myszą · 1 palec klik = LPM · 2 palce klik = PPM · 2 palce = scroll';
  if (!locked && liveActive) liveReleaseAll(true);
});

let mDrag = false, mLastX = 0, mLastY = 0, mMoved = 0, mDownT = 0;
pad.addEventListener('mousedown', e => {
  if (document.pointerLockElement === pad) {
    e.preventDefault();
    const b = MB_MAP[e.button]; if (b) wsSend({t: 'mb', b, d: 1});
    return;
  }
  if (e.button !== 0) return;
  mDrag = true; mLastX = e.clientX; mLastY = e.clientY; mMoved = 0; mDownT = Date.now();
});
window.addEventListener('mousemove', e => {
  if (document.pointerLockElement === pad) { queueMove(e.movementX, e.movementY); return; }
  if (!mDrag) return;
  const dx = e.clientX - mLastX, dy = e.clientY - mLastY;
  mLastX = e.clientX; mLastY = e.clientY;
  mMoved += Math.hypot(dx, dy);
  queueMove(dx, dy);
});
window.addEventListener('mouseup', e => {
  if (document.pointerLockElement === pad) {
    const b = MB_MAP[e.button]; if (b) wsSend({t: 'mb', b, d: 0});
    return;
  }
  if (!mDrag) return;
  mDrag = false;
  if (mMoved < 5 && Date.now() - mDownT < 220) wsSend({t: 'mc', b: 1, n: 1});
});
pad.addEventListener('contextmenu', e => {
  e.preventDefault();
  if (document.pointerLockElement !== pad) wsSend({t: 'mc', b: 2, n: 1});
});
pad.addEventListener('wheel', e => { e.preventDefault(); sendWheel(e.deltaY, e.deltaX); }, {passive: false});

let tFingers = 0, tMaxF = 0, tLastX = 0, tLastY = 0, tMoved = 0, tStart = 0, tScrollAcc = 0;
pad.addEventListener('touchstart', e => {
  e.preventDefault();
  tFingers = e.touches.length;
  if (tFingers > tMaxF) tMaxF = tFingers;
  if (tFingers === 1) {
    tLastX = e.touches[0].clientX; tLastY = e.touches[0].clientY;
    tMoved = 0; tStart = Date.now(); tMaxF = 1;
  } else if (tFingers === 2) {
    tLastY = (e.touches[0].clientY + e.touches[1].clientY) / 2;
    tScrollAcc = 0;
  }
}, {passive: false});
pad.addEventListener('touchmove', e => {
  e.preventDefault();
  if (e.touches.length === 1 && tFingers === 1) {
    const x = e.touches[0].clientX, y = e.touches[0].clientY;
    const dx = x - tLastX, dy = y - tLastY;
    tLastX = x; tLastY = y;
    tMoved += Math.hypot(dx, dy);
    queueMove(dx, dy);
  } else if (e.touches.length === 2) {
    const cy = (e.touches[0].clientY + e.touches[1].clientY) / 2;
    const dy = cy - tLastY;
    tLastY = cy;
    tMoved += Math.abs(dy);
    tScrollAcc += dy / 18;
    const s = Math.trunc(tScrollAcc);
    if (s) { tScrollAcc -= s; wsSend({t: 'ms', v: s, h: 0}); }
  }
}, {passive: false});
pad.addEventListener('touchend', e => {
  e.preventDefault();
  if (e.touches.length === 0) {
    const dt = Date.now() - tStart;
    if (tMaxF === 1 && tMoved < 10 && dt < 230) wsSend({t: 'mc', b: 1, n: 1});
    else if (tMaxF === 2 && tMoved < 14 && dt < 260) wsSend({t: 'mc', b: 2, n: 1});
    tFingers = 0; tMaxF = 0;
  } else {
    tFingers = e.touches.length;
    if (tFingers === 1) { tLastX = e.touches[0].clientX; tLastY = e.touches[0].clientY; }
  }
}, {passive: false});
pad.addEventListener('touchcancel', () => { tFingers = 0; tMaxF = 0; });

document.querySelectorAll('[data-mbtn]').forEach(b => {
  const btn = +b.dataset.mbtn;
  b.addEventListener('pointerdown', e => {
    e.preventDefault();
    try { b.setPointerCapture(e.pointerId); } catch (_) {}
    b.classList.add('down');
    wsSend({t: 'mb', b: btn, d: 1});
  });
  const up = () => {
    if (!b.classList.contains('down')) return;
    b.classList.remove('down');
    wsSend({t: 'mb', b: btn, d: 0});
  };
  b.addEventListener('pointerup', up);
  b.addEventListener('pointercancel', up);
});
document.querySelectorAll('[data-mscr]').forEach(b => b.onclick = () => wsSend({t: 'ms', v: +b.dataset.mscr, h: 0}));

window.addEventListener('blur', () => { if (liveActive) liveReleaseAll(true); });
document.addEventListener('visibilitychange', () => { if (liveActive && document.hidden) liveReleaseAll(true); });

setPage(pageFromPath(), false);
api('/api/settings').then(fillSettings).catch(e => toast(e.message, true));
loadIdentity();
loadFiles();
loadWifi();
connect();
)KBEMU";
