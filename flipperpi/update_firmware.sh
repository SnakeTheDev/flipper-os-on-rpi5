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
show_progress "Updating Firmware" "Fetching $REF..." 10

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
    exit 1
}
trap rollback ERR

git fetch --depth 1 origin "$REF" 2>/dev/null || git fetch --tags --depth 1 origin || true
if git rev-parse --verify "$REF^{commit}" >/dev/null 2>&1; then
    git checkout -f "$REF"
elif git rev-parse --verify "origin/$REF^{commit}" >/dev/null 2>&1; then
    git checkout -f "origin/$REF"
else
    echo "[UPDATE] Warning: ref '$REF' not found locally; staying on $PREV_SHA and rebuilding"
fi

git submodule update --init --depth 1 lib/mlib lib/heatshrink

echo "[UPDATE] Re-generating Flipper assets_icons and Dolphin animations..."
show_progress "Updating Firmware" "Building assets..." 40
python3 scripts/assets.py icons assets/icons "$PORT_DIR/assets"
python3 scripts/assets.py dolphin -s dolphin_internal assets/dolphin/internal "$PORT_DIR/assets"
python3 scripts/assets.py dolphin -s dolphin_blocking assets/dolphin/blocking "$PORT_DIR/assets"
echo "[UPDATE] Syncing stock app SD resources to ~/flipperpi/sd_root (non-destructive)..."
mkdir -p "$HOME_DIR/flipperpi/sd_root"
for d in "$FW_DIR"/applications/main/*/resources/*; do
    [ -d "$d" ] && cp -rn "$d" "$HOME_DIR/flipperpi/sd_root/" || true
done

echo "[UPDATE] Rebuilding flipperpi_real_os (all Pi additions in port/ preserved)..."
show_progress "Updating Firmware" "Compiling OS..." 70
bash "$PORT_DIR/build_real_os.sh"

trap - ERR
show_progress "Updating Firmware" "Restarting..." 100
sleep 1
echo "[UPDATE] Restarting flipperpi-os.service..."
sudo systemctl restart flipperpi-os.service
sleep 2
systemctl is-active flipperpi-os.service
echo "=== [UPDATE] SUCCESS $(date -Is) now at $(cd "$FW_DIR" && git rev-parse --short HEAD) ==="
