#!/usr/bin/env python3
"""
Czytnik nieprzeczytanych wiadomości Thunderbirda zgodny z ustawieniami dodatku
NTFNTF (Notify on This Folder Not That Folder, id: ntfntf@dan-sullivan.co.uk).

Działa na Windows, WSL (czyta profil Windowsa z /mnt/c/Users/...) i czystym Linuxie.
Można uruchomić bezpośrednio do diagnostyki:
  python thunderbird_ntfntf.py [--profile ŚCIEŻKA]
"""

from __future__ import annotations

import argparse
import configparser
import email.header
import email.utils
import glob
import json
import os
import platform
import re
import shutil
import sqlite3
import tempfile
import time
from pathlib import Path
from typing import Any
from urllib.parse import unquote

NTFNTF_EXT_ID = "ntfntf@dan-sullivan.co.uk"


# --- Pure-Python raw Snappy decompressor (Mozilla IndexedDB compression) ----

def snappy_decompress(data: bytes) -> bytes:
    """Dekompresuje surowy blok Snappy (używany w kolumnie data w Mozilla IDB)."""
    n = len(data)
    if n == 0:
        return b""
    i = 0
    # Varint: długość po dekompresji
    uncompressed_len = 0
    shift = 0
    while i < n:
        b = data[i]
        i += 1
        uncompressed_len |= (b & 0x7F) << shift
        if not (b & 0x80):
            break
        shift += 7
        if shift > 35:
            raise ValueError("invalid snappy varint")
    if uncompressed_len > 32 * 1024 * 1024:
        raise ValueError("snappy payload too large")

    out = bytearray()
    while i < n:
        tag = data[i]
        i += 1
        kind = tag & 0x03
        if kind == 0:  # Literal
            lit_len = (tag >> 2) + 1
            if lit_len > 60:
                extra = lit_len - 60
                if i + extra > n:
                    raise ValueError("truncated snappy literal length")
                lit_len = int.from_bytes(data[i : i + extra], "little") + 1
                i += extra
            if i + lit_len > n:
                raise ValueError("truncated snappy literal")
            out.extend(data[i : i + lit_len])
            i += lit_len
        else:
            if kind == 1:
                length = ((tag >> 2) & 0x07) + 4
                if i >= n:
                    raise ValueError("truncated snappy copy1")
                offset = ((tag & 0xE0) << 3) | data[i]
                i += 1
            elif kind == 2:
                length = (tag >> 2) + 1
                if i + 2 > n:
                    raise ValueError("truncated snappy copy2")
                offset = int.from_bytes(data[i : i + 2], "little")
                i += 2
            else:
                length = (tag >> 2) + 1
                if i + 4 > n:
                    raise ValueError("truncated snappy copy4")
                offset = int.from_bytes(data[i : i + 4], "little")
                i += 4
            if offset == 0 or offset > len(out):
                raise ValueError("invalid snappy offset")
            start = len(out) - offset
            if length <= offset:
                out.extend(out[start : start + length])
            else:
                for _ in range(length):
                    out.append(out[-offset])
    if len(out) != uncompressed_len:
        raise ValueError(f"snappy length mismatch: {len(out)} != {uncompressed_len}")
    return bytes(out)


def snappy_decompress_framed(data: bytes) -> bytes:
    """Dekompresuje Snappy Framing Format (używany przez Mozilla IndexedDB w TB 115+/128+)."""
    n = len(data)
    i = 0
    out = bytearray()
    saw_chunk = False
    while i + 4 <= n:
        chunk_type = data[i]
        chunk_len = int.from_bytes(data[i + 1 : i + 4], "little")
        i += 4
        if i + chunk_len > n:
            raise ValueError("truncated snappy frame")
        payload = data[i : i + chunk_len]
        i += chunk_len
        if chunk_type == 0xFF:  # Stream identifier ("sNaPpY")
            if payload != b"sNaPpY":
                raise ValueError("invalid snappy stream header")
            saw_chunk = True
        elif chunk_type == 0x00:  # Compressed data (4B masked CRC + raw snappy)
            if len(payload) < 4:
                raise ValueError("truncated snappy compressed chunk")
            out.extend(snappy_decompress(payload[4:]))
            saw_chunk = True
        elif chunk_type == 0x01:  # Uncompressed data (4B masked CRC + raw bytes)
            if len(payload) < 4:
                raise ValueError("truncated snappy uncompressed chunk")
            out.extend(payload[4:])
            saw_chunk = True
        elif 0x80 <= chunk_type <= 0xFD:  # Skippable padding/metadata chunks
            saw_chunk = True
        else:
            raise ValueError(f"unknown snappy chunk type: {chunk_type:#x}")
    if not saw_chunk or i != n:
        raise ValueError("not a snappy framed stream")
    return bytes(out)


def _extract_json_objects(blob: bytes) -> list[dict[str, Any]]:
    """Wyciąga obiekty JSON z surowego lub zdekompresowanego bufora Mozilla StructuredClone."""
    candidates: list[str] = []
    # 1) Spróbuj Snappy Framing -> Raw Snappy -> surowy bufor
    raws: list[bytes] = []
    for fn in (snappy_decompress_framed, snappy_decompress):
        try:
            dec = fn(blob)
            if dec:
                raws.append(dec)
        except Exception:
            pass
    raws.append(blob)

    for raw in raws:
        # Mozilla StructuredClone zapisuje stringi jako Latin-1/UTF-8 lub UTF-16LE
        for text in (
            raw.decode("utf-8", errors="ignore"),
            raw.decode("utf-16-le", errors="ignore"),
            raw[1:].decode("utf-16-le", errors="ignore") if len(raw) > 1 else "",
        ):
            # Szukaj wszystkich kandydatów JSON zawierających "enabledFolders" lub "enabled"
            for marker in ('{"account', '"enabledFolders"', '"enabled"'):
                idx = text.find(marker)
                if idx < 0:
                    continue
                # Cofnij się do otwierającego '{'
                start = text.rfind("{", 0, idx + 1)
                if start < 0:
                    continue
                # Znajdź zbalansowany obiekt JSON
                depth = 0
                in_str = False
                esc = False
                for pos in range(start, len(text)):
                    ch = text[pos]
                    if in_str:
                        if esc:
                            esc = False
                        elif ch == "\\":
                            esc = True
                        elif ch == '"':
                            in_str = False
                    else:
                        if ch == '"':
                            in_str = True
                        elif ch == "{":
                            depth += 1
                        elif ch == "}":
                            depth -= 1
                            if depth == 0:
                                candidates.append(text[start : pos + 1])
                                break

    parsed: list[dict[str, Any]] = []
    seen: set[str] = set()
    for c in candidates:
        if c in seen:
            continue
        seen.add(c)
        try:
            obj = json.loads(c)
            if isinstance(obj, dict):
                parsed.append(obj)
        except Exception:
            continue
    return parsed


# --- Wykrywanie profilu Thunderbirda ----------------------------------------

def _is_wsl() -> bool:
    return "microsoft" in platform.release().lower()


def _win_to_wsl_path(p: str) -> str:
    m = re.match(r"^([A-Za-z]):[\\/](.*)$", p)
    if not m:
        return p
    drive = m.group(1).lower()
    rest = m.group(2).replace("\\", "/")
    return f"/mnt/{drive}/{rest}"


def find_thunderbird_profile(explicit: str | None = None) -> Path | None:
    if explicit:
        p = Path(explicit).expanduser()
        return p if p.is_dir() else None

    roots: list[Path] = []
    if os.name == "nt":
        appdata = os.environ.get("APPDATA")
        if appdata:
            roots.append(Path(appdata) / "Thunderbird")
    else:
        home = Path.home()
        roots.extend([
            home / ".thunderbird",
            home / ".var" / "app" / "org.mozilla.Thunderbird" / ".thunderbird",
            home / "snap" / "thunderbird" / "common" / ".thunderbird",
        ])
        if _is_wsl():
            for user_dir in sorted(glob.glob("/mnt/c/Users/*")):
                tb = Path(user_dir) / "AppData" / "Roaming" / "Thunderbird"
                if tb.is_dir():
                    roots.append(tb)

    for root in roots:
        # 1) Spróbuj installs.ini / profiles.ini
        for ini_name in ("installs.ini", "profiles.ini"):
            ini_path = root / ini_name
            if not ini_path.is_file():
                continue
            cp = configparser.RawConfigParser()
            try:
                cp.read(ini_path, encoding="utf-8")
            except Exception:
                continue
            # installs.ini ma Default=Profiles/xxxx
            for sec in cp.sections():
                if cp.has_option(sec, "Default"):
                    val = cp.get(sec, "Default").strip()
                    if val not in ("0", "1"):
                        cand = root / val.replace("\\", "/")
                        if (cand / "prefs.js").is_file():
                            return cand
            # profiles.ini ma sekcje ProfileN z Default=1 i Path=...
            for sec in cp.sections():
                if sec.startswith("Profile") and cp.get(sec, "Default", fallback="0") == "1":
                    rel = cp.get(sec, "IsRelative", fallback="1") == "1"
                    raw_path = cp.get(sec, "Path", fallback="").strip()
                    if raw_path:
                        cand = (root / raw_path.replace("\\", "/")) if rel else Path(raw_path)
                        if (cand / "prefs.js").is_file():
                            return cand

        # 2) Awaryjnie: najświeższy folder z prefs.js
        prof_dir = root / "Profiles" if (root / "Profiles").is_dir() else root
        candidates = [p.parent for p in prof_dir.glob("*/prefs.js")]
        if candidates:
            candidates.sort(key=lambda d: (d / "prefs.js").stat().st_mtime, reverse=True)
            return candidates[0]

    return None


# --- Parsowanie prefs.js ----------------------------------------------------

PREF_RE = re.compile(r'user_pref\(\s*"([^"]+)"\s*,\s*(.+?)\s*\)\s*;')


def parse_prefs(profile: Path) -> dict[str, Any]:
    prefs: dict[str, Any] = {}
    prefs_file = profile / "prefs.js"
    if not prefs_file.is_file():
        return prefs
    try:
        text = prefs_file.read_text(encoding="utf-8", errors="ignore")
    except OSError:
        return prefs
    for m in PREF_RE.finditer(text):
        key, raw_val = m.group(1), m.group(2)
        try:
            prefs[key] = json.loads(raw_val)
        except Exception:
            prefs[key] = raw_val
    return prefs


def resolve_account_dirs(profile: Path, prefs: dict[str, Any]) -> dict[str, Path]:
    """Mapuje accountId (np. 'account1') -> ścieżka katalogu serwera na dysku."""
    acc_to_server: dict[str, str] = {}
    for k, v in prefs.items():
        m = re.match(r"^mail\.account\.(account\d+)\.server$", k)
        if m and isinstance(v, str):
            acc_to_server[m.group(1)] = v

    result: dict[str, Path] = {}
    for acc_id, srv_id in acc_to_server.items():
        dir_rel = prefs.get(f"mail.server.{srv_id}.directory-rel")
        dir_abs = prefs.get(f"mail.server.{srv_id}.directory")
        resolved: Path | None = None
        if isinstance(dir_rel, str) and dir_rel.startswith("[ProfD]"):
            rel_part = dir_rel[len("[ProfD]") :].lstrip("/\\").replace("\\", "/")
            cand = profile / rel_part
            if cand.is_dir():
                resolved = cand
        if resolved is None and isinstance(dir_abs, str):
            p_str = _win_to_wsl_path(dir_abs) if _is_wsl() else dir_abs
            cand = Path(p_str)
            if cand.is_dir():
                resolved = cand
        if resolved is not None:
            result[acc_id] = resolved
    return result


# --- Odczyt ustawień NTFNTF z IndexedDB -------------------------------------

def read_ntfntf_config(
    profile: Path, prefs: dict[str, Any], debug: bool = False
) -> tuple[bool, dict[str, list[str]]] | None:
    """
    Zwraca (global_enabled, {account_id: ["/Inbox", "/Inbox/Work", ...]})
    albo None, jeśli nie znaleziono danych NTFNTF.
    """
    global_enabled = True
    mailboxes: dict[str, Any] | None = None

    def inspect_obj(obj: dict[str, Any]) -> None:
        nonlocal global_enabled, mailboxes
        if "enabled" in obj and "version" in obj and isinstance(obj["enabled"], bool):
            global_enabled = obj["enabled"]
        elif any(isinstance(v, dict) and "enabledFolders" in v for v in obj.values()):
            mailboxes = obj
        elif "mailboxes" in obj:
            mb = obj["mailboxes"]
            if isinstance(mb, str):
                try:
                    mb = json.loads(mb)
                except Exception:
                    mb = None
            if isinstance(mb, dict):
                mailboxes = mb
            st = obj.get("settings")
            if isinstance(st, str):
                try:
                    st = json.loads(st)
                except Exception:
                    st = None
            if isinstance(st, dict) and isinstance(st.get("enabled"), bool):
                global_enabled = st["enabled"]

    # 0) Starszy format: browser-extension-data/ntfntf@.../storage.js
    legacy_file = profile / "browser-extension-data" / NTFNTF_EXT_ID / "storage.js"
    if legacy_file.is_file():
        if debug:
            print(f"[debug] Sprawdzam legacy storage.js: {legacy_file}")
        try:
            obj = json.loads(legacy_file.read_text(encoding="utf-8", errors="ignore"))
            if isinstance(obj, dict):
                inspect_obj(obj)
        except Exception as e:
            if debug:
                print(f"[debug] Błąd legacy storage.js: {e}")

    # 1) Nowoczesny format: IndexedDB w storage/default/moz-extension+++<UUID>*/idb/
    if mailboxes is None:
        uuids_raw = prefs.get("extensions.webextensions.uuids")
        if isinstance(uuids_raw, str):
            try:
                uuids = json.loads(uuids_raw)
            except Exception:
                uuids = {}
        elif isinstance(uuids_raw, dict):
            uuids = uuids_raw
        else:
            uuids = {}

        uuid = uuids.get(NTFNTF_EXT_ID)
        if not uuid:
            for k, v in uuids.items():
                if "ntfntf" in str(k).lower():
                    uuid = v
                    if debug:
                        print(f"[debug] Dopasowano rozszerzenie: {k} -> {uuid}")
                    break
        if debug:
            print(f"[debug] NTFNTF UUID z prefs.js: {uuid!r}")
        if not uuid:
            return None

        storage_def = profile / "storage" / "default"
        ext_dirs = sorted(storage_def.glob(f"moz-extension+++{uuid}*")) if storage_def.is_dir() else []
        if debug:
            print(f"[debug] Katalogi moz-extension: {[str(d) for d in ext_dirs]}")

        sqlite_files: list[Path] = []
        extra_blobs: list[Path] = []
        for ext_dir in ext_dirs:
            idb_dir = ext_dir / "idb"
            if not idb_dir.is_dir():
                continue
            sqlite_files.extend(sorted(idb_dir.glob("*.sqlite")))
            for fdir in sorted(idb_dir.glob("*.files")):
                if fdir.is_dir():
                    extra_blobs.extend(p for p in fdir.iterdir() if p.is_file())

        if debug:
            print(f"[debug] Pliki sqlite: {[p.name for p in sqlite_files]}, .files: {len(extra_blobs)}")

        with tempfile.TemporaryDirectory(prefix="kbemu_ntfntf_") as tmp:
            for sf in sqlite_files:
                dst = Path(tmp) / sf.name
                try:
                    shutil.copy2(sf, dst)
                    for ext in ("-wal", "-shm"):
                        side = sf.with_name(sf.name + ext)
                        if side.is_file():
                            shutil.copy2(side, Path(tmp) / side.name)
                except OSError as e:
                    if debug:
                        print(f"[debug] Nie udało się skopiować {sf}: {e}")
                    continue

                try:
                    conn = sqlite3.connect(str(dst))
                    cur = conn.cursor()
                    cur.execute("SELECT data FROM object_data")
                    rows = cur.fetchall()
                    conn.close()
                except sqlite3.Error as e:
                    if debug:
                        print(f"[debug] Błąd SQLite {sf.name}: {e}")
                    continue

                if debug:
                    print(f"[debug] {sf.name}: {len(rows)} wierszy w object_data")
                for idx, (blob,) in enumerate(rows):
                    if not isinstance(blob, (bytes, bytearray)):
                        continue
                    b = bytes(blob)
                    objs = _extract_json_objects(b)
                    if debug:
                        print(f"[debug]   wiersz {idx}: {len(b)} B, magic={b[:10]!r}, znaleziono JSON={len(objs)}")
                    for obj in objs:
                        inspect_obj(obj)

        for bf in extra_blobs:
            try:
                b = bf.read_bytes()
            except OSError:
                continue
            for obj in _extract_json_objects(b):
                inspect_obj(obj)

    if mailboxes is None:
        return None

    enabled_by_acc: dict[str, list[str]] = {}

    def walk_folders(folder_map: dict[str, Any], acc_list: list[str]) -> None:
        for _name, info in folder_map.items():
            if not isinstance(info, dict):
                continue
            if info.get("enabled") is True and isinstance(info.get("path"), str):
                acc_list.append(info["path"])
            subs = info.get("subFolders")
            if isinstance(subs, dict):
                walk_folders(subs, acc_list)

    for acc_id, acc_cfg in mailboxes.items():
        if not isinstance(acc_cfg, dict):
            continue
        ef = acc_cfg.get("enabledFolders")
        if isinstance(ef, dict):
            paths: list[str] = []
            walk_folders(ef, paths)
            enabled_by_acc[acc_id] = paths

    return global_enabled, enabled_by_acc


# --- Odczyt liczby nieprzeczytanych (.msf Mork + folderCache.json) ----------

def _find_child_ci(parent: Path, name: str) -> Path | None:
    """Znajduje plik/katalog w parent (case-insensitive, pomocne dla INBOX vs Inbox)."""
    direct = parent / name
    if direct.exists():
        return direct
    low = name.lower()
    try:
        for entry in parent.iterdir():
            if entry.name.lower() == low:
                return entry
    except OSError:
        pass
    return None


def resolve_msf_path(server_dir: Path, folder_path: str) -> Path | None:
    """Zamienia ścieżkę folderu Thunderbirda (np. '/Inbox/Praca') na plik .msf."""
    parts = [unquote(p) for p in folder_path.strip("/").split("/") if p]
    if not parts:
        return None
    cur = server_dir
    for part in parts[:-1]:
        sub = _find_child_ci(cur, part + ".sbd")
        if sub is None or not sub.is_dir():
            return None
        cur = sub
    return _find_child_ci(cur, parts[-1] + ".msf")


def _mork_unescape(s: str) -> str:
    """Dekoduje sekwencje Mork ($XX, \\), \\\\) do UTF-8."""
    raw = bytearray()
    i = 0
    n = len(s)
    while i < n:
        ch = s[i]
        if ch == "$" and i + 2 < n:
            try:
                raw.append(int(s[i + 1 : i + 3], 16))
                i += 3
                continue
            except ValueError:
                pass
        elif ch == "\\" and i + 1 < n:
            nxt = s[i + 1]
            if nxt in ("\r", "\n"):
                i += 2
                continue
            raw.extend(nxt.encode("latin-1", errors="ignore"))
            i += 2
            continue
        raw.extend(ch.encode("latin-1", errors="ignore"))
        i += 1
    return raw.decode("utf-8", errors="replace")


def _decode_mime(s: str) -> str:
    """Dekoduje nagłówki RFC 2047 (=?UTF-8?B?...?=) do zwykłego tekstu."""
    if "=?" not in s:
        return s.strip()
    try:
        return str(email.header.make_header(email.header.decode_header(s))).strip()
    except Exception:
        return s.strip()


def _clean_sender(raw_sender: str) -> str:
    dec = _decode_mime(raw_sender)
    name, addr = email.utils.parseaddr(dec)
    return (name or addr or dec).strip()


def _parse_mork_cells(cells_str: str, col_id_to_name: dict[str, str], val_atoms: dict[str, str]) -> dict[str, str]:
    """Parsuje komórki (^COL=val) oraz (^COL^ATOM) z wnętrza wiersza Mork (z tolerancją na białe znaki)."""
    out: dict[str, str] = {}
    i = 0
    n = len(cells_str)
    while i < n:
        if cells_str[i] == "(":
            i += 1
            while i < n and cells_str[i] in " \t\r\n":
                i += 1
            # Usuwanie komórki Mork: (-^COL)
            if i + 1 < n and cells_str[i] == "-" and cells_str[i + 1] == "^":
                i += 2
                col_start = i
                while i < n and cells_str[i] in "0123456789abcdefABCDEF":
                    i += 1
                cname = col_id_to_name.get(cells_str[col_start:i].upper())
                if cname:
                    out[cname] = ""
                while i < n and cells_str[i] != ")":
                    i += 1
                if i < n:
                    i += 1
                continue
            if i < n and cells_str[i] == "^":
                i += 1
                col_start = i
                while i < n and cells_str[i] in "0123456789abcdefABCDEF":
                    i += 1
                cid = cells_str[col_start:i].upper()
                while i < n and cells_str[i] in " \t\r\n":
                    i += 1
                if i < n and cells_str[i] == "=":
                    i += 1
                    val_start = i
                    while i < n:
                        if cells_str[i] == "\\" and i + 1 < n:
                            i += 2
                            continue
                        if cells_str[i] == ")":
                            break
                        i += 1
                    cname = col_id_to_name.get(cid)
                    if cname:
                        out[cname] = _mork_unescape(cells_str[val_start:i])
                    if i < n and cells_str[i] == ")":
                        i += 1
                    continue
                elif i < n and cells_str[i] == "^":
                    i += 1
                    ref_start = i
                    while i < n and cells_str[i] in "0123456789abcdefABCDEF":
                        i += 1
                    ref = cells_str[ref_start:i].upper()
                    cname = col_id_to_name.get(cid)
                    if cname:
                        out[cname] = val_atoms.get(ref, "")
                    while i < n and cells_str[i] != ")":
                        i += 1
                    if i < n:
                        i += 1
                    continue
            # Pomiń nieznany nawias
            while i < n:
                if cells_str[i] == "\\" and i + 1 < n:
                    i += 2
                    continue
                if cells_str[i] == ")":
                    i += 1
                    break
                i += 1
        else:
            i += 1
    return out


def _read_balanced(text: str, start: int, open_ch: str, close_ch: str) -> tuple[str, int]:
    """Czyta blok od open_ch do pasującego close_ch, pomijając zawartość nawiasów (...) z ucieczkami."""
    n = len(text)
    i = start + 1
    depth = 1
    in_paren = False
    while i < n and depth > 0:
        ch = text[i]
        if in_paren:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == ")":
                in_paren = False
        else:
            if ch == "(":
                in_paren = True
            elif ch == open_ch:
                depth += 1
            elif ch == close_ch:
                depth -= 1
                if depth == 0:
                    return text[start + 1 : i], i + 1
        i += 1
    return text[start + 1 :], n


def _strip_mork_comments(text: str) -> str:
    """Usuwa komentarze Mork (// do końca linii) TYLKO poza nawiasami (...), zachowując np. https://."""
    out: list[str] = []
    i = 0
    n = len(text)
    in_paren = False
    while i < n:
        ch = text[i]
        if in_paren:
            if ch == "\\" and i + 1 < n:
                out.append(text[i : i + 2])
                i += 2
                continue
            if ch == ")":
                in_paren = False
            out.append(ch)
            i += 1
        else:
            if ch == "(":
                in_paren = True
                out.append(ch)
                i += 1
            elif ch == "/" and i + 1 < n and text[i + 1] == "/":
                while i < n and text[i] not in "\r\n":
                    i += 1
            else:
                out.append(ch)
                i += 1
    return "".join(out)


def read_msf_unread_messages(
    msf_path: Path, limit: int = 8, debug: bool = False
) -> list[tuple[int, str, str, str]]:
    """
    Wyciąga listę nieprzeczytanych wiadomości (date_ts, row_key, sender, subject) z pliku Mork .msf.
    Respektuje zakres wierszy (msgs:all), aktualizacje flag/wierszy oraz usunięcia (-rowId) z tabeli.
    """
    try:
        raw = msf_path.read_bytes()
    except OSError:
        return []
    text = raw.decode("latin-1", errors="ignore")
    text = re.sub(r"\\\r?\n", "", text)
    text = _strip_mork_comments(text)
    # Usuń znaczniki grup transakcji Mork (@$${1{@ ... @$$}1}@), żeby nie udawały tabel {...}
    text = re.sub(r"@\$\$\{[0-9A-Fa-f]+\{@|@\$\$\}[0-9A-Fa-f]+\}@", "\n", text)

    col_atoms: dict[str, str] = {}
    val_atoms: dict[str, str] = {}
    rows: dict[str, dict[str, str]] = {}
    live_msg_ids: set[str] = set()
    deleted_ids: set[str] = set()
    saw_main_table = False

    # Mork (morkWriter.cpp) łamie długie linie PRZED znakiem '=': (773D\n    =wartość)
    pair_re = re.compile(r"\(\s*([0-9A-Fa-f]+)\s*=((?:\\.|[^)])*)\)")
    row_hdr_re = re.compile(r"^\s*([-+]?)([0-9A-Fa-f]+)(?::\^([0-9A-Fa-f]+))?")
    tbl_hdr_re = re.compile(r"^\s*([-+]?)([0-9A-Fa-f]+)(?::\^([0-9A-Fa-f]+))?")

    want_cols = {"subject", "sender", "date", "flags", "message-id"}
    col_id_to_name: dict[str, str] = {}
    msg_scope_ids: set[str] = set()
    non_msg_scope_ids: set[str] = set()

    def refresh_col_maps() -> None:
        col_id_to_name.clear()
        msg_scope_ids.clear()
        non_msg_scope_ids.clear()
        for cid, name in col_atoms.items():
            if name in want_cols:
                col_id_to_name[cid] = name
            if name == "ns:msg:db:row:scope:msgs:all":
                msg_scope_ids.add(cid)
            elif name.startswith("ns:msg:db:row:scope:"):
                non_msg_scope_ids.add(cid)

    def handle_row(body: str, in_main_msg_table: bool, in_any_msg_scope: bool) -> None:
        m = row_hdr_re.match(body)
        if not m:
            return
        sign, rid, scope = m.group(1), m.group(2).upper(), (m.group(3) or "").upper()
        if scope and scope in non_msg_scope_ids:
            return
        is_msg = in_main_msg_table or in_any_msg_scope or (scope in msg_scope_ids) or (not scope and rid in rows)
        if not is_msg:
            return
        rest = body[m.end() :]
        cells = _parse_mork_cells(rest, col_id_to_name, val_atoms)
        if debug and cells and ("date" in cells or "flags" in cells):
            rows.setdefault(rid, {})["_raw"] = rest[:220]
        if sign == "-":
            if not cells and "(" not in rest:
                # [-rid] bez komórek = usunięcie wiersza
                if in_main_msg_table:
                    live_msg_ids.discard(rid)
                    deleted_ids.add(rid)
                return
            # [-rid (^...)] z komórkami = wycięcie starych komórek i nadpisanie nowymi
            rows[rid] = dict(cells)
            if debug:
                rows[rid]["_raw"] = rest[:220]
            if in_main_msg_table:
                live_msg_ids.add(rid)
                deleted_ids.discard(rid)
            return
        if in_main_msg_table:
            live_msg_ids.add(rid)
            deleted_ids.discard(rid)
        if cells:
            rows.setdefault(rid, {}).update(cells)

    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        if ch == "<":
            body, i = _read_balanced(text, i, "<", ">")
            is_col = "(a=c)" in body
            target = col_atoms if is_col else val_atoms
            for pm in pair_re.finditer(body):
                aid = pm.group(1).upper()
                # Pomiń nagłówki słownika typu (a=c), (f=iso-8859-1) – prawdziwe atomy mają ID >= 0x80
                if len(aid) == 1:
                    continue
                target[aid] = _mork_unescape(pm.group(2))
            if is_col:
                refresh_col_maps()
        elif ch == "{":
            body, i = _read_balanced(text, i, "{", "}")
            tm = tbl_hdr_re.match(body)
            if not tm:
                continue
            t_sign = tm.group(1)
            t_id = tm.group(2).upper()
            t_scope = (tm.group(3) or "").upper()
            if t_scope and t_scope in non_msg_scope_ids:
                continue
            in_msg_scope = (t_scope in msg_scope_ids) or (not t_scope and not msg_scope_ids)
            is_main_tbl = in_msg_scope and (t_id == "1")
            if is_main_tbl:
                saw_main_table = True
                if t_sign == "-":
                    live_msg_ids.clear()
            j = tm.end()
            bn = len(body)
            while j < bn:
                c = body[j]
                if c == "[":
                    rbody, j = _read_balanced(body, j, "[", "]")
                    handle_row(rbody, in_main_msg_table=is_main_tbl, in_any_msg_scope=in_msg_scope)
                elif c == "{":
                    _, j = _read_balanced(body, j, "{", "}")
                elif is_main_tbl and c in "-+0123456789abcdefABCDEF":
                    bm = re.match(r"([-+]?)([0-9A-Fa-f]+)(?::\^[0-9A-Fa-f]+)?", body[j:])
                    if bm:
                        bsign, brid = bm.group(1), bm.group(2).upper()
                        if bsign == "-":
                            live_msg_ids.discard(brid)
                            deleted_ids.add(brid)
                        else:
                            live_msg_ids.add(brid)
                            deleted_ids.discard(brid)
                        j += bm.end()
                    else:
                        j += 1
                else:
                    j += 1
        elif ch == "[":
            rbody, i = _read_balanced(text, i, "[", "]")
            handle_row(rbody, in_main_msg_table=False, in_any_msg_scope=False)
        else:
            i += 1

    # Jeśli tabela główna 1:^80 istnieje i ma wiersze, użyj jej; inaczej wszystkie wiersze nieusunięte
    if saw_main_table and live_msg_ids:
        candidate_ids = live_msg_ids
    else:
        candidate_ids = set(rows.keys()) - deleted_ids

    unread: list[tuple[int, str, str, str, str]] = []
    for rid in candidate_ids:
        row = rows.get(rid)
        if not row:
            continue
        if "subject" not in row and "sender" not in row:
            continue
        flags_s = row.get("flags", "0").strip()
        try:
            flags = int(flags_s, 16) if flags_s else 0
        except ValueError:
            continue
        # 0x0001 = MSG_FLAG_READ, 0x0008 = MSG_FLAG_EXPUNGED
        if (flags & 0x0001) != 0 or (flags & 0x0008) != 0:
            continue
        try:
            ts = int(row.get("date", "0") or "0", 16)
        except ValueError:
            ts = 0
        msg_key = row.get("message-id") or rid
        sender = _clean_sender(row.get("sender", ""))
        subj = _decode_mime(row.get("subject", ""))
        unread.append((ts, msg_key, sender, subj, f"rid={rid} flags={flags_s} raw={row.get('_raw','')}"))

    unread.sort(key=lambda x: x[0], reverse=True)
    if debug:
        print(
            f"[msf-debug] {msf_path.name}: cols={col_id_to_name} val_atoms={len(val_atoms)} "
            f"rows={len(rows)} live={len(live_msg_ids)} del={len(deleted_ids)} unread={len(unread)}"
        )
        for ts, mk, snd, sbj, dbg in unread[:3]:
            print(f"[msf-debug]   unread: ts={ts} from={snd!r} subj={sbj!r}")
            if not snd or not sbj:
                print(f"[msf-debug]     {dbg}")
                # Pokaż jak w surowym tekście zdefiniowane są brakujące atomy (^81^REF, ^82^REF)
                for col_id in ("81", "82", "88"):
                    rm = re.search(rf"\(\^{col_id}\^([0-9A-Fa-f]+)\)", dbg)
                    if rm:
                        ref = rm.group(1).upper()
                        in_va = ref in val_atoms
                        pos = text.upper().find(f"({ref}=")
                        snip = text[max(0, pos - 20) : pos + 100] if pos >= 0 else "NOT FOUND"
                        print(f"[msf-debug]     ref ^{col_id}^{ref}: in_val_atoms={in_va}, val={val_atoms.get(ref)!r}, file_snip={snip!r}")
    return [(ts, mk, snd, sbj) for ts, mk, snd, sbj, _ in unread[:limit]]


def read_msf_unread(msf_path: Path) -> int | None:
    """Czyta aktualną liczbę nieprzeczytanych wiadomości (numUnreadMsgs) z pliku Mork .msf."""
    try:
        raw = msf_path.read_bytes()
    except OSError:
        return None
    text = raw.decode("latin-1", errors="ignore")

    # Znajdź ID atomu dla 'numUnreadMsgs' w słowniku kolumn na początku pliku Mork
    atom_m = re.search(r"\(([0-9A-Fa-f]+)=numUnreadMsgs\)", text)
    atom_id = atom_m.group(1) if atom_m else "A2"

    # Zbierz słownik wartości (atom -> string), bo Mork może zapisać (^A2^8F) zamiast (^A2=5)
    val_atoms: dict[str, str] = {}
    for am in re.finditer(r"\(([0-9A-Fa-f]+)=([0-9A-Fa-f]{1,8})\)", text):
        val_atoms[am.group(1).upper()] = am.group(2)

    # Ostatnie wystąpienie ^<atom_id>=<hex> albo ^<atom_id>^<ref>
    pat = re.compile(rf"\^{re.escape(atom_id)}(?:=([0-9A-Fa-f]+)|\^([0-9A-Fa-f]+))")
    matches = list(pat.finditer(text))
    if not matches:
        return 0
    last = matches[-1]
    hex_str = last.group(1)
    if hex_str is None and last.group(2):
        hex_str = val_atoms.get(last.group(2).upper())
    if hex_str is None:
        return None
    try:
        val = int(hex_str, 16)
        return val if 0 <= val < 1000000 else None
    except ValueError:
        return None


def load_folder_cache(profile: Path) -> tuple[dict[str, int], float]:
    """
    Wczytuje folderCache.json jako mapę dokładna_ścieżka_msf -> totalUnreadMsgs
    oraz zwraca mtime pliku (0.0, gdy brak).
    """
    cache_file = profile / "folderCache.json"
    try:
        mtime = cache_file.stat().st_mtime
        data = json.loads(cache_file.read_text(encoding="utf-8", errors="ignore"))
    except Exception:
        return {}, 0.0
    out: dict[str, int] = {}
    if isinstance(data, dict):
        for k, v in data.items():
            if isinstance(v, dict) and isinstance(v.get("totalUnreadMsgs"), int):
                out[k] = max(0, v["totalUnreadMsgs"])
    return out, mtime


def folder_cache_lookup(cache: dict[str, int], msf: Path, fuzzy: bool = False) -> int | None:
    """
    Szuka wpisu folderu w folderCache.json. Najpierw dokładna ścieżka (natywna Windows
    albo /mnt/<dysk>/... z WSL przepisana na <DYSK>:\\...). folderCache.json potrafi
    trzymać stare wpisy różniące się tylko wielkością liter (np. Thunderbird vs thunderbird),
    dlatego dopasowanie bez rozróżniania wielkości liter jest tylko awaryjne (fuzzy=True).
    """
    candidates = [str(msf)]
    wm = re.match(r"^/mnt/([a-zA-Z])/(.*)$", msf.as_posix())
    if wm:
        candidates.append(f"{wm.group(1).upper()}:\\" + wm.group(2).replace("/", "\\"))
    for c in candidates:
        if c in cache:
            return cache[c]
    if fuzzy:
        tail = "/".join(msf.parts[-3:]).lower()
        for ck, cv in cache.items():
            if ck.replace("\\", "/").lower().endswith(tail):
                return cv
    return None


class ThunderbirdNtfntfMonitor:
    """Buforowany czytnik nieprzeczytanych wiadomości Thunderbirda wg ustawień NTFNTF."""

    def __init__(self, profile_path: str | None = None, poll_interval: float = 3.0, debug: bool = False) -> None:
        self.profile = find_thunderbird_profile(profile_path)
        self.poll_interval = poll_interval
        self.debug = debug
        self._last_cfg_t = 0.0
        self._last_poll_t = 0.0
        self._last_count: int | None = None
        self._last_items: list[dict[str, str]] = []
        self._seen_keys: set[str] = set()
        self._baseline_done = False
        self._new_seq = 0
        self._pending_new: list[tuple[float, dict[str, Any]]] = []  # (expires_at, event)
        self._global_enabled = True
        self._watched_msf: list[tuple[str, str, Path]] = []  # (acc_id, folder_path, msf_path)
        self.ntfntf_found = False

        if self.profile:
            self._reload_config()

    def _reload_config(self) -> None:
        self._last_cfg_t = time.monotonic()
        if not self.profile:
            return
        prefs = parse_prefs(self.profile)
        acc_dirs = resolve_account_dirs(self.profile, prefs)
        cfg = read_ntfntf_config(self.profile, prefs, debug=self.debug)
        if cfg is None:
            self.ntfntf_found = False
            self._watched_msf = []
            return
        self.ntfntf_found = True
        self._global_enabled, enabled_by_acc = cfg
        watched: list[tuple[str, str, Path]] = []
        for acc_id, paths in enabled_by_acc.items():
            srv_dir = acc_dirs.get(acc_id)
            if not srv_dir:
                continue
            for fpath in paths:
                msf = resolve_msf_path(srv_dir, fpath)
                if msf is not None:
                    watched.append((acc_id, fpath, msf))
        self._watched_msf = watched

    def unread_breakdown(self) -> list[tuple[str, str, int]]:
        """Zwraca listę (account_id, folder_path, unread_count) dla diagnostyki."""
        if not self.profile or not self.ntfntf_found or not self._global_enabled:
            return []
        cache, cache_mtime = load_folder_cache(self.profile)
        rows: list[tuple[str, str, int]] = []
        for acc_id, fpath, msf in self._watched_msf:
            cnt = read_msf_unread(msf)
            # Thunderbird zapisuje .msf leniwie: zmiana flagi "przeczytane" może siedzieć
            # w pamięci godzinami, a folderCache.json jest zapisywany częściej. Gdy cache
            # jest nowszy niż .msf, ufamy cache (to ta sama liczba, którą pokazuje TB).
            try:
                msf_mtime = msf.stat().st_mtime
            except OSError:
                msf_mtime = 0.0
            cached = folder_cache_lookup(cache, msf, fuzzy=cnt is None)
            if cached is not None and (cnt is None or cache_mtime > msf_mtime):
                cnt = cached
            if cnt is None:
                cnt = 0
            rows.append((acc_id, fpath, cnt))
        return rows

    def get_unread_count(self) -> int | None:
        if not self.profile:
            return None
        now = time.monotonic()
        if now - self._last_cfg_t >= 30.0:
            self._reload_config()
        if not self.ntfntf_found:
            return None
        if not self._global_enabled:
            self._last_count = 0
            return 0
        if self._last_count is not None and (now - self._last_poll_t) < self.poll_interval:
            return self._last_count

        self._last_poll_t = now
        breakdown = self.unread_breakdown()
        total = sum(c for _, _, c in breakdown)
        self._last_count = total
        if total > 0:
            # Skanuj TYLKO foldery, które faktycznie mają nieprzeczytane wiadomości
            unread_by_folder = {(a, fp): c for a, fp, c in breakdown if c > 0}
            msgs: list[tuple[int, str, str, str]] = []
            for acc_id, fpath, msf in self._watched_msf:
                fcnt = unread_by_folder.get((acc_id, fpath), 0)
                if fcnt <= 0:
                    continue
                for ts, mkey, sender, subj in read_msf_unread_messages(msf, limit=min(fcnt, 8), debug=self.debug):
                    full_key = f"{acc_id}:{fpath}:{mkey}"
                    msgs.append((ts, full_key, sender, subj))
            msgs.sort(key=lambda x: x[0], reverse=True)
            self._last_items = [{"f": s[:35], "s": subj[:95]} for _, _, s, subj in msgs[:4]]

            if not self._baseline_done:
                for _, fk, _, _ in msgs:
                    self._seen_keys.add(fk)
                self._baseline_done = True
            else:
                # Nowe maile w kolejności od najstarszego do najnowszego dla kolejki
                new_ones = [m for m in reversed(msgs) if m[1] not in self._seen_keys]
                for _, fk, sender, subj in new_ones:
                    self._seen_keys.add(fk)
                    self._new_seq += 1
                    ev = {"id": self._new_seq, "f": sender[:35], "s": subj[:95]}
                    # Trzymaj event 4 s, żeby ESP na pewno odebrało (ESP deduplikuje po id)
                    self._pending_new.append((now + 4.0, ev))
        else:
            self._last_items = []
            self._baseline_done = True

        # Usuń wygasłe eventy z bufora wysyłki
        self._pending_new = [(exp, ev) for exp, ev in self._pending_new if exp > now]
        return total

    def get_unread_items(self) -> list[dict[str, str]]:
        return list(self._last_items)

    def get_new_mails(self) -> list[dict[str, Any]]:
        now = time.monotonic()
        self._pending_new = [(exp, ev) for exp, ev in self._pending_new if exp > now]
        return [ev for _, ev in self._pending_new[:4]]


def main() -> int:
    ap = argparse.ArgumentParser(description="Diagnostyka Thunderbird + NTFNTF")
    ap.add_argument("--profile", help="Ścieżka do profilu Thunderbirda (puste = auto)")
    ap.add_argument("--debug", action="store_true", help="Wypisz szczegóły odczytu IndexedDB/Snappy")
    args = ap.parse_args()

    mon = ThunderbirdNtfntfMonitor(args.profile, debug=args.debug)
    if not mon.profile:
        print("Nie znaleziono profilu Thunderbirda. Podaj ręcznie przez --profile.")
        return 1
    print(f"Profil Thunderbirda: {mon.profile}")
    if not mon.ntfntf_found:
        print(f"Nie znaleziono ustawień dodatku NTFNTF ({NTFNTF_EXT_ID}) w IndexedDB profilu.")
        print("Upewnij się, że dodatek NTFNTF jest zainstalowany i otworzyłeś jego ustawienia przynajmniej raz.")
        return 1

    print(f"NTFNTF globalnie włączony: {mon._global_enabled}")
    rows = mon.unread_breakdown()
    total = 0
    for acc_id, fpath, cnt in rows:
        total += cnt
        print(f"  [{acc_id}] {fpath:<32} -> {cnt} nieprzeczyt.")
    print(f"RAZEM nieprzeczytanych (wg NTFNTF): {total}")
    if total > 0:
        mon.get_unread_count()
        items = mon.get_unread_items()
        if items:
            print("Najnowsze nieprzeczytane:")
            for it in items:
                print(f"  - {it['f']}: {it['s']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
