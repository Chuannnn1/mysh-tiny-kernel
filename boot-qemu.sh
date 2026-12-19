#!/usr/bin/env bash
cd "$(dirname "$0")" || exit 1

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ] || [ "${1:-}" = "help" ]; then
  cat << 'EOF'
用法：./boot-qemu.sh [-h|--help]

啟動精簡版 Linux Kernel (核心-6.6.63-VM純CLI最小版-1.7MB, 1.7 MB) 並掛載 ext4 測試碟進入 mysh。

進入 s1134568@ubuntu:/$ 後可測試：
  uname -a                 # 檢查核心版本與學號後綴
  ls -al /bin | head -n 3  # 兩段管線
  ls /bin > /tmp/o         # 輸出重導向
  cat < /tmp/o             # 輸入重導向
  sleep 2 &                # 背景執行
  pwd / es / calc / !! / r # 內建與重複指令

離開 QEMU：先按 Ctrl-A，放開後再按 X
EOF
  exit 0
fi

DISK="disk-v2.ext4"
[ -f "$DISK" ] || DISK="disk.ext4"

exec qemu-system-x86_64 \
  -kernel "核心-6.6.63-VM純CLI最小版-1.7MB" \
  -device ahci,id=ahci \
  -drive file="$DISK",if=none,id=disk,format=raw \
  -device ide-hd,drive=disk,bus=ahci.0 \
  -append "root=/dev/sda rootfstype=ext4 rw console=ttyS0 quiet" \
  -nographic -no-reboot
