# mysh-tiny-kernel

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](./LICENSE)
[![Linux Kernel](https://img.shields.io/badge/Linux%20Kernel-6.6.63%20%7C%206.12.121-FCC624?logo=linux&logoColor=black)](./scripts/build-kernel.sh)
[![Language: C11](https://img.shields.io/badge/Language-C11%20POSIX-A8B9CC?logo=c&logoColor=black)](./mysh.c)
[![Kernel Size](https://img.shields.io/badge/Kernel%20Size-1.7%20MB%20(0%20modules)-22c55e)](#2-實測成果總覽)
[![GitHub Pages](https://img.shields.io/badge/Docs-GitHub%20Pages-2563eb?logo=github&logoColor=white)](https://chuannnn1.github.io/mysh-tiny-kernel/)

極簡 **POSIX C Shell (`mysh`)** 與 **Linux `tinyconfig` 極限瘦身 Kernel** 實作專案。

以 Linux 官方最小設定 `make tinyconfig` 為起點，採**正向加法**僅將固定硬體與 Ubuntu `systemd` 必備驅動直接內建（`=y`），關閉動態核心模組（`# CONFIG_MODULES is not set`，`=m` 為 `0`），在 **Oracle VirtualBox（Ubuntu 26.04.1 LTS）** 與 **QEMU** 中實測免 `initrd` 直接掛載 `ext4` 根目錄開機，並搭配自製 C Shell `mysh` 展示完整的系統呼叫與使用者空間互動。

---

## 目錄

1. [系統架構](#1-系統架構)
2. [實測成果總覽](#2-實測成果總覽)
3. [環境需求與依賴安裝](#3-環境需求與依賴安裝)
4. [核心瘦身原理（`tinyconfig`、0 模組、免 `initrd`）](#4-核心瘦身原理tinyconfig0-模組免-initrd)
5. [`mysh` 功能與編譯](#5-mysh-功能與編譯)
6. [一鍵編譯與 QEMU 測試](#6-一鍵編譯與-qemu-測試)
7. [實機驗證指令與對照口徑](#7-實機驗證指令與對照口徑)
8. [檔案結構](#8-檔案結構)
9. [授權條款](#9-授權條款)

---

## 1. 系統架構

```text
實體電腦 (Windows / Linux Host)
 └─ Oracle VirtualBox（或 QEMU 虛擬硬體）
     └─ Linux Kernel（1.7 MB，6.6.63-s1134568-cli，無 /lib/modules）
         ├─ 開機流程不載入 initrd，直接掛載 /dev/sda2（ext4 → /dev/root）
         └─ Ubuntu 26.04.1 LTS user-space（systemd、GNU 工具）
             ├─ bash（系統預設 Shell，用於對照與核心驗證）
             └─ mysh（本專案自製 POSIX C Shell，透過 system call 與核心互動）
```

- **`Kernel`（kernel-space）** 與 **`mysh`（user-space）** 之間僅透過標準 **system call**（`fork`、`execve`、`pipe`、`dup2`、`open`、`waitpid`、`chdir`、`getpid`）溝通。
- **QEMU + BusyBox** 用於早期快速驗證核心與 `mysh`；**VirtualBox** 用於驗證完整 Ubuntu `systemd` 開機。

---

## 2. 實測成果總覽

### A. Linux Kernel 與模組大小

| 版本 / 路線 | 檔案 / 說明 | 核心映像大小 | `/lib/modules` |
| :--- | :--- | :--- | :--- |
| **Ubuntu 原廠對照** | `7.0.0-48-generic` | `~17 MB` | `179 MB` |
| **路線 A — VM 桌面 GUI 版** | `核心-6.6.63-VM桌面GUI版-2.4MB` | **`2.4 MB`** | **`0 MB`** |
| **路線 A — 6.12 LTS 網路版** | `核心-6.12.121-QEMU網路版-2.1MB`（含 `CONFIG_INET`） | **`2.1 MB`**（`2,126,848 B`） | **`0 MB`** |
| **路線 A — VM 純 CLI 最小版** | `核心-6.6.63-VM純CLI最小版-1.7MB`（`6.6.63-s1134568-cli`） | **`1.7 MB`**（`1,745,920 B`） | **`0 MB`** |
| **路線 A — 6.6 LTS QEMU 版** | `核心-6.6.63-QEMU舊版-1.7MB` | **`1.7 MB`**（`1,733,632 B`） | **`0 MB`** |
| **路線 B — 純 RAM 極限版** | `核心-6.6.63-純RAM極限版-861KB`（無硬碟 / `ext4`） | **`861 KB`**（`881,664 B`） | **`0 MB`** |

### B. User-Space `mysh` 執行檔與記憶體基準

| 項目 | 編譯方式 / 環境 | 實測數值 |
| :--- | :--- | :--- |
| **動態連結 `mysh`** | `gcc -Os -s` + `strip` | **`14–15 KB`** |
| **靜態連結 `mysh`（`musl`）** | `musl-gcc -Os -static -s` | **`62 KB`**（`cpio.gz` 約 **`31–35 KB`**，較 `glibc -static` `883 KB` 縮減約 93%） |
| **記憶體 — QEMU + BusyBox** | 極簡測試碟（無 `systemd` / GNOME） | **`~6 MB` used** |
| **記憶體 — VirtualBox CLI** | 完整 Ubuntu 26.04.1 LTS + `systemd`（`tty1`） | **`~164–168 MB` used** |
| **記憶體 — Ubuntu 桌面** | 完整 Ubuntu + GNOME 桌面對照組 | **`~728 MB` used** |

> **比較提醒**：三個 `free -m` 數值的 user-space 基準不同，引用數據時請務必註明對應環境，切勿混用。

---

## 3. 環境需求與依賴安裝

以下指令適用於 **Ubuntu 24.04 / 26.04 / WSL2**：

```bash
sudo apt-get update
# 編譯 mysh 與輕量靜態函式庫 musl
sudo apt-get install -y build-essential musl-tools
# 編譯 Linux Kernel 與建立 QEMU 測試環境
sudo apt-get install -y flex bison bc libelf-dev libssl-dev cpio xz-utils curl qemu-system-x86 busybox-static
```

---

## 4. 核心瘦身原理（`tinyconfig`、0 模組、免 `initrd`）

### A. 正向加法：從官方 `tinyconfig` 出發
不從 Ubuntu 肥大的預設 `.config` 往下砍，而是執行：

```bash
make ARCH=x86_64 tinyconfig
```

官方 `kernel/configs/tiny.config` 只有 10 行（289 bytes），奠定三個體積最佳化核心選項：
- `CONFIG_CC_OPTIMIZE_FOR_SIZE=y`（`-Os` 體積優先）
- `CONFIG_KERNEL_XZ=y`（最高壓縮率 XZ）
- `CONFIG_SLUB_TINY=y`（極簡記憶體配置器）

### B. 為什麼是「0 外掛模組」而不是「把 `/lib/modules` 塞進核心」？
- 原廠 Ubuntu 為支援全球硬體，將數千個驅動編為動態模組（`=m`），放在 `/lib/modules`（`179 MB`）。
- 本專案針對固定 VirtualBox 硬體，**砍掉絕大多數用不到的硬體驅動**，僅將開機必備項目設為 **`=y`（直接編進核心本體）**，並關閉模組載入機制：
  - **`CONFIG_MODULES`**：`# CONFIG_MODULES is not set`
  - **`.config` 統計（`6.6.63-s1134568-cli`）**：**`=y` 共 `593` 項**、**`=m` 共 `0` 項**
  - **硬碟與檔案系統（`=y`）**：`CONFIG_SCSI`、`CONFIG_BLK_DEV_SD`、`CONFIG_ATA`、`CONFIG_SATA_AHCI`、`CONFIG_EXT4_FS`
  - **`systemd` 必備支援（`=y`）**：`CONFIG_DEVTMPFS`、`CONFIG_DEVTMPFS_MOUNT`、`CONFIG_CGROUPS`、`CONFIG_FUTEX`、`CONFIG_UNIX`、`CONFIG_INOTIFY_USER`、`CONFIG_EPOLL`

### C. 開機流程免 `initrd` 的意義
- **原廠兩段式開機**：`GRUB` → `vmlinuz` + `initrd.img` → 從臨時系統載入硬碟驅動 `.ko` → 掛載 `/dev/sda2` → `systemd`
- **本專案一段式開機**：`GRUB` → 僅載入 `vmlinuz`（無 `initrd` 參數）→ 核心內建 `AHCI` + `ext4` **直接掛載 `/dev/sda2`（顯示為 `/dev/root`）** → `systemd`

> **精確說明**：`.config` 中仍保留 `CONFIG_BLK_DEV_INITRD=y`（以便支援路線 B 純 RAM 開機測試），但 **`1.7 MB` 核心在 GRUB 與 `boot-qemu.sh` 啟動時完全不傳入任何 `initrd` 映像檔**。

---

## 5. `mysh` 功能與編譯

### 編譯

```bash
# 一般開發與除錯
gcc -std=gnu11 -Wall -Wextra -Wunused -o mysh mysh.c

# 最小動態執行檔（約 14–15 KB）
gcc -std=gnu11 -Os -s -Wl,--gc-sections -ffunction-sections -fdata-sections -o mysh mysh.c
strip --strip-all -R .comment -R .note.gnu.property -R .note.ABI-tag mysh

# 靜態編譯（musl，約 62 KB）
musl-gcc -std=gnu11 -Os -static -s -Wl,--gc-sections -ffunction-sections -fdata-sections -o mysh-static mysh.c
```

### 支援功能
- **提示字元前綴**：`[mysh] user@host:cwd$`
- **外部命令執行**：任何位於 `PATH` 中的可執行檔（如 `ls`、`cat`、`head`、`tail`、`sleep`）
- **管線（Pipe）**：`ls -al /usr/bin | head -n 5`
- **重導向（Redirection）**：`>`、`>>`、`<`（可與管線並用）
- **背景執行與回收**：`sleep 3 &`（以 `waitpid(-1, ..., WNOHANG)` 回收子行程避免 zombie）
- **歷史紀錄與重跑**：`hist`、`!!`、`r`、`!N`（如 `!1`）
- **14 個內建指令**（對應 `myhelp` 輸出）：
  - `cd`、`pwd`、`es <關鍵字> [路徑]`（純 C/POSIX 遞迴搜檔）、`which`、`clear` / `cls`
  - `export`、`unset`、`jobs`、`exit`
  - `mypid`、`myhelp`、`mytime`、`hist`、`calc`

### 已知限制
- 為維持 C 實作精簡，`mysh` **不支援引號（`'` / `"`）、萬用字元（`*`）、分號（`;`）與 `&&`**；請每行輸入單一指令。

---

## 6. 一鍵編譯與 QEMU 測試

### 編譯核心與製作測試硬碟（含 BusyBox）

```bash
chmod +x scripts/build-kernel.sh scripts/make-disk.sh boot-qemu.sh

# 預設編譯 6.12.121；可透過 VER 與 STUDENT_ID 覆寫
./scripts/build-kernel.sh
# 例如：VER=6.6.63 STUDENT_ID=s1134568 ./scripts/build-kernel.sh

# 製作含 BusyBox 與 mysh 的 ext4 極簡測試硬碟
./scripts/make-disk.sh
```

### 使用 `boot-qemu.sh` 啟動不同版本核心

```bash
./boot-qemu.sh          # 1.7 MB VM 純 CLI 最小版（預設，免 initrd）
./boot-qemu.sh gui      # 2.4 MB VM 桌面 GUI 版（免 initrd）
./boot-qemu.sh 6.12     # 2.1 MB QEMU 6.12 網路版（免 initrd）
./boot-qemu.sh ram      # 861 KB 純 RAM 極限版（掛載 35 KB initramfs）
```

> 離開 QEMU（`-nographic`）：先按 **`Ctrl-A`**，放開後再按 **`X`**。

---

## 7. 實機驗證指令與對照口徑

在 VirtualBox（`Tiny Kernel 1.7MB Text`）登入後的 **`bash`**（進入 `mysh` 之前）執行：

```bash
uname -a                  # 應顯示 6.6.63-s1134568-cli
ls -lh /boot/vmlinuz-*    # 對比 1.7M vs 原廠 ~17M
du -sh /lib/modules/*     # 應無 6.6.63-s1134568-cli 目錄（0 MB）
lsmod | wc -l             # 應為 0
df -h /                   # 顯示 /dev/root 代表核心免 initrd 直接掛載 sda2
cat /proc/cmdline         # 確認含 root=/dev/sda2
free -m                   # CLI 完整 Ubuntu 記憶體用量（約 164–168 MB）
```

也可直接一鍵跑示範腳本：

```bash
bash demo.sh ./mysh
```

---

## 8. 檔案結構

```text
.
├── mysh.c                               # 極簡 POSIX C Shell 原始碼
├── demo.sh                              # 核心狀態與 mysh 功能自動示範腳本
├── boot-qemu.sh                         # QEMU 多核心啟動腳本
├── scripts/
│   ├── build-kernel.sh                  # Linux tinyconfig 正向加法編譯腳本
│   └── make-disk.sh                     # BusyBox + mysh ext4 測試硬碟製作腳本
├── docs/                                # GitHub Pages / 展示文件
├── kernel-shell-tutorial.md             # 完整原理與實作教學
├── mysh-coding-and-optimization-guide.md# mysh 編寫與體積最佳化指南
├── os-final-slides.html                 # 期末簡報 HTML
├── LICENSE                              # MIT License
└── README.md
```

---

## 9. 授權條款

本專案採用 [MIT License](./LICENSE) 授權。

> 注意：本 repo 僅對本專案自身程式碼、腳本與文件以 MIT 授權釋出；所下載或編譯之 **Linux Kernel 原始碼／映像**遵循 GNU GPL v2，**BusyBox** 遵循 GNU GPL v2，使用與散佈時請遵守各自上游授權條款。
