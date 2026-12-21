#!/usr/bin/env python3
"""
Pocket Crayon Aquarium — USB PC Desktop Companion (v28.3)
Zero extra dependencies beyond Python stdlib + pyserial (optional Pillow for PNG/GIF capture).

What it does when your aquarium sits on your desk plugged into PC USB:
  1. --sync   : Syncs PC exact local date/time + live outdoor weather & daily high/low forecast
                over USB (zero phone hotspot needed!).
  2. --status : Queries live board telemetry over USB (FW, FPS, CPU MHz, LiPo V/%, USB/Eco,
                brightness, volume, temperature, companion days, heap/PSRAM).
  3. --shot   : Captures a lossless 320x240 live hardware framebuffer screenshot over USB!
  4. --gif    : Records a multi-frame lossless animated GIF directly from the live hardware!
  5. --notify : Summons your favorite Messenger Fish to swim right up to the front glass,
                knock with ripples & chime, and display a gentle reminder tag.
  6. --run    : Wraps ANY shell command (e.g. build, training, download); forwards live terminal
                output & exit code, and notifies the aquarium fish as soon as the job finishes!
  7. --daemon : Hotplug-aware background companion — automatically syncs immediately whenever the
                aquarium is plugged into USB and refreshes clock & weather every hour.
  8. --install-autostart / --uninstall-autostart :
                Installs/removes a lightweight Linux systemd --user service so your desk
                aquarium stays silently synced whenever plugged in.

Examples:
  /usr/bin/python3 tools/pc_companion.py --status
  /usr/bin/python3 tools/pc_companion.py --shot tank.png
  /usr/bin/python3 tools/pc_companion.py --gif aquarium.gif --frames 20
  /usr/bin/python3 tools/pc_companion.py --sync
  /usr/bin/python3 tools/pc_companion.py --notify "BUILD OK"
  /usr/bin/python3 tools/pc_companion.py --run "./build.sh"
  /usr/bin/python3 tools/pc_companion.py --daemon --interval 3600
  /usr/bin/python3 tools/pc_companion.py --install-autostart
"""

import argparse
import datetime
import glob
import json
import os
import struct
import subprocess
import sys
import time
import urllib.request

try:
    import serial
except ImportError:
    serial = None


SERVICE_NAME = "aquarium-companion.service"


def find_port(explicit_port=None):
    if explicit_port:
        return explicit_port if os.path.exists(explicit_port) else None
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
    if serial is None:
        raise RuntimeError("pyserial not found. Try running with /usr/bin/python3.")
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
    print(f"[pc_companion] synced {now.strftime('%Y-%m-%d %H:%M')} -> {port_path}", flush=True)
    if wx:
        print(f"[pc_companion] weather: {wx['temp']}C (kind={wx['kind']}) range={wx['min']}~{wx['max']}C rain={wx['rain']}%", flush=True)
    for r in replies:
        if any(k in r for k in ("rtc ", "weather ", "forecast ", "pc_messenger")):
            print("  <-", r, flush=True)


AMB_NAMES = ["Off", "OceanFlow", "RainNight", "MusicBox", "CrystalBowl", "Jukebox"]


def parse_status_line(line):
    marker = "aquarium status "
    idx = line.find(marker)
    if idx < 0:
        return None
    try:
        return json.loads(line[idx + len(marker):].strip())
    except Exception:
        return None


def do_status(port_path, as_json=False):
    replies = send_commands(port_path, ["Q"])
    data = None
    for r in replies:
        parsed = parse_status_line(r)
        if parsed:
            data = parsed
            break
    if not data:
        print("Error: no status response received from aquarium.", file=sys.stderr)
        sys.exit(3)
    if as_json:
        print(json.dumps(data, ensure_ascii=False))
        return
    pwr_str = f"USB ({data.get('pct', -1)}%)" if data.get("usb") else f"Battery {data.get('pct', -1)}% ({data.get('vbat', 0):.2f}V)"
    if data.get("eco"):
        pwr_str += " [ECO]"
    amb_i = int(data.get("amb", 0))
    amb_str = AMB_NAMES[amb_i] if 0 <= amb_i < len(AMB_NAMES) else str(amb_i)
    snd_str = "Muted" if data.get("muted") else f"{data.get('vol', 0)}% ({amb_str})"
    temp_v = data.get("temp", -99)
    temp_str = f"{temp_v}C" if temp_v > -90 else "N/A"
    print(f"Pocket Crayon Aquarium {data.get('fw', '?')} ({port_path})")
    print(f"  Perf  : {data.get('fps', 0):.1f} FPS @ {data.get('cpu', 240)} MHz | Heap {data.get('heap', 0)//1024} KB | PSRAM {data.get('psram', 0)/1048576:.2f} MB")
    print(f"  Power : {pwr_str} | Brightness {data.get('bright', 0)}% | Audio {snd_str}")
    print(f"  Tank  : {data.get('fish', 0)} fish | Day {data.get('days', 1)} | {data.get('meals', 0)} meals | Outdoor {temp_str}")


def _capture_frame_rgb(ser):
    """Request one lossless RGB565 frame on an already-open serial handle and return (w, h, rgb_bytes)."""
    ser.reset_input_buffer()
    ser.write(b"P\n")
    ser.flush()
    w = h = 0
    t_head = time.monotonic()
    while time.monotonic() - t_head < 4.0:
        line = ser.readline().decode("ascii", "ignore").strip()
        if line.startswith("AQUA_SHOT "):
            parts = line.split()
            if len(parts) >= 3 and parts[1].isdigit() and parts[2].isdigit():
                w, h = int(parts[1]), int(parts[2])
                break
        elif line == "AQUA_SHOT_ERR":
            raise RuntimeError("Aquarium reported no active framebuffer available.")
    if w <= 0 or h <= 0 or w > 640 or h > 480:
        raise RuntimeError("Timed out waiting for AQUA_SHOT header from aquarium.")
    need = w * h * 2
    buf = bytearray()
    t_body = time.monotonic()
    while len(buf) < need and (time.monotonic() - t_body) < 8.0:
        chunk = ser.read(min(4096, need - len(buf)))
        if chunk:
            buf.extend(chunk)
    if len(buf) != need:
        raise RuntimeError(f"Incomplete framebuffer capture ({len(buf)}/{need} bytes).")
    # Drain trailing AQUA_SHOT_END line cleanly so consecutive captures stay synchronized
    ser.readline()
    pixels = struct.unpack(f"<{w * h}H", buf)
    rgb = bytearray(w * h * 3)
    j = 0
    for c in pixels:
        rgb[j] = ((c >> 11) & 31) * 255 // 31
        rgb[j + 1] = ((c >> 5) & 63) * 255 // 63
        rgb[j + 2] = (c & 31) * 255 // 31
        j += 3
    return w, h, bytes(rgb)


def do_screenshot(port_path, out_path):
    """Capture a lossless 320x240 RGB565 live framebuffer screenshot from the ESP32-S3 over USB."""
    if serial is None:
        raise RuntimeError("pyserial not found. Try running with /usr/bin/python3.")
    with serial.Serial(port_path, 115200, timeout=0.5) as ser:
        time.sleep(0.15)
        w, h, rgb = _capture_frame_rgb(ser)
    parent = os.path.dirname(os.path.abspath(out_path))
    if parent:
        os.makedirs(parent, exist_ok=True)
    saved_path = out_path
    if out_path.lower().endswith(".ppm"):
        with open(out_path, "wb") as f:
            f.write(f"P6\n{w} {h}\n255\n".encode("ascii"))
            f.write(rgb)
    else:
        try:
            from PIL import Image
            Image.frombytes("RGB", (w, h), rgb).save(out_path)
        except ImportError:
            saved_path = os.path.splitext(out_path)[0] + ".ppm"
            with open(saved_path, "wb") as f:
                f.write(f"P6\n{w} {h}\n255\n".encode("ascii"))
                f.write(rgb)
    print(f"[pc_companion] captured live {w}x{h} screenshot -> {saved_path}", flush=True)


def do_record_gif(port_path, out_path, num_frames=18, frame_ms=160):
    """Record a crisp multi-frame lossless animated GIF directly from the live ESP32-S3 framebuffer."""
    if serial is None:
        raise RuntimeError("pyserial not found. Try running with /usr/bin/python3.")
    try:
        from PIL import Image
    except ImportError:
        raise RuntimeError("Pillow (PIL) is required for --gif recording. Try running with /usr/bin/python3.")
    num_frames = max(2, min(60, int(num_frames)))
    frame_ms = max(40, min(1000, int(frame_ms)))
    frames = []
    t0 = time.monotonic()
    with serial.Serial(port_path, 115200, timeout=0.5) as ser:
        time.sleep(0.15)
        for idx in range(num_frames):
            w, h, rgb = _capture_frame_rgb(ser)
            im = Image.frombytes("RGB", (w, h), rgb).quantize(colors=256, method=Image.Quantize.MEDIANCUT)
            frames.append(im)
            if (idx + 1) % 6 == 0 or (idx + 1) == num_frames:
                print(f"[pc_companion] captured GIF frame {idx + 1}/{num_frames} ({time.monotonic() - t0:.1f}s)", flush=True)
    parent = os.path.dirname(os.path.abspath(out_path))
    if parent:
        os.makedirs(parent, exist_ok=True)
    frames[0].save(
        out_path,
        save_all=True,
        append_images=frames[1:],
        duration=frame_ms,
        loop=0,
        optimize=True,
    )
    kb = os.path.getsize(out_path) / 1024.0
    print(f"[pc_companion] saved {len(frames)}-frame live hardware GIF ({kb:.1f} KB, {frame_ms}ms/f) -> {out_path}", flush=True)


def do_notify(port_path, tag):
    clean = "".join(ch for ch in (tag or "") if 32 <= ord(ch) <= 126)[:15]
    replies = send_commands(port_path, [f"N{clean}"])
    print(f"[pc_companion] messenger fish summoned (tag='{clean}') -> {port_path}", flush=True)
    for r in replies:
        if "pc_messenger" in r:
            print("  <-", r, flush=True)


def format_duration_tag(elapsed_sec, ok, rc):
    sec = max(0, int(round(elapsed_sec)))
    if sec >= 3600:
        dur = f"{sec // 3600}h{(sec % 3600) // 60}m"
    elif sec >= 60:
        dur = f"{sec // 60}m{sec % 60:02d}s"
    else:
        dur = f"{sec}s"
    return f"DONE {dur}" if ok else f"ERR({rc}) {dur}"


def do_run_wrapper(cmd_str, explicit_port=None, custom_label=None):
    t0 = time.monotonic()
    rc = subprocess.call(cmd_str, shell=True)
    elapsed = time.monotonic() - t0
    tag = custom_label if custom_label else format_duration_tag(elapsed, rc == 0, rc)
    port = find_port(explicit_port)
    if port:
        try:
            do_notify(port, tag)
        except Exception as e:
            print(f"[pc_companion] aquarium notify skipped: {e}", file=sys.stderr)
    else:
        print(f"[pc_companion] command finished (rc={rc}, {elapsed:.1f}s); aquarium USB not connected.", file=sys.stderr)
    return rc


def service_path():
    cfg_dir = os.path.expanduser("~/.config/systemd/user")
    return os.path.join(cfg_dir, SERVICE_NAME)


def install_autostart(interval, no_weather=False):
    script_abs = os.path.abspath(__file__)
    py_exe = "/usr/bin/python3" if os.path.exists("/usr/bin/python3") else sys.executable
    extra = " --no-weather" if no_weather else ""
    unit = (
        "[Unit]\n"
        "Description=Pocket Crayon Aquarium USB Desktop Companion (Auto Clock & Weather Sync)\n"
        "After=network-online.target\n\n"
        "[Service]\n"
        "Type=simple\n"
        f"ExecStart={py_exe} {script_abs} --daemon --interval {max(300, int(interval))}{extra}\n"
        "Restart=on-failure\n"
        "RestartSec=15\n\n"
        "[Install]\n"
        "WantedBy=default.target\n"
    )
    path = service_path()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(unit)
    print(f"[pc_companion] wrote {path}")
    r1 = subprocess.run(["systemctl", "--user", "daemon-reload"], capture_output=True, text=True)
    r2 = subprocess.run(["systemctl", "--user", "enable", "--now", SERVICE_NAME], capture_output=True, text=True)
    if r1.returncode == 0 and r2.returncode == 0:
        print(f"[pc_companion] enabled & started systemd user service: {SERVICE_NAME}")
    else:
        print("[pc_companion] service file created; enable manually in desktop session with:")
        print(f"  systemctl --user daemon-reload && systemctl --user enable --now {SERVICE_NAME}")


def uninstall_autostart():
    subprocess.run(["systemctl", "--user", "disable", "--now", SERVICE_NAME], capture_output=True, text=True)
    path = service_path()
    if os.path.exists(path):
        os.remove(path)
        print(f"[pc_companion] removed {path}")
    else:
        print(f"[pc_companion] {path} not present")
    subprocess.run(["systemctl", "--user", "daemon-reload"], capture_output=True, text=True)


def run_daemon(explicit_port=None, interval=3600, no_weather=False):
    """Hotplug-aware daemon: syncs immediately upon USB plug-in and refreshes every `interval` seconds."""
    interval = max(60, int(interval))
    print(f"[pc_companion] hotplug daemon started (interval={interval}s). Ctrl-C to stop.", flush=True)
    last_port = None
    last_sync_at = 0.0
    while True:
        port = find_port(explicit_port)
        now_m = time.monotonic()
        if port:
            just_plugged = (port != last_port)
            due = (now_m - last_sync_at) >= float(interval)
            if just_plugged or due:
                if just_plugged:
                    time.sleep(1.2)  # Give ESP32-S3 a moment to finish USB enumeration / boot
                try:
                    do_sync(port, skip_weather=no_weather)
                    last_sync_at = time.monotonic()
                    last_port = port
                except Exception as e:
                    print(f"[pc_companion] sync retry in 15s: {e}", file=sys.stderr, flush=True)
                    time.sleep(15)
                    continue
        else:
            if last_port is not None:
                print("[pc_companion] aquarium USB unplugged; standing by for reconnect...", flush=True)
                last_port = None
        time.sleep(10)


def main():
    ap = argparse.ArgumentParser(description="Pocket Crayon Aquarium USB PC Companion (v28.3)")
    ap.add_argument("--port", help="Explicit serial device path (auto-detected if omitted)")
    ap.add_argument("--status", action="store_true", help="Query live hardware & ecosystem status over USB")
    ap.add_argument("--json", action="store_true", help="Output --status as raw JSON")
    ap.add_argument("--shot", metavar="OUT_PNG", help="Capture lossless 320x240 live hardware screenshot to PNG/PPM")
    ap.add_argument("--gif", metavar="OUT_GIF", help="Record a multi-frame lossless animated GIF from live hardware")
    ap.add_argument("--frames", type=int, default=18, help="Number of frames for --gif recording (default 18, max 60)")
    ap.add_argument("--gif-ms", type=int, default=160, help="Frame duration in ms for --gif playback (default 160)")
    ap.add_argument("--sync", action="store_true", help="Sync PC clock + outdoor weather & daily forecast once")
    ap.add_argument("--no-weather", action="store_true", help="Sync clock only (offline)")
    ap.add_argument("--notify", nargs="?", const="", help="Summon Messenger Fish with optional short ASCII tag")
    ap.add_argument("--run", help="Run a shell command and notify aquarium fish upon completion")
    ap.add_argument("--label", help="Custom ASCII tag for --run completion notice")
    ap.add_argument("--daemon", action="store_true", help="Hotplug-aware background sync daemon")
    ap.add_argument("--interval", type=int, default=3600, help="Daemon sync interval in seconds (default 3600)")
    ap.add_argument("--install-autostart", action="store_true", help="Install & enable systemd --user auto-sync service")
    ap.add_argument("--uninstall-autostart", action="store_true", help="Disable & remove systemd --user service")
    args = ap.parse_args()

    if args.install_autostart:
        install_autostart(args.interval, no_weather=args.no_weather)
        return
    if args.uninstall_autostart:
        uninstall_autostart()
        return
    if args.run:
        sys.exit(do_run_wrapper(args.run, explicit_port=args.port, custom_label=args.label))

    if not (args.status or args.shot or args.gif or args.sync or args.notify is not None or args.daemon):
        args.sync = True

    if args.daemon:
        run_daemon(explicit_port=args.port, interval=args.interval, no_weather=args.no_weather)
    else:
        port = find_port(args.port)
        if not port:
            print("Error: Aquarium USB serial port not found.", file=sys.stderr)
            sys.exit(2)
        if args.status:
            do_status(port, as_json=args.json)
        if args.shot:
            do_screenshot(port, args.shot)
        if args.gif:
            do_record_gif(port, args.gif, num_frames=args.frames, frame_ms=args.gif_ms)
        if args.sync:
            do_sync(port, skip_weather=args.no_weather)
        if args.notify is not None:
            do_notify(port, args.notify)


if __name__ == "__main__":
    main()
