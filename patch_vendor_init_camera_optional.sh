#!/bin/bash
# Make init_camera optional in rootfs vendor_system_init.sh (needs sudo once).
set -euo pipefail
L4T="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${L4T}/user_install/etc/init.d/vendor_system_init.sh"
DST="${L4T}/rootfs/etc/init.d/vendor_system_init.sh"
[ -f "$SRC" ] || { echo "missing $SRC"; exit 1; }
sudo cp -af "$SRC" "$DST"
echo "updated $DST from user_install (camera init optional)"
