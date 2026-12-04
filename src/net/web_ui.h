#pragma once
// Strona sterująca – wbudowana w firmware (zawsze zgodna z wersją API).

static const char kIndexHtml[] = R"KBEMU(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>KB-Emu</title>
<style>
:root{--bg:#f4f4f1;--card:#fff;--fg:#1c1c1a;--mute:#6b6b66;--line:#dcdcd6;--acc:#1f6f5c;--warn:#b5651d;--err:#b3261e;--ok:#2e7d32}
@media(prefers-color-scheme:dark){:root{--bg:#141413;--card:#1e1e1c;--fg:#ececea;--mute:#9a9a94;--line:#34342f;--acc:#4fb39a;--warn:#e0a060;--err:#ef6b62;--ok:#6cc070}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif}
main{max-width:680px;margin:0 auto;padding:16px}
header{display:flex;align-items:center;gap:10px;margin:4px 0 14px}
h1{font-size:20px;margin:0;letter-spacing:.02em}
h2{font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--mute);margin:0 0 10px}
.dot{width:9px;height:9px;border-radius:50%;background:var(--err)}
.dot.on{background:var(--ok)}
.net{margin-left:auto;color:var(--mute);font-size:13px;text-align:right}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin-bottom:12px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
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
.grid input{width:100%}
.grid input[type=checkbox]{width:auto;flex:none;margin:0}
.full{grid-column:1/-1}
.check{flex-direction:row!important;align-items:center;gap:8px!important}
details summary{cursor:pointer;font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--mute)}
details[open] summary{margin-bottom:10px}
#toast{position:fixed;left:50%;bottom:18px;transform:translateX(-50%);background:var(--fg);color:var(--bg);padding:9px 16px;border-radius:8px;opacity:0;transition:opacity .2s;pointer-events:none;max-width:90vw}
#toast.show{opacity:1}#toast.err{background:var(--err);color:#fff}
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
@media(max-width:480px){.grid{grid-template-columns:1fr}.files td.act a{display:none}}
</style>
</head>
<body>
<main>
<header>
  <span class="dot" id="live" title="połączenie na żywo"></span>
  <h1>KB-Emu</h1>
  <div class="net" id="net"></div>
</header>

<section>
  <div class="row">
    <span class="badge" id="state">…</span>
    <span class="meta" id="countdown"></span>
    <span class="meta warn" id="usbWarn"></span>
  </div>
  <div class="bar"><i id="bar"></i></div>
  <div class="meta" id="progress">&nbsp;</div>
  <div class="row" style="margin-top:10px">
    <button class="sec" id="btnPause" disabled>Pauza</button>
    <button class="stop" id="btnStop" disabled>Stop</button>
  </div>
</section>

<section>
  <h2>Ekran / Monitor PC</h2>
  <div class="row">
    <button class="sec" data-mmode="auto">Auto</button>
    <button class="sec" data-mmode="kbemu">KB-Emu</button>
    <button class="sec" data-mmode="monitor">Monitor PC</button>
    <span class="meta" id="monState" style="margin-left:auto"></span>
  </div>
  <div class="row" style="margin-top:8px">
    <button class="sec" data-mpage="0">Kokpit</button>
    <button class="sec" data-mpage="1">Wykresy</button>
    <button class="sec" data-mpage="2">Temp &amp; IO</button>
    <button class="sec" data-mpage="3">Zegar &amp; Media</button>
    <button class="sec" data-mpage="4">Poczta</button>
  </div>
  <div class="row" style="margin-top:8px">
    <label class="check" style="display:flex;font-size:13px;color:var(--mute);cursor:pointer">
      <input type="checkbox" id="mailAlert" style="width:auto;margin:0">
      Powiadomienia poczty na innych ekranach (odznacz w trybie gry)
    </label>
    <span class="meta" id="mailCount" style="margin-left:auto"></span>
  </div>
</section>

<section>
  <h2>Tekst</h2>
  <textarea id="text" placeholder="Wklej tekst do wpisania…" spellcheck="false"></textarea>
  <div class="row" style="margin-top:8px">
    <button id="btnType">Wpisz</button>
    <span class="meta" id="textInfo"></span>
    <span class="meta" id="repInfo" style="margin-left:auto"></span>
  </div>
  <p class="meta">Po kliknięciu kliknij w okno docelowe na komputerze – masz czas odliczania. <a href="/api/trace" target="_blank" style="color:inherit">Co wysłano?</a></p>
  <details>
    <summary>Makra – ściąga</summary>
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
</section>

<section>
  <h2>Pliki</h2>
  <div id="vols"><p class="meta">wczytywanie…</p></div>
  <div class="row" style="margin-top:6px">
    <input type="file" id="upFile" accept=".txt,text/plain">
    <select id="upVol"></select>
    <button id="btnUp" disabled>Wyślij</button>
  </div>
  <div class="bar" id="upBarWrap" hidden><i id="upBar"></i></div>
  <p class="meta">Pliki tekstowe w UTF-8. ★ = plik wpisywany po krótkim naciśnięciu BOOT (bez gwiazdki: tekst testowy).</p>
  <div class="row">
    <button type="button" class="sec" id="btnRefresh">Odśwież listę</button>
    <label class="meta check" style="display:flex;gap:6px;align-items:center"><input type="checkbox" id="usbDisk"> Widoczne w komputerze jako pendrive (restart)</label>
  </div>
</section>

<section>
  <h2>Prędkość i powtarzanie</h2>
  <form id="fSettings" class="grid">
    <label>Przerwa między znakami (ms)<input type="number" name="charDelayMs" min="0" max="5000"></label>
    <label>Losowy rozrzut ± (ms)<input type="number" name="jitterMs" min="0" max="5000"></label>
    <label>Czas wciśnięcia klawisza (ms)<input type="number" name="holdMs" min="1" max="500"></label>
    <label>Opóźnienie startu (s)<input type="number" name="startDelayS" min="0" max="60" step="0.5"></label>
    <label class="check full"><input type="checkbox" name="tildeDeadKey"> Tylda (~) jako klawisz martwy (Polski programisty w Windows)</label>
    <label class="check full"><input type="checkbox" name="macros"> Makra w tekście – {ENTER}, {DELAY 500}, {MOUSE 10 0}… (wyłącz, by wpisać tekst dosłownie)</label>
    <label>Powtarzanie<select name="repeatMode">
      <option value="once">raz</option>
      <option value="count">określoną liczbę razy</option>
      <option value="infinite">bez końca (do Stop)</option>
      <option value="duration">przez określony czas</option>
    </select></label>
    <label data-rep="count">Ile razy<input type="number" name="repeatCount" min="1" max="10000"></label>
    <label data-rep="duration">Jak długo (min)<input type="number" name="repeatDurationMin" min="0.1" max="10080" step="0.1"></label>
    <label data-rep="count infinite duration">Przerwa między powtórzeniami (s)<input type="number" name="repeatGapS" min="0" max="3600" step="0.1"></label>
    <label class="check full"><input type="checkbox" name="lcdFlip"> Obróć ekran urządzenia o 180°</label>
    <div class="row full"><button>Zapisz</button><span class="meta" id="speed"></span></div>
  </form>
</section>

<section>
  <h2>WiFi</h2>
  <p class="meta" id="staState"></p>
  <div id="nets"></div>
  <form id="fNet" class="grid">
    <label>Nazwa sieci<input type="text" name="ssid" maxlength="32" required list="scanList" autocomplete="off"></label>
    <label>Hasło<input type="password" name="password" maxlength="63" placeholder="puste = otwarta / bez zmian" autocomplete="new-password"></label>
    <div class="row full"><button>Dodaj / zmień hasło</button><button type="button" class="sec" id="btnScan">Skanuj okolicę</button></div>
  </form>
  <datalist id="scanList"></datalist>
  <div id="scanRes"></div>
  <p class="meta">Urządzenie samo łączy się z najsilniejszą zapisaną siecią w zasięgu. Własna sieć urządzenia działa zawsze (192.168.4.1).</p>
  <details style="margin-top:10px">
    <summary>Własna sieć urządzenia (AP)</summary>
    <form id="fAp" class="grid">
      <label>Nazwa<input type="text" name="apSsid" maxlength="32" required></label>
      <label>Hasło<input type="password" name="apPassword" minlength="8" maxlength="63" placeholder="bez zmian" autocomplete="new-password"></label>
      <div class="row full"><button>Zapisz i uruchom ponownie</button></div>
    </form>
  </details>
</section>
</main>
<div id="toast"></div>

<script>
const $ = id => document.getElementById(id);
const H = {'X-KBEmu': '1'};
let state = 'idle', usb = false, toastT;

function toast(msg, err) {
  const t = $('toast'); t.textContent = msg; t.className = 'show' + (err ? ' err' : '');
  clearTimeout(toastT); toastT = setTimeout(() => t.className = '', 3000);
}

async function api(url, body, type) {
  const opt = {method: body === undefined ? 'GET' : 'POST', headers: {...H}};
  if (body !== undefined) { opt.body = body; if (type) opt.headers['Content-Type'] = type; }
  const r = await fetch(url, opt);
  const j = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(j.error || ('HTTP ' + r.status));
  return j;
}

function render(s) {
  state = s.state; usb = s.usb;
  const b = $('state'); b.textContent = s.label; b.className = 'badge ' + s.state;
  $('bar').style.width = s.percent + '%';
  const rep = s.timeLeftMs ? ` · zostało ${fmtTime(s.timeLeftMs)}`
    : (s.passes !== 1 && s.state !== 'idle' ? ` · przejście ${s.pass}/${s.passes || '∞'}` : '');
  $('progress').textContent = s.total
    ? `${s.source} · ${s.percent}%${rep} · ${s.position}/${s.total} B · wpisano ${s.typed}` + (s.skipped ? ` · pominięto ${s.skipped}` : '')
    : ' ';
  $('countdown').textContent = s.state === 'countdown' ? `start za ${(s.countdownMs / 1000).toFixed(1)} s` : '';
  $('usbWarn').textContent = !s.usb ? 'komputer nie widzi klawiatury' : (s.caps ? 'Caps Lock włączony (zostanie wyłączony)' : '');
  $('btnPause').textContent = s.state === 'paused' ? 'Wznów' : 'Pauza';
  $('btnPause').disabled = $('btnStop').disabled = s.state === 'idle';
  $('btnType').disabled = s.state !== 'idle' || !s.usb;
  updateTypeButtons();
  const w = s.wifi, parts = [`AP ${w.apSsid}: ${w.apIp}`];
  if (w.staConnected) parts.push(`${w.staSsid}: ${w.staIp} (${w.hostname}.local)`);
  $('net').innerHTML = parts.map(p => p.replace(/[&<>]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]))).join('<br>');
  $('staState').textContent = 'Sieć: ' + w.staState;
  if (w.staConnected !== lastConn) { lastConn = w.staConnected; loadWifi(); }
  if (s.monitor) {
    const m = s.monitor;
    $('monState').textContent = m.online ? `dane z PC: aktywne (${m.pageName})` : 'dane z PC: brak';
    document.querySelectorAll('[data-mmode]').forEach(b => b.className = b.dataset.mmode === m.mode ? '' : 'sec');
    document.querySelectorAll('[data-mpage]').forEach(b => b.className = +b.dataset.mpage === m.page ? '' : 'sec');
    $('mailAlert').checked = !!m.mailAlert;
    $('mailCount').textContent = m.mail >= 0 ? `Poczta: ${m.mail}` : '';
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
  f.startDelayS.value = t.startDelayMs / 1000; f.tildeDeadKey.checked = t.tildeDeadKey;
  f.macros.checked = t.macros;
  f.repeatMode.value = t.repeatMode; f.repeatCount.value = t.repeatCount;
  f.repeatDurationMin.value = +(t.repeatDurationS / 60).toFixed(1); f.repeatGapS.value = t.repeatGapMs / 1000;
  f.lcdFlip.checked = d.lcdFlip;
  updateRepeatFields();
  $('repInfo').textContent = repeatLabel(t);
  updateSpeed();
}

function fmtTime(ms) {
  const t = Math.ceil(ms / 1000), h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60, s = t % 60;
  return (h ? h + ':' + String(m).padStart(2, '0') : m) + ':' + String(s).padStart(2, '0');
}

function repeatLabel(t) {
  switch (t.repeatMode) {
    case 'count': return `powtarzanie: ${t.repeatCount}×`;
    case 'infinite': return 'powtarzanie: bez końca';
    case 'duration': return `powtarzanie: przez ${fmtTime(t.repeatDurationS * 1000)}`;
    default: return '';
  }
}

function updateRepeatFields() {
  const mode = $('fSettings').repeatMode.value;
  document.querySelectorAll('[data-rep]').forEach(l => l.hidden = !l.dataset.rep.split(' ').includes(mode));
}

function updateSpeed() {
  const f = $('fSettings'), per = (+f.charDelayMs.value || 0) + (+f.holdMs.value || 0);
  $('speed').textContent = per > 0 ? `≈ ${Math.round(60000 / per)} znaków/min` : '';
}

const enc = new TextEncoder();
function updateTextInfo() {
  const t = $('text').value, bytes = enc.encode(t).length;
  $('textInfo').textContent = t ? `${[...t].length} znaków · ${(bytes / 1024).toFixed(1)} KB` + (bytes > 32768 ? ' – za dużo (max 32 KB)' : '') : '';
}

$('text').addEventListener('input', updateTextInfo);
$('fSettings').addEventListener('input', updateSpeed);
$('fSettings').repeatMode.addEventListener('change', updateRepeatFields);

$('btnType').onclick = async () => {
  const t = $('text').value;
  if (!t) return toast('Wpisz albo wklej tekst', true);
  try { await api('/api/type', t, 'text/plain;charset=utf-8'); toast('Start – kliknij w okno docelowe'); }
  catch (e) { toast(e.message, true); }
};
$('btnPause').onclick = () => api('/api/cmd', new URLSearchParams({c: 'toggle'})).catch(e => toast(e.message, true));
$('btnStop').onclick = () => api('/api/cmd', new URLSearchParams({c: 'stop'})).catch(e => toast(e.message, true));

$('fSettings').onsubmit = async e => {
  e.preventDefault();
  const f = e.target;
  const p = new URLSearchParams({
    charDelayMs: f.charDelayMs.value, jitterMs: f.jitterMs.value, holdMs: f.holdMs.value,
    startDelayMs: Math.round(parseFloat(f.startDelayS.value || 0) * 1000), tildeDeadKey: f.tildeDeadKey.checked ? '1' : '0', macros: f.macros.checked ? '1' : '0',
    repeatMode: f.repeatMode.value, repeatCount: f.repeatCount.value,
    repeatDurationS: Math.max(1, Math.round(parseFloat(f.repeatDurationMin.value || 1) * 60)),
    repeatGapMs: Math.round(parseFloat(f.repeatGapS.value || 0) * 1000), lcdFlip: f.lcdFlip.checked ? '1' : '0'});
  try { fillSettings(await api('/api/settings', p)); toast('Zapisano'); }
  catch (err) { toast(err.message, true); }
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
      const del = el('button', {className: 'sec', textContent: 'Usuń'});
      del.onclick = () => { if (confirm(`Usunąć sieć ${n.ssid}?`)) netCmd('delete', {ssid: n.ssid}); };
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
    const pick = el('button', {className: 'sec', textContent: 'Wybierz'});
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
  if (!confirm('Zapisać i uruchomić urządzenie ponownie? Pisanie zostanie przerwane, a USB podłączy się na nowo.')) return;
  try { await api('/api/wifi/ap', new URLSearchParams(new FormData(e.target))); toast('Zapisano – restart…'); }
  catch (err) { toast(err.message, true); }
};

// --- pliki ---
function fmtB(b) {
  if (b < 1024) return b + ' B';
  if (b < 1048576) return (b / 1024).toFixed(1) + ' KB';
  if (b < 1073741824) return (b / 1048576).toFixed(1) + ' MB';
  return (b / 1073741824).toFixed(1) + ' GB';
}

function el(tag, props = {}, ...kids) {
  const e = document.createElement(tag);
  Object.assign(e, props);
  e.append(...kids);
  return e;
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
    if (v.id === 'usb') box.append(el('p', {className: 'meta', textContent: d.usbDisk
      ? 'Kopiuj pliki z Eksploratora Windows (dysk KBEMU). Urządzenie tylko czyta – usuwanie też z Eksploratora.'
      : 'Pendrive wyłączony – zaznacz opcję poniżej, by widzieć ten dysk w komputerze.'}));
    if (!v.files.length) { box.append(el('p', {className: 'meta', textContent: 'brak plików'})); continue; }
    const t = el('table', {className: 'files'});
    for (const f of v.files) {
      const isBtn = d.button.vol === v.id && d.button.name === f.name;
      const star = el('button', {className: 'star' + (isBtn ? ' on' : ''), textContent: isBtn ? '★' : '☆', title: 'plik dla przycisku BOOT'});
      star.onclick = () => fileCmd('button', isBtn ? {name: ''} : {vol: v.id, name: f.name});
      const typeB = el('button', {className: 'typeBtn', textContent: 'Wpisz'});
      typeB.onclick = () => fileCmd('type', {vol: v.id, name: f.name}, 'Start – kliknij w okno docelowe');
      const del = el('button', {className: 'sec', textContent: 'Usuń'});
      del.onclick = () => { if (confirm(`Usunąć ${f.name}?`)) fileCmd('delete', {vol: v.id, name: f.name}); };
      const view = el('a', {href: `/api/files/raw?vol=${v.id}&name=${encodeURIComponent(f.name)}`, target: '_blank', textContent: 'podgląd'});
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
  if (!confirm((on ? 'Włączyć' : 'Wyłączyć') + ' pendrive? Urządzenie uruchomi się ponownie i podłączy do USB na nowo.')) {
    e.target.checked = !on;
    return;
  }
  try { await api('/api/usbdisk', new URLSearchParams({enabled: on ? '1' : '0'})); toast('Zapisano – restart…'); }
  catch (err) { toast(err.message, true); e.target.checked = !on; }
};
// Pliki kopiowane z Eksploratora pojawiają się bez klikania (gdy karta jest widoczna).
setInterval(() => { if (document.visibilityState === 'visible' && state === 'idle') loadFiles(); }, 15000);

api('/api/settings').then(fillSettings).catch(e => toast(e.message, true));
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
loadFiles();
loadWifi();
connect();
</script>
</body>
</html>
)KBEMU";
