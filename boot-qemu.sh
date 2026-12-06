#!/usr/bin/env bash
cd /mnt/c/Users/Richuannnn/shell-lab
exec qemu-system-x86_64 \
  -kernel bzImage-routeA \
  -device ahci,id=ahci \
  -drive file=disk.ext4,if=none,id=disk,format=raw \
  -device ide-hd,drive=disk,bus=ahci.0 \
  -append "root=/dev/sda rootfstype=ext4 rw console=ttyS0 quiet" \
  -nographic -no-reboot
