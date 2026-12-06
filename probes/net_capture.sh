#!/usr/bin/env bash
# net_capture.sh <label> [seconds]
#
# Collects the evidence for the DMR receive-loss question while PiDroid is
# running on a BrandMeister talkgroup. Run it from anywhere:
#     ~/dev/pidroid/v2.0/probes/net_capture.sh wifi 180
# Labels used so far: wifi, hotspot, ethernet (any word works).
#
# What it records, into <version>/logs/review/<time>_<label>/ and a .tar.gz:
#   - ping to the router, to the BrandMeister master, and to 1.1.1.1 at the same
#     time (5 per second, with epoch timestamps so loss bursts line up with the log)
#   - Wi-Fi link quality once a second (/proc/net/wireless) and the AP in use
#   - NIC and UDP counters before and after (drops at the card, UDP buffer drops)
#   - route to the master (tracepath/mtr if installed)
#   - the PiDroid log lines for the same window
#   - an optional packet capture of the Rewind traffic (needs tcpdump + sudo)
#   - your 1 to 5 rating of how the audio sounded
# Nothing is sent anywhere. The capture starts AFTER login, so no password
# exchange is in it.
set -u

LABEL=${1:-}
SECS=${2:-180}
[ -n "$LABEL" ] || { echo "usage: $0 <label> [seconds]"; exit 2; }

HERE=$(cd "$(dirname "$0")/.." && pwd)            # the version folder
LOG=$HERE/logs/pidroid.log
TS=$(date +%Y%m%d_%H%M%S)
NAME=${TS}_$LABEL
OUT=$HERE/logs/review/$NAME
mkdir -p "$OUT"

IFACE=${IFACE:-$(ip route 2>/dev/null | awk '/^default/ {print $5; exit}')}
IFACE=${IFACE:-wlan0}
GW=${GW:-$(ip route 2>/dev/null | awk '/^default/ {print $3; exit}')}
MASTER=${MASTER:-$(grep -o 'DoH resolved: [0-9.]*' "$LOG" 2>/dev/null | tail -1 | awk '{print $3}')}
MASTER=${MASTER:-74.91.114.19}
PORT=${PORT:-54006}

say() { echo "[$(date +%H:%M:%S)] $*"; }
snap() {   # snap <file>
  {
    echo "== time: $(date -Is)"
    echo "== iface: $IFACE  gateway: $GW  master: $MASTER"
    echo "== ip -s link"; ip -s link show "$IFACE" 2>&1
    echo "== /proc/net/snmp (Udp)"; grep '^Udp' /proc/net/snmp 2>&1
    echo "== /proc/net/udp (last column = drops)"; cat /proc/net/udp 2>&1
    echo "== /proc/net/wireless"; cat /proc/net/wireless 2>&1
  } > "$1"
}

{
  echo "label: $LABEL   seconds: $SECS"
  echo "host: $(hostname)   $(uname -a)"
  uptime
  echo "pidroid log: $LOG"
  echo "== sysctl"; sysctl net.core.rmem_max net.core.rmem_default 2>&1
  echo "== nmcli device"; nmcli -f GENERAL.DEVICE,GENERAL.TYPE,GENERAL.STATE,GENERAL.CONNECTION,IP4.ADDRESS,IP4.GATEWAY dev show "$IFACE" 2>&1
  CONN=$(nmcli -g GENERAL.CONNECTION dev show "$IFACE" 2>/dev/null)
  echo "== powersave (0 default, 2 disabled) for '$CONN'"; nmcli -g 802-11-wireless.powersave connection show "$CONN" 2>&1
  echo "== wifi list (in use first)"; nmcli -f IN-USE,SSID,BSSID,CHAN,FREQ,RATE,SIGNAL,SECURITY dev wifi list 2>&1 | head -20
  echo "== tools"; for t in tcpdump mtr tracepath traceroute; do printf '%s: ' $t; command -v $t || echo missing; done
} > "$OUT/system.txt" 2>&1

echo
echo "  Label: $LABEL    Duration: $SECS s    Master: $MASTER    Interface: $IFACE"
echo "  1) Start PiDroid in another terminal (./pidroid from the build folder)."
echo "  2) Wait for 'login accepted' in its log and for the TG to be busy."
if [ -z "${NOPROMPT:-}" ]; then read -r -p "  3) Press Enter here to start the $SECS second capture... " _; fi

START=$(date '+%Y-%m-%d %H:%M:%S')
say "route to master"
if command -v mtr >/dev/null; then timeout 60 mtr -rwn -c 30 "$MASTER" > "$OUT/route.txt" 2>&1
elif command -v tracepath >/dev/null; then timeout 40 tracepath -n "$MASTER" > "$OUT/route.txt" 2>&1
else echo "no mtr/tracepath" > "$OUT/route.txt"; fi
START=$(date '+%Y-%m-%d %H:%M:%S')      # window starts after the route probe

snap "$OUT/counters_before.txt"

PCAP=0
if [ "${CAPTURE:-1}" = 1 ] && command -v tcpdump >/dev/null; then
  if [ -n "${NOPROMPT:-}" ] || sudo -v; then
    sudo timeout $((SECS+5)) tcpdump -i "$IFACE" -n -s 256 -w "$OUT/rewind.pcap" "udp and host $MASTER" >/dev/null 2>"$OUT/tcpdump.err" &
    PCAP=1; say "packet capture running"
  else say "no sudo: skipping packet capture"; fi
else say "tcpdump not available or CAPTURE=0: skipping packet capture"; fi

CNT=$((SECS*5))
PIDS=""
for pair in "router:$GW" "master:$MASTER" "cloudflare:1.1.1.1"; do
  n=${pair%%:*}; a=${pair#*:}
  [ -n "$a" ] || continue
  ping -D -n -i 0.2 -W 1 -c "$CNT" "$a" > "$OUT/ping_$n.txt" 2>&1 &
  PIDS="$PIDS $!"
done
( for ((i=0;i<SECS;i++)); do echo "$(date +%s.%N) $(grep "$IFACE" /proc/net/wireless 2>/dev/null)"; sleep 1; done ) > "$OUT/wireless_1s.txt" &
PIDS="$PIDS $!"

say "collecting for $SECS s: listen to the audio and note how it sounds"
wait $PIDS
[ "$PCAP" = 1 ] && { sleep 6; sudo chown "$USER" "$OUT/rewind.pcap" 2>/dev/null; }

snap "$OUT/counters_after.txt"
awk -v s="$START" '($1" "$2) >= s' "$LOG" > "$OUT/pidroid_window.log" 2>/dev/null

{
  echo "window start: $START   label: $LABEL"
  for n in router master cloudflare; do
    f=$OUT/ping_$n.txt; [ -f "$f" ] || continue
    echo "-- ping $n: $(grep 'packets transmitted' "$f")"
    grep 'rtt' "$f"
  done
  echo "-- PiDroid calls in window"
  grep -c 'call end' "$OUT/pidroid_window.log"
  grep 'call end' "$OUT/pidroid_window.log" | sed 's/.*\[DmrNetwork\] //'
  echo "-- underruns: $(grep -c 'underruns=[1-9]' "$OUT/pidroid_window.log")"
} > "$OUT/summary.txt" 2>&1

if [ -z "${NOPROMPT:-}" ]; then
  read -r -p "How did the audio sound? 1=unintelligible 3=choppy but readable 5=clean: " R
  read -r -p "One line of detail (choppy, sludgy, static, ...): " D
else R=NA; D=test; fi
printf 'rating: %s\ncomment: %s\n' "$R" "$D" > "$OUT/notes.txt"

tar -C "$HERE/logs/review" -czf "$HERE/logs/review/$NAME.tar.gz" "$NAME"
echo; cat "$OUT/summary.txt"
echo; echo "Bundle: $HERE/logs/review/$NAME.tar.gz"
