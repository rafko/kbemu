#!/usr/bin/env python3
"""
KB-Emu PC Monitor Agent
-----------------------
Zbiera telemetrię z LibreHardwareMonitor (HTTP JSON) + psutil (Windows, WSL, Linux)
i wysyła ją co 1 s do ESP32-S3-GEEK przez USB COM (domyślnie) lub HTTP POST.

Uruchomienie:
  pip install -r requirements.txt
  python kbemu_monitor.py                        # auto-wykrywa port COM i LHM
  python kbemu_monitor.py --port COM5            # konkretny port COM / /dev/ttyACM0
  python kbemu_monitor.py --http http://192.168.1.42 --user admin --password haslo
"""

from __future__ import annotations

import argparse
import base64
import datetime
import json
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from typing import Any

import psutil

try:
    from thunderbird_ntfntf import ThunderbirdNtfntfMonitor
except ImportError:
    ThunderbirdNtfntfMonitor = None

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    serial = None  # wymagane tylko dla trybu USB COM


KNOWN_VID_PIDS = {
    (0x3434, 0x0933),  # Keychron V3 Max (domyślny VID/PID z include/config.h)
    (0x258A, 0x1006),  # starszy domyślny VID/PID klawiatury
    (0x046D, 0xC08B),  # alternatywny VID/PID myszy
    (0x303A, 0x1001),  # ESP32-S3 dev / TinyUSB
}

DAYS_PL = ["Pn", "Wt", "Sr", "Cz", "Pt", "Sb", "Nd"]
NUM_RE = re.compile(r"(-?\d+(?:[.,]\d+)?)")


def parse_float(val: Any) -> float | None:
    if isinstance(val, (int, float)):
        return float(val)
    if not isinstance(val, str):
        return None
    m = NUM_RE.search(val)
    if not m:
        return None
    try:
        return float(m.group(1).replace(",", "."))
    except ValueError:
        return None


def detect_lhm_urls(explicit_url: str | None) -> list[str]:
    if explicit_url:
        return [explicit_url]
    urls = ["http://127.0.0.1:8085/data.json"]
    # W WSL LibreHardwareMonitor działa po stronie Windowsa – sprawdź też bramę/nameserver
    if "microsoft" in platform.release().lower():
        try:
            with open("/etc/resolv.conf", "r", encoding="utf-8") as f:
                for line in f:
                    if line.startswith("nameserver"):
                        ip = line.split()[1].strip()
                        u = f"http://{ip}:8085/data.json"
                        if u not in urls:
                            urls.append(u)
        except OSError:
            pass
    return urls


def fetch_json(url: str, timeout: float = 0.6) -> dict[str, Any] | None:
    try:
        req = urllib.request.Request(url, headers={"Accept": "application/json"})
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return json.loads(resp.read().decode("utf-8", errors="ignore"))
    except Exception:
        return None


def parse_lhm(tree: dict[str, Any], gpu_match: str = "", debug: bool = False) -> dict[str, Any]:
    """Wyciąga najważniejsze sensory z drzewa JSON LibreHardwareMonitor."""
    out: dict[str, Any] = {}
    cpu_clocks: list[float] = []
    fans: list[float] = []
    ssd_temps: list[float] = []
    gpus: dict[str, dict[str, Any]] = {}  # nazwa_karty -> zebrane metryki

    def walk(node: dict[str, Any], hw_kind: str = "", hw_name: str = "", group: str = "") -> None:
        text = str(node.get("Text") or "")
        nid = str(node.get("SensorId") or node.get("id") or "").lower()
        img = str(node.get("ImageURL") or "").lower()
        tl = text.lower()

        cur_hw = hw_kind
        cur_name = hw_name
        # Wykrywaj typ urządzenia po ikonie LHM (najpewniejsze) lub nazwie węzła sprzętowego
        if "nvidia" in img or "ati" in img or "gpu" in img:
            cur_hw = "gpu"
            cur_name = text
        elif "cpu" in img:
            cur_hw = "cpu"
            cur_name = text
        elif "hdd" in img:
            cur_hw = "disk"
            cur_name = text
        elif "mainboard" in img or "chip" in img:
            cur_hw = "mb"
            cur_name = text
        elif not cur_hw:
            if any(k in tl for k in ("geforce", "rtx", "gtx", "radeon", "arc ", "uhd graphics", "iris")):
                cur_hw = "gpu"
                cur_name = text
            elif any(k in tl for k in ("intel", "amd ryzen", "processor")):
                cur_hw = "cpu"
                cur_name = text
            elif "nvme" in tl or "ssd" in tl:
                cur_hw = "disk"
                cur_name = text

        cur_grp = group
        if tl in ("temperatures", "load", "powers", "clocks", "fans", "data", "small data"):
            cur_grp = tl

        val = parse_float(node.get("Value"))
        if val is not None and not node.get("Children"):
            # CPU
            if cur_hw == "cpu" or "/cpu/" in nid:
                if cur_grp == "load" and ("total" in tl):
                    out["cpu"] = int(round(val))
                elif cur_grp == "temperatures" and any(k in tl for k in ("package", "tctl", "tdie", "core max", "average")):
                    if "cpuT" not in out or "package" in tl or "tctl" in tl:
                        out["cpuT"] = int(round(val))
                elif cur_grp == "powers" and any(k in tl for k in ("package", "ppt", "cores")):
                    if "cpuW" not in out or "package" in tl:
                        out["cpuW"] = int(round(val))
                elif cur_grp == "clocks" and "core" in tl and val > 200:
                    cpu_clocks.append(val)

            # GPU (zbieraj osobno dla każdej karty, żeby iGPU nie nadpisywało dedykowanej GPU!)
            elif cur_hw == "gpu" or "/gpu" in nid:
                gname = cur_name or "GPU"
                g = gpus.setdefault(gname, {"_name": gname, "_nid": nid})
                if debug and cur_grp in ("load", "temperatures", "powers"):
                    print(f"[lhm-debug] GPU={gname!r} grp={cur_grp} text={text!r} val={node.get('Value')!r} id={nid}")
                if cur_grp == "load":
                    if tl == "gpu core":
                        g["gpu_core"] = int(round(val))
                    elif tl == "d3d 3d":
                        g["gpu_d3d"] = int(round(val))
                elif cur_grp == "temperatures" and ("gpu core" in tl or tl == "temperature"):
                    g["gpuT"] = int(round(val))
                elif cur_grp == "powers" and ("gpu" in tl or "package" in tl or "board" in tl):
                    g["gpuW"] = int(round(val))
                elif "memory used" in tl and "d3d" not in tl:
                    g["vram"] = int(round(val * 1024 if "gb" in str(node.get("Value", "")).lower() else val))
                elif "memory total" in tl and "d3d" not in tl:
                    g["vramT"] = int(round(val * 1024 if "gb" in str(node.get("Value", "")).lower() else val))
                elif cur_grp == "fans" and val > 0:
                    fans.append(val)

            # Dysk / NVMe (pomiń progi Warning/Critical Temperature, które mają np. 84-89°C)
            elif cur_hw == "disk" or "/nvme/" in nid or "/hdd/" in nid:
                if (
                    cur_grp == "temperatures"
                    and 5 <= val <= 110
                    and not any(k in tl for k in ("warning", "critical", "limit", "threshold"))
                ):
                    ssd_temps.append(val)

            # Wentylatory (płyta główna / kontroler)
            if cur_grp == "fans" and 100 <= val <= 9000:
                fans.append(val)

        for child in node.get("Children") or []:
            if isinstance(child, dict):
                walk(child, cur_hw, cur_name, cur_grp)

    walk(tree)

    # Wybierz najlepszą kartę GPU: dopasowanie --gpu-match, inaczej dedykowana przed integrą
    if gpus:
        def gpu_score(g: dict[str, Any]) -> tuple[int, int, int]:
            nl = g["_name"].lower()
            nid_l = g["_nid"].lower()
            matched = 1 if (gpu_match and gpu_match.lower() in nl) else 0
            is_igpu = any(k in nl or k in nid_l for k in ("integrated", "uhd", "iris", "radeon(tm) graphics", "vega"))
            has_vram = 1 if g.get("vramT", 0) >= 2048 else 0
            return (matched, 0 if is_igpu else 1, has_vram)

        best = max(gpus.values(), key=gpu_score)
        if debug:
            print(f"[lhm-debug] Wybrana GPU: {best['_name']!r} z {list(gpus.keys())}")
        if "gpu_core" in best:
            out["gpu"] = best["gpu_core"]
        elif "gpu_d3d" in best:
            out["gpu"] = best["gpu_d3d"]
        for k in ("gpuT", "gpuW", "vram", "vramT"):
            if k in best:
                out[k] = best[k]

    if cpu_clocks:
        out["cpuClk"] = int(round(max(cpu_clocks)))
    if fans:
        out["fan"] = int(round(max(fans)))
    if ssd_temps:
        out["diskT"] = int(round(max(ssd_temps)))
    return out


class TelemetryCollector:
    def __init__(
        self,
        lhm_url: str | None,
        disk_path: str,
        custom_msg: str,
        tb_profile: str | None = None,
        enable_tb: bool = True,
        gpu_match: str = "",
        lhm_debug: bool = False,
    ) -> None:
        self.lhm_urls = detect_lhm_urls(lhm_url)
        self.active_lhm_url: str | None = None
        self.disk_path = disk_path
        self.custom_msg = custom_msg
        self.gpu_match = gpu_match
        self.lhm_debug = lhm_debug
        self.host = socket.gethostname()[:20]
        self._last_net = psutil.net_io_counters()
        self._last_net_t = time.monotonic()
        self._last_media = ""
        self._last_media_t = 0.0
        self.tb: Any = None
        if enable_tb and ThunderbirdNtfntfMonitor is not None:
            self.tb = ThunderbirdNtfntfMonitor(tb_profile)
            if self.tb.profile and self.tb.ntfntf_found:
                print(f"[Thunderbird/NTFNTF] Wykryto profil: {self.tb.profile} ({len(self.tb._watched_msf)} folderów)")
            elif self.tb.profile:
                print(f"[Thunderbird] Profil {self.tb.profile} znaleziony, ale brak ustawień NTFNTF")
        psutil.cpu_percent(interval=None)  # rozgrzewka

    def _poll_lhm(self) -> dict[str, Any]:
        if self.active_lhm_url:
            data = fetch_json(self.active_lhm_url)
            if data:
                return parse_lhm(data, gpu_match=self.gpu_match, debug=self.lhm_debug)
            self.active_lhm_url = None

        for url in self.lhm_urls:
            data = fetch_json(url, timeout=0.4)
            if data:
                self.active_lhm_url = url
                print(f"[LHM] Połączono z {url}")
                return parse_lhm(data, gpu_match=self.gpu_match, debug=self.lhm_debug)
        return {}

    def _poll_linux_temps(self, payload: dict[str, Any]) -> None:
        if not hasattr(psutil, "sensors_temperatures"):
            return
        try:
            temps = psutil.sensors_temperatures() or {}
        except Exception:
            return
        for key in ("coretemp", "k10temp", "zenpower", "cpu_thermal", "acpitz"):
            if key in temps and temps[key] and "cpuT" not in payload:
                payload["cpuT"] = int(round(temps[key][0].current))
                break
        for key in ("nvme", "drivetemp"):
            if key in temps and temps[key] and "diskT" not in payload:
                payload["diskT"] = int(round(temps[key][0].current))
                break

    def _poll_media(self) -> str:
        now = time.monotonic()
        if now - self._last_media_t < 3.0:
            return self._last_media
        self._last_media_t = now
        if shutil.which("playerctl"):
            try:
                res = subprocess.run(
                    ["playerctl", "metadata", "--format", "{{artist}} - {{title}}"],
                    capture_output=True,
                    text=True,
                    timeout=0.5,
                )
                txt = res.stdout.strip()
                if res.returncode == 0 and txt and txt != "-":
                    self._last_media = txt[:60]
                    return self._last_media
            except Exception:
                pass
        self._last_media = ""
        return ""

    def collect(self) -> dict[str, Any]:
        now_dt = datetime.datetime.now()
        payload: dict[str, Any] = {
            "host": self.host,
            "time": now_dt.strftime("%H:%M:%S"),
            "date": f"{DAYS_PL[now_dt.weekday()]} {now_dt.strftime('%d.%m')}",
        }

        # 1. LibreHardwareMonitor (jeśli działa)
        payload.update(self._poll_lhm())

        # 2. psutil – uzupełnia brakujące pola i dostarcza RAM / Sieć / Dysk / Baterię
        if "cpu" not in payload:
            payload["cpu"] = int(round(psutil.cpu_percent(interval=None)))
        if "cpuClk" not in payload:
            freq = psutil.cpu_freq()
            if freq and freq.current:
                payload["cpuClk"] = int(round(freq.current))

        vm = psutil.virtual_memory()
        payload["ram"] = int(round(vm.percent))
        payload["ramU"] = round(vm.used / (1024**3), 1)
        payload["ramT"] = round(vm.total / (1024**3), 1)

        net = psutil.net_io_counters()
        now_t = time.monotonic()
        dt = max(0.1, now_t - self._last_net_t)
        payload["netD"] = round(max(0, net.bytes_recv - self._last_net.bytes_recv) / dt / (1024**2), 2)
        payload["netU"] = round(max(0, net.bytes_sent - self._last_net.bytes_sent) / dt / (1024**2), 2)
        self._last_net = net
        self._last_net_t = now_t

        try:
            du = psutil.disk_usage(self.disk_path)
            payload["disk"] = int(round(du.percent))
            payload["diskF"] = int(du.free // (1024**3))
        except OSError:
            pass

        if hasattr(psutil, "sensors_battery"):
            bat = psutil.sensors_battery()
            if bat is not None:
                payload["bat"] = int(round(bat.percent))
                payload["chg"] = bool(bat.power_plugged)

        self._poll_linux_temps(payload)

        media = self._poll_media()
        if media:
            payload["media"] = media
        if self.custom_msg:
            payload["msg"] = self.custom_msg
        if self.tb is not None:
            mail_cnt = self.tb.get_unread_count()
            if mail_cnt is not None:
                payload["mail"] = mail_cnt
                payload["mails"] = self.tb.get_unread_items()
                new_mails = self.tb.get_new_mails()
                if new_mails:
                    payload["newMails"] = new_mails

        return payload


def find_kbemu_port() -> str | None:
    if serial is None:
        return None
    ports = list(serial.tools.list_ports.comports())
    # Najpierw dopasowanie po znanym VID/PID lub nazwie produktu
    for p in ports:
        if (p.vid, p.pid) in KNOWN_VID_PIDS or "Keychron V3 Max" in (p.description or "") or "Keychron V3 Max" in (p.product or "") or "KB-Emu" in (p.description or "") or "KB-Emu" in (p.product or ""):
            return p.device
    # Awaryjnie: ping PING -> {"kbemu":"monitor",...}
    for p in ports:
        try:
            with serial.Serial(p.device, 115200, timeout=0.35, write_timeout=0.35) as ser:
                ser.reset_input_buffer()
                ser.write(b"PING\n")
                line = ser.readline().decode("utf-8", errors="ignore").strip()
                if '"kbemu"' in line:
                    return p.device
        except Exception:
            continue
    return None


def send_http(url: str, payload: dict[str, Any], user: str, password: str) -> None:
    endpoint = url.rstrip("/") + "/api/monitor"
    data = json.dumps(payload, separators=(",", ":")).encode("utf-8")
    headers = {
        "Content-Type": "application/json",
        "X-KBEmu": "1",
    }
    if user or password:
        token = base64.b64encode(f"{user}:{password}".encode("utf-8")).decode("ascii")
        headers["Authorization"] = f"Basic {token}"
    req = urllib.request.Request(endpoint, data=data, headers=headers, method="POST")
    with urllib.request.urlopen(req, timeout=2.0) as resp:
        resp.read()


def main() -> int:
    default_disk = "C:\\" if os.name == "nt" else "/"
    ap = argparse.ArgumentParser(description="KB-Emu PC Monitor Agent (LHM + psutil -> USB COM / HTTP)")
    ap.add_argument("--port", help="Port szeregowy (np. COM5 lub /dev/ttyACM0); puste = auto")
    ap.add_argument("--http", help="Adres ESP32 dla trybu WiFi POST (np. http://192.168.1.42)")
    ap.add_argument("--user", default="admin", help="Login Basic Auth dla trybu --http")
    ap.add_argument("--password", default="", help="Hasło Basic Auth dla trybu --http")
    ap.add_argument("--lhm", help="URL JSON LibreHardwareMonitor (domyślnie auto localhost:8085/data.json)")
    ap.add_argument("--disk", default=default_disk, help=f"Ścieżka dysku (domyślnie {default_disk})")
    ap.add_argument("--interval", type=float, default=1.0, help="Interwał wysyłania w sekundach (domyślnie 1.0)")
    ap.add_argument("--msg", default="", help="Własny komunikat na karcie Zegar & Media")
    ap.add_argument("--tb-profile", help="Ścieżka profilu Thunderbirda dla NTFNTF (puste = auto)")
    ap.add_argument("--no-tb", action="store_true", help="Wyłącz sprawdzanie poczty Thunderbird/NTFNTF")
    ap.add_argument("--gpu-match", default="", help="Fragment nazwy karty GPU z LHM (np. RTX, Radeon)")
    ap.add_argument("--lhm-debug", action="store_true", help="Wypisz wszystkie sensory GPU wykryte w LHM")
    ap.add_argument("--dry-run", action="store_true", help="Tylko wypisuj JSON w konsoli (bez wysyłania)")
    args = ap.parse_args()

    collector = TelemetryCollector(
        args.lhm,
        args.disk,
        args.msg,
        args.tb_profile,
        enable_tb=not args.no_tb,
        gpu_match=args.gpu_match,
        lhm_debug=args.lhm_debug,
    )
    ser = None

    print("[KB-Emu Monitor] Start – Ctrl+C aby zatrzymać.")
    try:
        while True:
            t0 = time.monotonic()
            payload = collector.collect()
            line = json.dumps(payload, separators=(",", ":"))

            if args.dry_run:
                print(line)
            elif args.http:
                try:
                    send_http(args.http, payload, args.user, args.password)
                except Exception as e:
                    print(f"[HTTP] Błąd wysyłania: {e}")
            else:
                if serial is None:
                    print("Brak biblioteki pyserial! Zainstaluj: pip install pyserial")
                    return 1
                if ser is None:
                    port = args.port or find_kbemu_port()
                    if not port:
                        print("[USB] Szukam KB-Emu na portach COM...")
                        time.sleep(2.0)
                        continue
                    try:
                        ser = serial.Serial(port, 115200, timeout=0.2, write_timeout=0.5)
                        print(f"[USB] Połączono z {port}")
                    except Exception as e:
                        print(f"[USB] Nie można otworzyć {port}: {e}")
                        time.sleep(2.0)
                        continue
                try:
                    ser.write((line + "\n").encode("utf-8"))
                except Exception as e:
                    print(f"[USB] Rozłączono ({e}) – ponowne łączenie...")
                    try:
                        ser.close()
                    except Exception:
                        pass
                    ser = None

            elapsed = time.monotonic() - t0
            time.sleep(max(0.1, args.interval - elapsed))
    except KeyboardInterrupt:
        print("\nZatrzymano.")
    finally:
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
