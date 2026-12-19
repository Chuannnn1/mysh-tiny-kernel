#!/usr/bin/env bash
set -euo pipefail

# Default to latest verified Linux 6.12 LTS; override with: VER=6.6.63 STUDENT_ID=s1134568 ./scripts/build-kernel.sh
VER="${VER:-6.12.121}"
STUDENT_ID="${STUDENT_ID:-s1134568}"
WORKDIR="${WORKDIR:-$PWD/build}"

mkdir -p "$WORKDIR" && cd "$WORKDIR"

if [ ! -d "linux-$VER" ]; then
  echo "=== Downloading Linux $VER ==="
  curl -fsSL "https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$VER.tar.xz" -o "linux-$VER.tar.xz"
  tar -xf "linux-$VER.tar.xz"
fi

cd "linux-$VER"
make ARCH=x86_64 tinyconfig

# 1. Architecture, size optimization, XZ compression, printk
scripts/config --enable CONFIG_64BIT
scripts/config --enable CONFIG_CC_OPTIMIZE_FOR_SIZE
scripts/config --enable CONFIG_KERNEL_XZ
scripts/config --enable CONFIG_PRINTK

# 2. Executable formats & initrd
scripts/config --enable CONFIG_BINFMT_ELF
scripts/config --enable CONFIG_BINFMT_SCRIPT
scripts/config --enable CONFIG_BLK_DEV_INITRD
scripts/config --enable CONFIG_RD_GZIP
scripts/config --enable CONFIG_RD_ZSTD

# 3. TTY console, framebuffer & PS/2 keyboard
scripts/config --enable CONFIG_TTY
scripts/config --enable CONFIG_VT
scripts/config --enable CONFIG_VT_CONSOLE
scripts/config --enable CONFIG_UNIX98_PTYS
scripts/config --enable CONFIG_VGA_CONSOLE
scripts/config --enable CONFIG_FB
scripts/config --enable CONFIG_FB_SIMPLE
scripts/config --enable CONFIG_SERIAL_8250
scripts/config --enable CONFIG_SERIAL_8250_CONSOLE
scripts/config --enable CONFIG_INPUT
scripts/config --enable CONFIG_INPUT_KEYBOARD
scripts/config --enable CONFIG_SERIO
scripts/config --enable CONFIG_SERIO_I8042
scripts/config --enable CONFIG_KEYBOARD_ATKBD

# 4. PCI, ACPI, SATA AHCI & ext4
scripts/config --enable CONFIG_PCI
scripts/config --enable CONFIG_ACPI
scripts/config --enable CONFIG_BLOCK
scripts/config --enable CONFIG_SCSI
scripts/config --enable CONFIG_BLK_DEV_SD
scripts/config --enable CONFIG_ATA
scripts/config --enable CONFIG_SATA_AHCI
scripts/config --enable CONFIG_EXT4_FS

# 5. Ubuntu systemd & glibc essentials
scripts/config --enable CONFIG_MULTIUSER
scripts/config --enable CONFIG_FUTEX
scripts/config --enable CONFIG_FILE_LOCKING
scripts/config --enable CONFIG_FHANDLE
scripts/config --enable CONFIG_MSDOS_PARTITION
scripts/config --enable CONFIG_EFI_PARTITION
scripts/config --enable CONFIG_PROC_FS
scripts/config --enable CONFIG_SYSFS
scripts/config --enable CONFIG_TMPFS
scripts/config --enable CONFIG_SHMEM
scripts/config --enable CONFIG_DEVTMPFS
scripts/config --enable CONFIG_DEVTMPFS_MOUNT
scripts/config --enable CONFIG_CGROUPS
scripts/config --enable CONFIG_INOTIFY_USER
scripts/config --enable CONFIG_EPOLL
scripts/config --enable CONFIG_SIGNALFD
scripts/config --enable CONFIG_TIMERFD
scripts/config --enable CONFIG_EVENTFD
scripts/config --enable CONFIG_NET
scripts/config --enable CONFIG_UNIX
scripts/config --enable CONFIG_INET

# 6. Student ID suffix
scripts/config --set-str CONFIG_LOCALVERSION "-${STUDENT_ID}"
make olddefconfig

make -j"$(nproc)" bzImage
cp arch/x86/boot/bzImage "$OLDPWD/bzImage-${VER}-routeA" 2>/dev/null || true
ls -lh arch/x86/boot/bzImage
size vmlinux
