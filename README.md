# mysh-tiny-kernel

極簡 **POSIX C Shell (`mysh`)** 與 **Linux `tinyconfig` 極限瘦身 Kernel** 實作專案（含 WSL / QEMU 一鍵實測環境與完整教學）。

---

## 1. 實測成果總覽

| 項目 | 版本 / 設定 | 實測大小 | 說明 |
|---|---|---|---|
| **Kernel（路線 A，最新 LTS）** | `6.12.121-s1134568` | **`2.1 MB`**（`2,126,848 B`） | `tinyconfig` + `ext4` + SATA `AHCI` + GPT + `systemd` 必備支援 |
| **Kernel（路線 A，6.6 LTS）** | `6.6.63-s1134568` | **`1.7 MB`**（`1,733,632 B`） | 同上（無 `CONFIG_INET` 相依負擔） |
| **Kernel（路線 B，純 RAM）** | `6.6.63-s1134568` | **`861 KB`**（`881,664 B`） | 僅含 ELF/TTY/`initrd`，不含硬碟與 `ext4` |
| **動態編譯 `mysh`** | `gcc -Os -s` + `strip` | **`14–15 KB`** | 一般 Ubuntu / WSL 執行檔 |
| **靜態 `mysh`（`musl`）** | `musl-gcc -Os -static -s` | **`62 KB`**（`initramfs.cpio.gz` **`31 KB`**） | 取代 `glibc` 靜態編譯的 `883 KB`（縮減 93%） |

*(對照：Ubuntu 預設 Kernel 約 `10–14 MB`，`/lib/modules` 約 `300–500 MB`。)*

---

## 2. 環境與依賴安裝指引（Ubuntu 24.04 / WSL2）

### 編譯 `mysh` 與極限縮減函式庫（`musl`）
```bash
sudo apt-get update
sudo apt-get install -y build-essential musl-tools
```

### 編譯 Linux Kernel 與 QEMU 測試環境
```bash
sudo apt-get install -y flex bison bc libelf-dev libssl-dev cpio xz-utils curl qemu-system-x86 busybox-static
```

---

## 3. 如何壓縮空間與函式庫（核心技巧）

### A. 壓縮 `mysh` 與 User Space 函式庫
1. **動態連結最小化（`22 KB` → `14–15 KB`）**：
   ```bash
   gcc -std=gnu11 -Os -s -Wl,--gc-sections -ffunction-sections -fdata-sections -o mysh mysh.c
   strip --strip-all -R .comment -R .note.gnu.property -R .note.ABI-tag mysh
   ```
2. **靜態連結極限化（`883 KB` → `62 KB`，壓縮進 `initramfs` 只剩 `31 KB`）**：
   - `gcc -static` 會把整包 `glibc` 塞進執行檔（約 `883 KB`）。改用輕量 C 標準庫 **`musl-gcc`**：
   ```bash
   musl-gcc -std=gnu11 -Os -static -s -Wl,--gc-sections -ffunction-sections -fdata-sections -o init mysh.c
   ```

### B. 壓縮 Linux Kernel 空間（`10–14 MB` → `1.7–2.1 MB`）
- **不要從預設 `.config` 往下砍，改從 `make ARCH=x86_64 tinyconfig` 正向加法**：
  1. **體積優先與最高壓縮**：`CONFIG_CC_OPTIMIZE_FOR_SIZE=y`（`-Os`）＋ `CONFIG_KERNEL_XZ=y` ＋ 關閉 `CONFIG_DEBUG_INFO`。
  2. **移除肥大子系統**：不編譯 `BPF`、`FTRACE`、`KPROBES`、`PERF_EVENTS`、音效、Wi-Fi、藍牙、多餘檔案系統（只留 `ext4`）與桌面 `DRM`。
  3. **把必備驅動直接內建 (`=y`)**：將 `ext4`、`SATA_AHCI`、`PCI`、`ACPI`、`TTY` 與鍵盤編進核心，讓 `/lib/modules` 降為 **`0 MB`**。
  4. **保留 Ubuntu `systemd` 必備支援**：`CONFIG_CGROUPS`、`CONFIG_DEVTMPFS(_MOUNT)`、`CONFIG_INOTIFY_USER`、`CONFIG_UNIX`、`CONFIG_EPOLL`。
- **若需同時縮小 Ubuntu 系統的 `/boot/initrd.img-*`**：
  在 `/etc/initramfs-tools/initramfs.conf` 設定 `MODULES=dep` 與 `COMPRESS=xz` 後執行 `sudo update-initramfs -u`。

---

## 4. 快速編譯與啟動測試

### 1. 編譯並測試 `mysh`
```bash
gcc -std=gnu11 -Wall -Wextra -Wunused -o mysh mysh.c
./mysh
```

`mysh` 支援功能：
- **提示字元前綴**：動態顯示 `user@host:cwd$`（於精簡 QEMU 環境預設為 `s1134568@ubuntu:/$`）
- **單一命令**：`sleep 1`、`ls -al`、`mv`、`rm` 等所有 `PATH` 外部指令
- **兩段管線**：`ls -al | head -n 1`
- **重導向**：`<`、`>`、`>>`（可與管線疊加）
- **背景執行與殭屍回收**：`sleep 1 &`（`waitpid(..., WNOHANG)`）
- **歷史重複執行**：`!!`、`r`（重複上一條）、`!1`~`!10`
- **9 個內建指令**：`cd`、`pwd`、`es <關鍵字> [路徑]`（純 C/POSIX 遞迴搜檔）、`exit`、`mypid`、`myhelp`、`mytime`、`hist`、`calc`

### 2. 編譯極限 Kernel（`6.12.121-s1134568`）與製作測試硬碟
```bash
chmod +x scripts/build-kernel.sh scripts/make-disk.sh boot-qemu.sh
./scripts/build-kernel.sh
./scripts/make-disk.sh
./boot-qemu.sh
```
*(離開 QEMU 請先按 **`Ctrl-A`** 放開再按 **`X`**。)*

---

## 5. 延伸閱讀
- 完整原理與操作講義：[kernel-shell-tutorial.md](./kernel-shell-tutorial.md)
