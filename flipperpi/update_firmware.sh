#!/usr/bin/env bash
# Safe source-based firmware updater for FlipperPi (preserves all Pi-specific port/ and flipperpi/ additions).
# Usage: ./update_firmware.sh [git-tag-or-branch]
set -euo pipefail

REF="${1:-dev}"
if [ "$REF" = "-h" ] || [ "$REF" = "--help" ]; then
    echo "Usage: $0 [git-tag-or-branch]"
    exit 0
fi
if ! [[ "$REF" =~ ^[A-Za-z0-9._][A-Za-z0-9._/-]*$ ]]; then
    echo "[UPDATE] Error: invalid git ref '$REF'"
    exit 2
fi
HOME_DIR="$HOME"
FW_DIR="$HOME_DIR/flipperpi/firmware"
PORT_DIR="$HOME_DIR/flipperpi/port"
BIN="$PORT_DIR/build/flipperpi_real_os"
BAK="$PORT_DIR/build/flipperpi_real_os.bak"
LOG="$HOME_DIR/flipperpi/update.log"
SCREEN="$HOME_DIR/flipperpi/show_update_screen.py"

show_progress() {
    [ -f "$SCREEN" ] && python3 "$SCREEN" "$1" "$2" "$3" || true
}

exec > >(tee -a "$LOG") 2>&1
echo "=== [UPDATE] $(date -Is) target=$REF ==="
show_progress "Updating Firmware" "Fetching $REF..." 5

cd "$FW_DIR"
PREV_SHA="$(git rev-parse HEAD)"
echo "[UPDATE] Previous firmware SHA: $PREV_SHA"

# Save working binary for automatic rollback
if [ -f "$BIN" ]; then
    cp -f "$BIN" "$BAK"
fi

rollback() {
    echo "[UPDATE] FAILED — rolling back firmware to $PREV_SHA and restoring previous binary!"
    show_progress "Update Failed" "Rolling back..." 0
    cd "$FW_DIR"
    git checkout -f "$PREV_SHA" || true
    git submodule update --init --depth 1 lib/mlib lib/heatshrink || true
    if [ -f "$BAK" ]; then
        cp -f "$BAK" "$BIN"
    fi
    sudo systemctl restart flipperpi-os.service || true
    sleep 1
    sudo systemctl restart --no-block flipperpi-ble.service || true
    exit 1
}
trap rollback ERR

git fetch --depth 1 origin "$REF" 2>/dev/null || git fetch --tags --depth 1 origin || true
show_progress "Updating Firmware" "Checking out $REF..." 15
if git rev-parse --verify "$REF^{commit}" >/dev/null 2>&1; then
    git checkout -f "$REF"
elif git rev-parse --verify "origin/$REF^{commit}" >/dev/null 2>&1; then
    git checkout -f "origin/$REF"
else
    echo "[UPDATE] Warning: ref '$REF' not found locally; staying on $PREV_SHA and rebuilding"
fi

show_progress "Updating Firmware" "Updating modules..." 22
git submodule update --init --depth 1 lib/mlib lib/heatshrink

echo "[UPDATE] Re-generating Flipper assets_icons and Dolphin animations..."
show_progress "Updating Firmware" "Building icons..." 28
python3 scripts/assets.py icons assets/icons "$PORT_DIR/assets"
show_progress "Updating Firmware" "Building dolphin..." 33
python3 scripts/assets.py dolphin -s dolphin_internal assets/dolphin/internal "$PORT_DIR/assets"
python3 scripts/assets.py dolphin -s dolphin_blocking assets/dolphin/blocking "$PORT_DIR/assets"
echo "[UPDATE] Syncing stock app SD resources to ~/flipperpi/sd_root (non-destructive)..."
show_progress "Updating Firmware" "Syncing SD assets..." 38
mkdir -p "$HOME_DIR/flipperpi/sd_root"
for d in "$FW_DIR"/applications/main/*/resources/*; do
    [ -d "$d" ] && cp -rn "$d" "$HOME_DIR/flipperpi/sd_root/" || true
done

echo "[UPDATE] Rebuilding flipperpi_real_os (all Pi additions in port/ preserved)..."
show_progress "Updating Firmware" "Compiling OS..." 42
# Stream build output while advancing progress smoothly between 42% and 94%
BUILD_LOG="$(mktemp)"
bash "$PORT_DIR/build_real_os.sh" >"$BUILD_LOG" 2>&1 &
BUILD_PID=$!
PCT=42
STEP=0
while kill -0 "$BUILD_PID" 2>/dev/null; do
    sleep 2
    STEP=$((STEP + 1))
    # Asymptotic smooth ramp from 42% -> 92% over ~90s
    if [ "$PCT" -lt 92 ]; then
        PCT=$((PCT + 1))
    fi
    MSG="Compiling OS..."
    if grep -q "\[BUILD\] Linking" "$BUILD_LOG" 2>/dev/null; then
        MSG="Linking OS..."
        [ "$PCT" -lt 90 ] && PCT=90
    elif grep -q "\[BUILD\] Compiling FlipperPi port" "$BUILD_LOG" 2>/dev/null; then
        MSG="Compiling port..."
        [ "$PCT" -lt 82 ] && PCT=82
    fi
    show_progress "Updating Firmware" "$MSG" "$PCT"
done
wait "$BUILD_PID"
BUILD_RC=$?
cat "$BUILD_LOG"
rm -f "$BUILD_LOG"
[ "$BUILD_RC" -eq 0 ]

# Record installed firmware info so ble_server.py (SW_REV 00002a28) and
# ble_bridge.py (DEVICE_INFO) report the exact updated version on reconnect!
NEW_SHA="$(cd "$FW_DIR" && git rev-parse --short=8 HEAD)"
BUILD_DATE="$(date +%d-%m-%Y)"
mkdir -p "$HOME_DIR/flipperpi/int_root"
python3 - "$REF" "$NEW_SHA" "$BUILD_DATE" "$HOME_DIR/flipperpi/int_root/.fw_info.json" <<'PYEOF'
import json, os, sys
ref, sha, bdate, path = sys.argv[1:5]
data = {
    "firmware_version": ref,
    "firmware_branch": ref,
    "firmware_commit": sha,
    "firmware_build_date": bdate,
}
tmp = path + ".tmp"
with open(tmp, "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2)
os.replace(tmp, path)
print(f"[UPDATE] Wrote {path}: {data}")
PYEOF

trap - ERR
show_progress "Updating Firmware" "Restarting OS..." 96
echo "[UPDATE] Restarting flipperpi-os.service..."
sudo systemctl restart flipperpi-os.service
sleep 2
systemctl is-active flipperpi-os.service
show_progress "Updating Firmware" "Complete!" 100
sleep 1
echo "=== [UPDATE] SUCCESS $(date -Is) version=$REF sha=$NEW_SHA ==="
echo "[UPDATE] Restarting flipperpi-ble.service so Android app reconnects and verifies version=$REF..."
sudo systemctl restart --no-block flipperpi-ble.service
