#!/usr/bin/env bash
set -euo pipefail

# Build a 16MB ext4 root disk with static mysh + busybox symlinks for QEMU testing
ROOTDIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOTDIR"

dd if=/dev/zero of=disk.ext4 bs=1M count=16 status=none
mkfs.ext4 -q -F disk.ext4

MNT=$(mktemp -d)
trap 'sudo umount "$MNT" 2>/dev/null || true; rmdir "$MNT" 2>/dev/null || true' EXIT
sudo mount -o loop disk.ext4 "$MNT"
sudo mkdir -p "$MNT"/{bin,sbin,dev,proc,sys,tmp}
sudo cp /bin/busybox "$MNT/bin/busybox"
for cmd in sh ls cat head tail sleep echo uname mount mkdir ps grep df free id hostname mv rm cp touch wc sort uniq cut tr sed awk xargs kill top uptime du chmod stat vi env; do
  sudo ln -sf busybox "$MNT/bin/$cmd"
done

if command -v musl-gcc >/dev/null 2>&1; then
  sudo musl-gcc -std=gnu11 -Os -static -s -Wl,--gc-sections -ffunction-sections -fdata-sections -o "$MNT/bin/mysh" mysh.c
else
  sudo gcc -std=gnu11 -Os -static -s -o "$MNT/bin/mysh" mysh.c
fi

sudo tee "$MNT/sbin/init" >/dev/null << 'EOF'
#!/bin/sh
export PATH=/bin:/sbin
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev 2>/dev/null || true
hostname ubuntu
echo "=== Booted $(uname -r) on ext4 ==="
/bin/mysh
exec /bin/sh
EOF
sudo chmod +x "$MNT/sbin/init"
ls -lh disk.ext4
