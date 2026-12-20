#!/usr/bin/env python3
"""
Pocket Crayon Aquarium — USB PC Desktop Companion (v16.0)
Zero extra dependencies beyond Python stdlib + pyserial.

What it does when your aquarium sits on your desk plugged into PC USB:
  1. --sync   : Syncs PC exact local date/time + live outdoor weather & daily high/low forecast
                over USB (zero phone hotspot needed!).
  2. --notify : Summons your favorite Messenger Fish to swim right up to the front glass,
                knock with ripples & chime, and display a gentle reminder tag (e.g. after a
                long build/training run or before a meeting!).
  3. --daemon : Quietly stays in background and refreshes clock & weather every hour whenever
                the aquarium is plugged in.

Examples:
  /usr/bin/python3 tools/pc_companion.py --sync
  /usr/bin/python3 tools/pc_companion.py --notify "BUILD OK"
  /usr/bin/python3 tools/pc_companion.py --daemon --interval 3600
"""

import argparse
import datetime
import glob
import json
import sys
import time
import urllib.request

try:
    import serial
except ImportError:
    print("Error: pyserial not found. Try running with /usr/bin/python3.", file=sys.stderr)
    sys.exit(1)


def find_port(explicit_port=None):
    if explicit_port:
        return explicit_port
    candidates = sorted(glob.glob("/dev/serial/by-id/usb-Espressif_*"))
    if candidates:
        return candidates[0]
    for pat in ("/dev/ttyACM*", "/dev/ttyUSB*"):
        found = sorted(glob.glob(pat))
        if found:
            return found[0]
    return None


def wmo_to_kind(code, wind_kmh=0.0):
    if code in (71, 73, 75, 77, 85, 86):
        return 4  # Snow
    if code in (51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82, 95, 96, 99):
        return 3  # Rain
    if wind_kmh >= 24.0:
        return 5  # Windy
    if code in (0, 1):
        return 1  # Clear
    if code in (2, 3, 45, 48):
        return 2  # Cloudy
    return 0


def fetch_weather():
    """Fetch current temp/weather + today's min/max temp & rain probability via IP geolocation + Open-Meteo."""
    try:
        with urllib.request.urlopen("http://ip-api.com/json/?fields=status,lat,lon", timeout=4) as r:
            geo = json.loads(r.read().decode("utf-8"))
        lat, lon = float(geo["lat"]), float(geo["lon"])
    except Exception:
        try:
            with urllib.request.urlopen("http://ipwho.is/", timeout=4) as r:
                geo = json.loads(r.read().decode("utf-8"))
            lat, lon = float(geo["latitude"]), float(geo["longitude"])
        except Exception:
            return None
    url = (
        f"http://api.open-meteo.com/v1/forecast?latitude={lat:.3f}&longitude={lon:.3f}"
        "&current=temperature_2m,weather_code,wind_speed_10m"
        "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
        "&forecast_days=1&timezone=auto"
    )
    try:
        with urllib.request.urlopen(url, timeout=5) as r:
            data = json.loads(r.read().decode("utf-8"))
        cur = data.get("current", {})
        dly = data.get("daily", {})
        temp = int(round(float(cur["temperature_2m"])))
        wmo = int(round(float(cur.get("weather_code", 0))))
        wind = float(cur.get("wind_speed_10m", 0.0))
        kind = wmo_to_kind(wmo, wind)
        t_min = int(round(float(dly["temperature_2m_min"][0]))) if dly.get("temperature_2m_min") else None
        t_max = int(round(float(dly["temperature_2m_max"][0]))) if dly.get("temperature_2m_max") else None
        rain_p = int(round(float(dly["precipitation_probability_max"][0]))) if dly.get("precipitation_probability_max") else -1
        return {"temp": temp, "kind": kind, "min": t_min, "max": t_max, "rain": rain_p}
    except Exception:
        return None


def send_commands(port_path, lines):
    with serial.Serial(port_path, 115200, timeout=0.35) as ser:
        time.sleep(0.15)
        ser.reset_input_buffer()
        replies = []
        for cmd in lines:
            ser.write((cmd.strip() + "\n").encode("ascii", "ignore"))
            ser.flush()
            time.sleep(0.25)
            while ser.in_waiting:
                ln = ser.readline().decode("utf-8", "replace").strip()
                if ln:
                    replies.append(ln)
        return replies


def do_sync(port_path, skip_weather=False):
    now = datetime.datetime.now()
    cmds = [now.strftime("T%Y-%m-%d %H:%M")]
    wx = None if skip_weather else fetch_weather()
    if wx:
        cmds.append(f"E{wx['temp']},{wx['kind']}")
        if wx["min"] is not None and wx["max"] is not None:
            cmds.append(f"F{wx['min']},{wx['max']},{wx['rain']}")
    replies = send_commands(port_path, cmds)
    print(f"[pc_companion] synced {now.strftime('%Y-%m-%d %H:%M')} -> {port_path}")
    if wx:
        print(f"[pc_companion] weather: {wx['temp']}C (kind={wx['kind']}) range={wx['min']}~{wx['max']}C rain={wx['rain']}%")
    for r in replies:
        if any(k in r for k in ("rtc ", "weather ", "forecast ", "pc_messenger")):
            print("  <-", r)


def do_notify(port_path, tag):
    clean = "".join(ch for ch in (tag or "") if 32 <= ord(ch) <= 126)[:15]
    replies = send_commands(port_path, [f"N{clean}"])
    print(f"[pc_companion] messenger fish summoned (tag='{clean}') -> {port_path}")
    for r in replies:
        if "pc_messenger" in r:
            print("  <-", r)


def main():
    ap = argparse.ArgumentParser(description="Pocket Crayon Aquarium USB PC Companion")
    ap.add_argument("--port", help="Explicit serial device path (auto-detected if omitted)")
    ap.add_argument("--sync", action="store_true", help="Sync PC clock + outdoor weather & daily forecast once")
    ap.add_argument("--no-weather", action="store_true", help="Sync clock only (offline)")
    ap.add_argument("--notify", nargs="?", const="", help="Summon Messenger Fish with optional short ASCII tag")
    ap.add_argument("--daemon", action="store_true", help="Keep syncing clock & weather periodically")
    ap.add_argument("--interval", type=int, default=3600, help="Daemon sync interval in seconds (default 3600)")
    args = ap.parse_args()

    if not (args.sync or args.notify is not None or args.daemon):
        args.sync = True

    if args.daemon:
        print(f"[pc_companion] daemon started (interval={args.interval}s). Ctrl-C to stop.")
        while True:
            port = find_port(args.port)
            if port:
                try:
                    do_sync(port, skip_weather=args.no_weather)
                except Exception as e:
                    print(f"[pc_companion] sync retry later: {e}", file=sys.stderr)
            else:
                print("[pc_companion] waiting for aquarium USB device...")
            time.sleep(max(60, args.interval))
    else:
        port = find_port(args.port)
        if not port:
            print("Error: Aquarium USB serial port not found.", file=sys.stderr)
            sys.exit(2)
        if args.sync:
            do_sync(port, skip_weather=args.no_weather)
        if args.notify is not None:
            do_notify(port, args.notify)


if __name__ == "__main__":
    main()
