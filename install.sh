#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# LunaTouch installer. Run it on the printer, as the user that runs HelixScreen (not root).
#   ./install.sh                 interface + screensaver
#   ./install.sh --ui            interface only
#   ./install.sh --screensaver   screensaver only
#   ./install.sh --uninstall     put everything back
# Options: --force  accept a HelixScreen version other than the tested one
# Paths can be overridden with HELIX_DIR, HELIX_CONFIG and MOONRAKER.
set -euo pipefail
TESTED=v1.1.5
HERE=$(cd "$(dirname "$0")" && pwd)
MOONRAKER=${MOONRAKER:-localhost:7125}
HELIX_CONFIG=${HELIX_CONFIG:-$HOME/printer_data/config/helixscreen}
SETTINGS=$HELIX_CONFIG/settings.json
BACKUP=$HOME/lunatouch-backup
SHARE=/usr/local/share/lunatouch
UNIT=/etc/systemd/system/lunatouch-saver.service
UI=1 SAVER=1 FORCE=0 UNINSTALL=0
for a in "$@"; do case $a in
  --ui) SAVER=0 ;; --screensaver) UI=0 ;; --force) FORCE=1 ;; --uninstall) UNINSTALL=1 ;;
  *) sed -n '3,10p' "$0"; exit 1 ;; esac; done
die() { echo "ERROR: $*" >&2; exit 1; }
[ "$UI$SAVER" != 00 ] || die "use --ui or --screensaver, not both (no option installs both)"
[ "$(id -u)" != 0 ] || die "run this as your normal user, not as root"
if [ -z "${HELIX_DIR:-}" ]; then for d in "$HOME/helixscreen" /opt/helixscreen; do [ -d "$d/ui_xml" ] && HELIX_DIR=$d && break; done; fi
[ -n "${HELIX_DIR:-}" ] && [ -d "$HELIX_DIR/ui_xml" ] || die "HelixScreen not found: set HELIX_DIR"
[ -f "$SETTINGS" ] || die "$SETTINGS not found: set HELIX_CONFIG"

# Restarting the screen during a print is not worth the risk: refuse unless Klipper says it is idle.
idle() {
  local s; s=$(curl -fsS -m 5 "http://$MOONRAKER/printer/objects/query?print_stats=state") || return 1
  ! grep -qE '"state": *"(printing|paused)"' <<<"$s"
}
idle || die "a print is running, or Moonraker does not answer. Nothing was changed."

if [ $UNINSTALL = 1 ]; then
  [ -f "$BACKUP/settings.json" ] || die "$BACKUP not found: nothing to restore"
  if [ -f $UNIT ]; then sudo systemctl disable --now lunatouch-saver || true; sudo rm -f $UNIT /usr/local/bin/lunatouch-saver; sudo rm -rf $SHARE /var/lib/lunatouch; sudo systemctl daemon-reload; fi
  idle || die "a print has just started: run this again when it ends"
  sudo systemctl stop helixscreen
  if [ -d "$BACKUP/ui_xml" ]; then
    # remove the files that LunaTouch added, then put the original ones back
    while read -r f; do rm -f "$HELIX_DIR/ui_xml/$f"; rmdir "$HELIX_DIR/ui_xml/$(dirname "$f")" 2>/dev/null || true; done < "$BACKUP/added.txt"
    cp -a "$BACKUP/ui_xml/." "$HELIX_DIR/ui_xml/"; rm -f "$HELIX_CONFIG/themes/lunatouch.json"
  fi
  # only our own keys go back: anything else changed in the meantime stays
  python3 - "$SETTINGS" "$BACKUP/settings.json" <<'P' || echo "WARNING: settings.json not restored, the original is $BACKUP/settings.json"
import json, os, sys
now, old = (json.load(open(p, encoding="utf-8")) for p in sys.argv[1:3])
def back(cur, was, key):
    if key in was: cur[key] = was[key]
    else: cur.pop(key, None)
if now.get("display", {}).get("theme") == "lunatouch": back(now["display"], old.get("display", {}), "theme")
for k in ("screensaver_type", "dim_sec"): back(now.setdefault("display", {}), old.get("display", {}), k)
for pid, pr in now.get("printers", {}).items():
    was = old.get("printers", {}).get(pid)
    if isinstance(pr, dict) and isinstance(was, dict): back(pr.setdefault("panel_widgets", {}), was.get("panel_widgets", {}), "home")
json.dump(now, open(sys.argv[1] + ".new", "w", encoding="utf-8"), indent=2, ensure_ascii=False)
os.replace(sys.argv[1] + ".new", sys.argv[1])
P
  sudo systemctl start helixscreen
  mv "$BACKUP" "$BACKUP-$(date +%Y%m%d-%H%M%S)"
  echo "LunaTouch removed, HelixScreen is as before."; exit 0
fi

VER=$(grep -o '"version": *"[^"]*"' "$HELIX_DIR/release_info.json" 2>/dev/null | cut -d'"' -f4 || true)
if [ $UI = 1 ] && [ "$VER" != "$TESTED" ] && [ $FORCE = 0 ]; then
  die "HelixScreen ${VER:-unknown} found, the interface was tested on $TESTED only. Use --screensaver, or --force if you know what you are doing."; fi
mkdir -p "$BACKUP"
[ -f "$BACKUP/settings.json" ] || cp -a "$SETTINGS" "$BACKUP/settings.json"

if [ $SAVER = 1 ]; then
  command -v gcc >/dev/null || die "gcc is missing: sudo apt install build-essential"
  [ -e /dev/dri/card0 ] || die "/dev/dri/card0 not found: the screensaver needs a DRM display (HDMI or DSI)"
  T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
  echo "Building the screensaver..."
  nice -n 19 gcc -O2 -ftree-vectorize -ffast-math -o "$T/saver" "$HERE/screensaver/lunatouch-saver.c" -lm
  LUNATOUCH_MAPS="$HERE/screensaver/maps.bin" "$T/saver" --photo 2 "$T/test.ppm" >/dev/null || die "the screensaver test image failed"
fi

if [ $UI = 1 ]; then
  echo "Installing the interface..."
  if [ ! -d "$BACKUP/ui_xml" ]; then
    mkdir "$BACKUP/ui_xml.part"; : > "$BACKUP/added.txt"
    (cd "$HERE/ui/ui_xml" && find . -type f) | while read -r f; do f=${f#./}
      if [ -f "$HELIX_DIR/ui_xml/$f" ]; then mkdir -p "$BACKUP/ui_xml.part/$(dirname "$f")"; cp -a "$HELIX_DIR/ui_xml/$f" "$BACKUP/ui_xml.part/$f"; else echo "$f" >> "$BACKUP/added.txt"; fi; done
    mv "$BACKUP/ui_xml.part" "$BACKUP/ui_xml"
  fi
  mkdir -p "$HELIX_CONFIG/themes"; cp -r "$HERE/ui/ui_xml/." "$HELIX_DIR/ui_xml/"; cp "$HERE/ui/themes/lunatouch.json" "$HELIX_CONFIG/themes/"
fi

if [ $SAVER = 1 ]; then
  if systemctl is-active -q lunatouch-saver 2>/dev/null; then sudo systemctl stop lunatouch-saver; fi
  sudo install -D -m 755 "$T/saver" /usr/local/bin/lunatouch-saver
  sudo install -D -m 644 "$HERE/screensaver/maps.bin" $SHARE/maps.bin; sudo mkdir -p /var/lib/lunatouch
  sed "s#@SETTINGS@#$SETTINGS#" "$HERE/screensaver/lunatouch-saver.service" | sudo tee $UNIT >/dev/null
  sudo systemctl daemon-reload; sudo systemctl enable lunatouch-saver >/dev/null 2>&1
fi

# HelixScreen writes its settings when it stops: change them while it is stopped.
idle || die "a print has just started: run the installer again when it ends"
sudo systemctl stop helixscreen
UI=$UI SAVER=$SAVER HOME_JSON="$HERE/ui/home.json" python3 - "$SETTINGS" <<'P' || { sudo systemctl start helixscreen; die "could not update settings.json (unchanged)"; }
import json, os, sys
p = sys.argv[1]
s = json.load(open(p, encoding="utf-8"))
disp = s.setdefault("display", {})
if os.environ["UI"] == "1":
    disp["theme"] = "lunatouch"
    printers = s.get("printers", {})
    pid = s.get("active_printer_id", "default")
    if isinstance(printers.get(pid), dict):
        printers[pid].setdefault("panel_widgets", {})["home"] = json.load(open(os.environ["HOME_JSON"]))
if os.environ["SAVER"] == "1":
    # the planets appear when HelixScreen starts its own screensaver, so one must be on
    if disp.get("screensaver_type", "off") == "off": disp["screensaver_type"] = "flipclock"
    if not disp.get("dim_sec"): disp["dim_sec"] = 600
json.dump(s, open(p + ".new", "w", encoding="utf-8"), indent=2, ensure_ascii=False)
os.replace(p + ".new", p)
P
sudo systemctl start helixscreen
[ $SAVER = 0 ] || sudo systemctl restart lunatouch-saver
echo "Done. To go back: ./install.sh --uninstall"
[ $SAVER = 0 ] || echo "See the planets now: sudo systemctl kill --kill-who=main -s USR1 lunatouch-saver"
