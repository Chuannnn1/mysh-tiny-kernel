#!/usr/bin/env bash
set -u

echo "=================================================="
echo "  1. KERNEL & SYSTEM SIZE CHECK"
echo "=================================================="
uname -a
echo "---"

if ls /boot/vmlinuz-* >/dev/null 2>&1; then
  ls -lh /boot/vmlinuz-*
else
  echo "(No /boot/vmlinuz-* in this environment)"
fi
echo "---"

if ls -d /lib/modules/* >/dev/null 2>&1; then
  du -sh /lib/modules/*
else
  echo "/lib/modules: 0 MB (no external modules)"
fi
echo "---"

df -h /boot / 2>/dev/null || df -h
echo "---"

free -m
echo "---"

echo "Loaded modules count:"
lsmod 2>/dev/null | tail -n +2 | wc -l || echo 0

echo ""
echo "=================================================="
echo "  2. MYSH BASIC & CUSTOM FEATURES DEMO"
echo "=================================================="

MYSH_BIN="${1:-}"
if [ -z "$MYSH_BIN" ]; then
  if [ -x "./mysh" ]; then
    MYSH_BIN="./mysh"
  elif [ -x "$HOME/mysh-tiny-kernel/mysh" ]; then
    MYSH_BIN="$HOME/mysh-tiny-kernel/mysh"
  elif [ -x "/bin/mysh" ]; then
    MYSH_BIN="/bin/mysh"
  fi
fi

if [ -z "$MYSH_BIN" ] || [ ! -x "$MYSH_BIN" ]; then
  echo "ERROR: mysh binary not found. Pass path: bash demo.sh /path/to/mysh"
  exit 1
fi

echo "Using: $MYSH_BIN"
echo "---"

"$MYSH_BIN" << 'EOF'
mypid
myhelp
mytime
pwd
ls -al /usr/bin | head -n 5
ls /bin > /tmp/mysh_demo_out
echo done >> /tmp/mysh_demo_out
cat < /tmp/mysh_demo_out | tail -n 5
sleep 1 &
jobs
cd /tmp
pwd
which ls
calc 12 * 34
export MYVAR=tinykernel
printenv MYVAR
unset MYVAR
printenv MYVAR
hist
!!
r
!1
exit
EOF

echo ""
echo "=================================================="
echo "  DEMO COMPLETE"
echo "=================================================="
