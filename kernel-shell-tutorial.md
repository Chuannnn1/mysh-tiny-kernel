# Ubuntu Kernel 與 `mysh` 對應實作教學

> 對應規格：期末專題（Ubuntu Kernel 重新編譯與瘦身 ＋ POSIX Shell `mysh` 實作）  
> 原始碼：[mysh.c](file:///C:/Users/Richuannnn/shell-lab/mysh.c)

---

## 0. 當前成果大小與原版對照（快速總覽）

我們在 `chuan`（28 核 x86_64 WSL）實際編譯並驗證開機成功的核心版本是 **`6.6.63-s1134568`**（`bzImage-routeA`）。與原本的 Ubuntu 核心及各版本比較如下：

| 版本 | 核心映像檔大小（`vmlinuz` / `bzImage`） | 外部模組（`/lib/modules`） | 說明 |
|---|---|---|---|
| **Ubuntu 原版預設** | **10 – 14 MB** | **300 – 500 MB** | 內建全球幾千種硬體驅動、除錯符號與完整子系統 |
| **路線 1：`localmodconfig` 瘦身版** | **2.5 – 5 MB** | **0 – 50 MB** | 從 VM 現有設定往下砍，最穩妥開機 |
| **當前成品：路線 A（`bzImage-routeA`）** | **`1,733,632 bytes`（約 `1.7 MB`）** | **`0 MB`（全內建 `=y`）** | 從 `tinyconfig` 正向加回 `ext4`、SATA `AHCI`、`systemd` 4 地雷、鍵盤螢幕；已實測掛載 `ext4` 開機跑 `mysh` |
| **極限實驗：路線 B（純 `initramfs` 版）** | **`881,664 bytes`（`861 KB`）** | **`0 MB`** | 拿掉 `ext4`、硬碟與 `systemd`，只在記憶體跑 `mysh`（作報告理論極限對照用） |

- **當前 `1.7 MB` 核心未壓縮區段（`size vmlinux`）**：`text = 6,504,076 B`、`data = 2,043,168 B`、`bss = 643,072 B`（合計約 `8.76 MB`）。
- **當前這顆 `1.7 MB` 核心怎麼編出來的（4 步速記）**：
  1. **歸零起點**：`make ARCH=x86_64 tinyconfig`（先關掉所有非必要項目）。
  2. **正向加回 6 組必要功能**：`64BIT` + `-Os` + `XZ` 壓縮、`ELF/Script/initrd`、純文字 `TTY` + PS/2 鍵盤、`PCI/ACPI/AHCI/ext4`、`systemd` 地雷（`CGROUPS`/`DEVTMPFS`/`INOTIFY_USER`/`UNIX`/`EPOLL`）、以及 `CONFIG_LOCALVERSION="-s1134568"`（完整指令見第 3 章「步驟 8 路線 A」）。
  3. **補齊相依並編譯**：`make olddefconfig && make -j$(nproc) bzImage`（約 1–2 分鐘編完，產物在 `arch/x86/boot/bzImage`）。
  4. **在 `chuan` 端 WSL 測試啟動**：執行 `wsl -- /mnt/c/Users/Chuannnn/shell-lab/boot-qemu.sh`（離開按 `Ctrl-A` 後按 `X`）。

---

## 1. 總覽：User Space 與 Kernel Space 如何分工

你在 `mysh.c` 裡寫的每一個核心功能，都不是程式自己硬算出来的，而是透過 **POSIX System Call（系統呼叫）** 請 **Linux Kernel** 代勞：

```
+------------------------------------------------------------------+
| User Space (mysh.c)                                              |
|  fgets() -> tokenize() -> builtin() -> fork / pipe / dup2 / exec |
+------------------------------------------------------------------+
                                |  syscall (int 0x80 / syscall 指令)
                                v
+------------------------------------------------------------------+
| Kernel Space (Linux Kernel)                                      |
|  [Process 管理]  [VFS 虛擬檔案系統]  [pipefs 管線]  [Signal 信號]  |
|  sys_clone       sys_open / dup2    pipe_inode_info  sighand     |
|  sys_execve      ext4 / 磁碟驅動     waitqueue        SIGCHLD     |
+------------------------------------------------------------------+
```

這份教學分兩部分：
1. **Shell 功能對應的 Kernel 機制**：寫 `mysh` 的 5 大功能時，Kernel 內部到底做了什麼、又需要保留哪些 Kernel 子系統。
2. **Ubuntu Kernel 重新編譯與瘦身實作**：如何在不搞壞上述功能的前提下，編出帶有學號後綴、體積合理的最小 Kernel，並蒐集結報數據。

### 1.1 User Thread → Kernel → Driver → Hardware 互動流程

以在 `mysh` 執行 `ls > out.txt`（把資料寫進硬碟檔案）為例，背後其實經過 4 層接力：

```
[1] User Thread（低權限，例如 ls 或 mysh）
       │  呼叫 write() 觸發 System Call（敲門請求 Kernel 幫忙）
       ▼
[2] Kernel 核心層（高權限，VFS + ext4 檔案系統）
       │  檢查權限、算出要寫到硬碟「第幾號區塊」
       │  （但 ext4 不懂各家硬體規格，只能下抽象指令：「幫我寫區塊 #100」）
       ▼
[3] Driver 驅動程式層（翻譯官，位於 drivers/）
       │  把「寫區塊 #100」翻譯成特定晶片看得懂的電訊號 / 暫存器指令
       ▼
[4] Hardware 硬體（實體或 VM 虛擬硬碟 / 網卡 / 鍵盤）
       │  搬完資料後，發一個「硬體中斷（Interrupt）」通知 CPU
       ▲
[2] Kernel 收到中斷 → Driver 收尾 → 喚醒剛剛在等的 User Thread（write() 回傳完成）
```

- **為什麼 User Thread 不能直接碰硬體？**：否則任何程式有 bug 就能亂寫磁碟、整台電腦直接毀掉；User Thread 等待 I/O 時會被 Kernel 暫時「放去睡覺」讓出 CPU，完成後再喚醒。
- **Driver 就是「硬體翻譯官」**：Kernel 定義統一介面，讓對應硬體的 Driver 去翻譯指令。**瘦身 Kernel 主要就是在拔掉「這台電腦根本沒插的硬體翻譯官」**。

### 1.2 核心與瘦身專有名詞白話對照表

| 名詞 | 功用（白話） | 瘦身時怎麼處理 |
|---|---|---|
| **`systemd` / `dbus` / `udev`** | Ubuntu 開機三大管家：管開機服務、系統內部傳話、偵測硬體插拔 | **不能拔**（Ubuntu 本身靠它們開機） |
| **Unix Socket (`CONFIG_UNIX`)** | **同一台電腦內部**程式互傳訊息的通道（不走網路線），三大管家都靠它講話 | **不能拔**（掛在 `CONFIG_NET` 底下，所以 `CONFIG_NET` 要留） |
| **TCP/IP (`CONFIG_INET`)** | 連外網、IPv4/IPv6、`ping`、`ssh`、`curl` 用的網路協定 | 比賽不連網 **可以拔** |
| **`CONFIG_NETDEVICES`** | 所有網路卡的 Driver 總開關 | 比賽不連網 **可以拔** |
| **`vmlinux` vs `vmlinuz`** | `vmlinux` 是**未壓縮**的原始核心；`vmlinuz` 是**壓縮後**實際用來開機的檔案 | 用 `size vmlinux` 分析各部分大小；比賽看 `/boot/vmlinuz-*` |
| **`drivers/`** | 所有硬體翻譯官集中地（PCI、ACPI、TTY、Block/AHCI、DRM） | **體積最大頭（50%+）**；`TTY`/`AHCI`/`PCI`/`ACPI` 必留，`DRM`（桌面圖形）只用純文字時可拔 |
| **`fs/`（`VFS`/`ext4`/`jbd2`）** | `VFS` 是檔案系統總管；`ext4` 是 Ubuntu 預設磁碟格式；`jbd2` 是斷電保護日誌 | 根目錄在上面，**不能拔** |
| **`kernel/` + `mm/` + `arch/x86/`** | 管 CPU 排程、記憶體分配、x86 開機與中斷 | 核心心臟，**不能拔** |
| **`.rodata` / `KALLSYMS` / `PRINTK`** | 唯讀資料區；`KALLSYMS` 是函式名稱對照表（當機印堆疊用）；`PRINTK` 是核心的 `printf` | `KALLSYMS` 確認能穩開機後可拔；`PRINTK` 不建議拔（出錯會變全黑沒字） |
| **`CONFIG_BUG` / `CONFIG_SMP`** | `BUG` 是核心自我檢查斷言；`SMP` 是多核心支援（VM 只給 1 顆 CPU 才關） | 視 VM CPU 數與穩定度決定 |
| **Clang + ThinLTO + `-Oz` / `XZ`** | 比 GCC `-Os` 更激進的跨檔案死碼刪除編譯，加上最高壓縮率 `XZ` / `LZMA` | 進階壓縮用，不用改 Kernel 原始碼 |

---

## 2. 五大 Shell 功能在 Kernel 端對應的機制

### 2.1 單一命令（`sleep 1`）

- **`mysh.c` 做法**：`fork()` 生出子行程 → 子行程呼叫 `execvp()` 換成目標程式 → 父行程呼叫 `waitpid()` 等待結束。
- **Kernel 端運作**：
  1. **`fork()` → `sys_clone`**：Kernel 配置一個新的 `task_struct`（行程控制塊），複製父行程的檔案描述符表與位址空間資訊，並使用 **Copy-on-Write（寫入時複製）** 技術，只有真正寫入記憶體時才複製實體分頁，速度極快。
  2. **`execvp()` → `sys_execve`**：Kernel 讀取執行檔標頭，交給 **ELF 載入器（`binfmt_elf`）** 清空舊的虛擬記憶體映像（`mm_struct`），重新映射新程式的 `.text` / `.data` 與動態連結器，然後從新程式的進入點開始執行。
- **Kernel 編譯必留設定**：
  - `CONFIG_BINFMT_ELF=y`（執行 Linux 標準 ELF 執行檔）
  - `CONFIG_BINFMT_SCRIPT=y`（執行 `#!/bin/sh` 等腳本）

---

### 2.2 兩段管線（`ls -al | head -n 1`）

- **`mysh.c` 做法**：先 `pipe(fd)` 取得 `fd[0]`（讀）與 `fd[1]`（寫）→ 分別 `fork()` 兩個子行程 → 用 `dup2()` 把左邊 `stdout` 接到 `fd[1]`、右邊 `stdin` 接到 `fd[0]` → **父行程與子行程都要關掉不需要的管線端點**。
- **Kernel 端運作**：
  - **`pipe()` → `pipefs`**：Kernel 在記憶體裡建立一個不佔硬碟空間的匿名管線節點（`struct pipe_inode_info`），內部是一個環形緩衝區（ring buffer）與兩個等待佇列（waitqueue）。
  - **阻塞與喚醒**：緩衝區寫滿時，Kernel 讓左邊行程睡眠等待；緩衝區空時，讓右邊行程睡眠等待。
  - **EOF 引用計數（關鍵）**：Kernel 會統計「還有幾個 fd 握著寫端 `fd[1]`」。**只要父行程忘記 `close(fd[1])`，寫端引用計數就不會歸零**，Kernel 就不會對右邊的 `head` 送出 EOF，整個管線就會永遠卡死。

---

### 2.3 輸入與輸出重導向（`ls > file`、`cat < file`）

- **`mysh.c` 做法**：在 `fork()` 之後、`execvp()` 之前，呼叫 `open()` 取得新 `fd`，再用 `dup2(fd, 0)` 或 `dup2(fd, 1)` 覆蓋標準輸入/輸出，最後 `close(fd)`。
- **Kernel 端運作**：
  - 每個行程在 Kernel 裡都有一份 `files_struct`（內含 `fdtable` 陣列）。索引 `0`、`1`、`2` 預設指向終端機的 `struct file`。
  - **`dup2(fd, 1)` 的本質**：Kernel 單純把 `fdtable[1]` 的指標改指向 `fdtable[fd]` 所指的同一個 `struct file`（並將該檔案的引用計數 `f_count` 加 1）。之後新程式只要往 `1` 號寫資料，Kernel 的 **VFS（虛擬檔案系統）** 就會寫進對應的檔案與 Page Cache。
- **Kernel 編譯必留設定**：
  - `CONFIG_EXT4_FS=y`（或你根目錄使用的檔案系統）
  - 磁碟控制器驅動：VirtualBox 常見 `CONFIG_SATA_AHCI` / `CONFIG_BLK_DEV_SD`；KVM/QEMU 常見 `CONFIG_VIRTIO_BLK`

---

### 2.4 背景執行與殭屍回收（`sleep 1 &`）

- **`mysh.c` 做法**：偵測結尾 `&` 後，父行程不呼叫阻塞的 `waitpid(pid, NULL, 0)`，而是每次回到提示字元前呼叫 `reap_zombies()`（`while (waitpid(-1, NULL, WNOHANG) > 0);`）。
- **Kernel 端運作**：
  - 子行程結束時，Kernel 會釋放它的記憶體與開啟檔案，但**刻意保留 `task_struct` 與結束狀態碼（exit status）**，把行程標記為 `EXIT_ZOMBIE`，同時發送 `SIGCHLD` 信號通知父行程。
  - `waitpid(..., WNOHANG)` 對應 Kernel 的 `sys_wait4`：檢查是否有子行程處於 `EXIT_ZOMBIE`；若有就取回狀態並徹底釋放 `task_struct`，若無則立刻回傳 `0` 不阻塞。

---

### 2.5 信號保護與自訂內建指令（`SIGINT`、`cd`、`mypid`、`mytime`）

| Shell 功能 | `mysh.c` 做法 | Kernel 端實際行為 |
|---|---|---|
| **Ctrl-C 不殺 shell** | 父行程 `signal(SIGINT, SIG_IGN)`，子行程 `signal(SIGINT, SIG_DFL)` | Kernel 在 `task_struct->sighand` 紀錄信號處理方式。`SIG_IGN` 會跨 `execve` 保留，所以子行程必須手動還原成 `SIG_DFL`，否則無法用 Ctrl-C 中斷 `sleep 100`。 |
| **`cd <dir>`** | `fork` 前攔截，呼叫 `chdir()` | `sys_chdir` 直接修改當前行程 `fs_struct->pwd` 指標。若放進子行程執行，只會改到子行程自己的 `fs_struct`，父行程毫無變化。 |
| **`mypid`** | `getpid()` | `sys_getpid` 直接讀取 `current->tgid`。 |
| **`mytime`** | `time()` + `ctime()` | Kernel Timekeeping 子系統提供 `ktime_get_real_seconds()`。 |

---

## 3. Ubuntu Kernel 重新編譯與瘦身實戰

以下步驟對應作業第 1 題與結報第 1–2 項（以 Ubuntu 22.04 / 24.04 VM 為例）：

### 步驟 1：安裝編譯依賴套件
```bash
sudo apt-get update
sudo apt-get install -y build-essential libncurses-dev bison flex \
    libssl-dev libelf-dev bc dwarves zstd git
```

### 步驟 2：取得 Kernel 原始碼與複製現有設定
```bash
# 查看目前核心版本（例如 5.15.0-xxx-generic 或 6.8.0-xxx-generic）
uname -r

# 取得 Ubuntu 官方 kernel source（或從 kernel.org 下載對應版本 tarball）
apt-get source linux-image-unsigned-$(uname -r)
cd linux-*/

# 複製目前系統確定能開機的 .config
cp /boot/config-$(uname -r) .config
```

### 步驟 3：套用 `localmodconfig` 與最小瘦身設定
```bash
# 1. 只保留目前 VM 實際有載入的模組（最安全，大幅縮小 /lib/modules 與編譯時間）
make localmodconfig

# 2. 設定學號後綴（例如學號 s1134568）
scripts/config --set-str CONFIG_LOCALVERSION "-s1134568"

# 3. 關閉除錯符號（否則編譯產物與模組會暴肥數 GB）
scripts/config --disable CONFIG_DEBUG_INFO
scripts/config --enable CONFIG_DEBUG_INFO_NONE
scripts/config --disable CONFIG_SYSTEM_TRUSTED_KEYS
scripts/config --disable CONFIG_SYSTEM_REVOCATION_KEYS

# 4. （可選）改用 XZ 壓縮縮小 vmlinuz 體積
scripts/config --enable CONFIG_KERNEL_XZ

# 5. 進入選單檢查（確認 ext4、AHCI/VirtIO 磁碟、網卡都還在）
make menuconfig
```

### 步驟 4：編譯、安裝與驗證
```bash
# 開始編譯（使用全部 CPU 核心）
make -j$(nproc)

# 安裝核心模組與核心映像檔（會自動更新 initramfs 與 GRUB）
sudo make modules_install
sudo make install

# 重新開機後驗證版本號是否出現學號後綴
sudo reboot
uname -a
```

### 步驟 5：極限瘦身（拔掉編進本體的肥大子系統，挑戰 2–4 MB）

`make localmodconfig` 只會拔掉「未載入的 `.ko` 外部模組」，但 Ubuntu 原版 `.config` 裡還有大量**直接編進 Kernel 本體（`=y`）**的功能。在確定第一版能正常開機後，可用以下指令進一步瘦身（先看懂每一類在拔什麼，再執行）：

| 拔除項目 | 它原本做什麼？ | 為什麼比賽 VM 可以拔？ |
|---|---|---|
| `CC_OPTIMIZE_FOR_SIZE` / `KERNEL_XZ` | 編譯器體積優先 + XZ 壓縮 | 犧牲一點開機解壓速度，換取最小 `vmlinuz` |
| `BPF_SYSCALL` / `FTRACE` / `KPROBES` / `PERF_EVENTS` | 核心追蹤、效能分析、eBPF 監控 | 跑 `mysh` 與一般指令完全用不到，體積卻非常大 |
| `SOUND` / `MEDIA_SUPPORT` / `WIRELESS` / `BT` | 音效卡、攝影機、Wi-Fi、藍牙 | VM 走虛擬有線網路與終端機，不需要這些硬體 |
| `BTRFS` / `XFS` / `F2FS` / `NTFS3` / `NFS` / `CIFS` | 其他廠牌或網路檔案系統 | Ubuntu 根目錄只要留 `ext4`（+ `proc`/`sysfs`/`tmpfs`） |
| `NETFILTER` / `KVM` / `XEN` / `HYPERV` / `IA32_EMULATION` | 防火牆、巢狀虛擬化、32 位元舊程式相容 | 單純跑 Ubuntu 64-bit 與 `mysh` 不需要 |
| `DRM`（選配，極限用） | 圖形顯示卡驅動子系統 | **只在純文字 tty 跑 `mysh`、不開桌面 GUI 時才關** |

```bash
# 1. 體積優先編譯 + XZ 最高壓縮
scripts/config --enable  CONFIG_CC_OPTIMIZE_FOR_SIZE
scripts/config --enable  CONFIG_KERNEL_XZ
scripts/config --disable CONFIG_DEBUG_KERNEL

# 2. 拔掉追蹤、eBPF、Profiling
scripts/config --disable CONFIG_BPF_SYSCALL
scripts/config --disable CONFIG_BPF_JIT
scripts/config --disable CONFIG_FTRACE
scripts/config --disable CONFIG_KPROBES
scripts/config --disable CONFIG_PERF_EVENTS

# 3. 拔掉音效、多媒體、無線網路、藍牙
scripts/config --disable CONFIG_SOUND
scripts/config --disable CONFIG_SND
scripts/config --disable CONFIG_MEDIA_SUPPORT
scripts/config --disable CONFIG_WIRELESS
scripts/config --disable CONFIG_CFG80211
scripts/config --disable CONFIG_MAC80211
scripts/config --disable CONFIG_BT

# 4. 拔掉多餘檔案系統（只留 ext4 / proc / sysfs / tmpfs / devtmpfs）
scripts/config --disable CONFIG_BTRFS_FS
scripts/config --disable CONFIG_XFS_FS
scripts/config --disable CONFIG_F2FS_FS
scripts/config --disable CONFIG_NTFS3_FS
scripts/config --disable CONFIG_NFS_FS
scripts/config --disable CONFIG_CIFS
scripts/config --disable CONFIG_FUSE_FS

# 5. 拔掉防火牆與額外虛擬化/相容層
scripts/config --disable CONFIG_NETFILTER
scripts/config --disable CONFIG_KVM
scripts/config --disable CONFIG_XEN
scripts/config --disable CONFIG_HYPERV
scripts/config --disable CONFIG_IA32_EMULATION

# 6. （極限選項）不進桌面 GUI、只進純文字 tty 才取消註解這行
# scripts/config --disable CONFIG_DRM

# 7. 重新整理相依性（套用後必跑）
make olddefconfig
```

> **Ubuntu 絕對不能砍的 4 個地雷（砍了 `systemd` 會卡死在開機畫面）**：  
> 1. `CONFIG_CGROUPS=y`（`systemd` 管理服務與資源的基礎）  
> 2. `CONFIG_DEVTMPFS=y` 與 `CONFIG_DEVTMPFS_MOUNT=y`（開機自動掛載 `/dev` 裝置節點）  
> 3. `CONFIG_INOTIFY_USER=y`（檔案事件監聽，`systemd` 與 `udev` 必備）  
> 4. `CONFIG_UNIX=y`（Unix Domain Socket，系統內部服務通訊必備）

### 步驟 6：蒐集結報分析數據與期末報告寫法（對應報告第 1–4 項）
```bash
# 1. 比較原版 vs 新版 vmlinuz 檔案大小
ls -lh /boot/vmlinuz-*

# 2. 比較原版 vs 新版外部模組資料夾大小
du -sh /lib/modules/*

# 3. 觀察硬碟與記憶體使用量
df -h /boot /
free -m

# 4. 列出目前載入的模組（對照原版，說明拔除了哪些）
lsmod
```

**期末報告 4 大段落建議呈現方式**：
1. **移除了哪些模組／子系統**：說明先用 `localmodconfig` 砍掉未使用的外部模組，再手動關閉 `BPF`、`FTRACE`、`Sound`、`Wireless`、`BT`、多餘檔案系統等。
2. **數據對比分析**：用表格列出原版 vs 瘦身後的 `vmlinuz` 大小、`/lib/modules` 大小、`df -h` 與 `free -m` 記憶體用量，並附上 `uname -a` 學號截圖。
3. **Shell 功能說明與實測**：依序展示單一命令、兩段管線、重導向、背景執行與 7 個自訂指令的執行截圖，並對照第 2 章說明用到的系統呼叫。
4. **專題心得**：整理實作時真正學到的核心觀念（例如：`fork + exec` 分離的原因、`pipe` 沒關端點會卡死、`WNOHANG` 收殭屍，以及關閉 `CONFIG_DEBUG_INFO` 對磁碟空間的巨大影響）。

### 步驟 7：參考案例比較 —— `10maurycy10/tinyroot`（688 KB 極限核心做法）

GitHub 上的 `10maurycy10/tinyroot` 展示了一個極端迷你的 64-bit Linux（Kernel **688 KB** + 靜態 BusyBox **200 KB** = 整個可開機 ISO 約 **1.1 MB**）。它跟我們 Ubuntu 瘦身的差異如下：

| 比較項目 | `tinyroot` 做法 | 本專題（Ubuntu VM 重編） |
|---|---|---|
| **設定起點** | `make tinyconfig`（全部從零開始，只勾 9 個選項） | `localmodconfig`（從能開機的環境往下砍） |
| **磁碟與檔案系統** | **沒有 `ext4`、沒有硬碟驅動**，整個系統只跑在記憶體 `initramfs` | **必須保留 `ext4` + `AHCI`/`VirtIO`**，才能從 Ubuntu 虛擬硬碟開機 |
| **Init 系統** | 自己寫 3 行 `/init` 直接開 `/bin/sh`，沒有 `systemd` | 正常 Ubuntu 開機（需保留 `CGROUPS`、`DEVTMPFS`、`INOTIFY_USER`、`UNIX`） |
| **對我們的啟發** | 如果時間充裕，可以反過來從 `make tinyconfig` 出發，只把 Ubuntu 開機所需的 `ext4` + 磁碟 + `systemd` 4 地雷 + `ELF/Script` + `TTY` 逐一加回去，有機會壓到 **2 MB 左右**；但若要穩妥交作業，從 `localmodconfig` 往下砍最安全。 | — |

### 步驟 8：從 `make tinyconfig` 出發的「正向加法」實戰（路線 A vs 路線 B）

#### 路線 A：Ubuntu 正常開機極限版（目標 `vmlinuz` 約 1.8 – 2.5 MB）
從全空設定出發，只加回 Ubuntu 虛擬硬碟開機與 `systemd` 所需的最小集合：

```bash
make ARCH=x86_64 tinyconfig

# 1. 64 位元 + 體積優先 + XZ 壓縮 + 基本開機訊息
scripts/config --enable CONFIG_64BIT
scripts/config --enable CONFIG_CC_OPTIMIZE_FOR_SIZE
scripts/config --enable CONFIG_KERNEL_XZ
scripts/config --enable CONFIG_PRINTK

# 2. 執行檔格式 + initramfs
scripts/config --enable CONFIG_BINFMT_ELF
scripts/config --enable CONFIG_BINFMT_SCRIPT
scripts/config --enable CONFIG_BLK_DEV_INITRD
scripts/config --enable CONFIG_RD_GZIP
scripts/config --enable CONFIG_RD_ZSTD

# 3. 純文字終端機與畫面輸出
scripts/config --enable CONFIG_TTY
scripts/config --enable CONFIG_VT
scripts/config --enable CONFIG_VT_CONSOLE
scripts/config --enable CONFIG_UNIX98_PTYS
scripts/config --enable CONFIG_VGA_CONSOLE
scripts/config --enable CONFIG_FB
scripts/config --enable CONFIG_FB_SIMPLE

# 4. 虛擬硬碟與 ext4 檔案系統（VirtualBox 常見 SATA AHCI；KVM 可改開 VIRTIO_BLK）
scripts/config --enable CONFIG_PCI
scripts/config --enable CONFIG_ACPI
scripts/config --enable CONFIG_BLOCK
scripts/config --enable CONFIG_SCSI
scripts/config --enable CONFIG_BLK_DEV_SD
scripts/config --enable CONFIG_ATA
scripts/config --enable CONFIG_SATA_AHCI
scripts/config --enable CONFIG_EXT4_FS

# 5. Ubuntu systemd 開機必備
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

# 6. 設定學號版本號、補齊相依並編譯
scripts/config --set-str CONFIG_LOCALVERSION "-s1134568"
make olddefconfig
make -j$(nproc) bzImage
```

#### 路線 B：挑戰 1 MB 以下極限（`tinyconfig` + `mysh` 靜態 `/init` 實測紀錄）
若只留第 1、2、3 步（加上 `CONFIG_SERIAL_8250` 與 `CONFIG_SERIAL_8250_CONSOLE`、`CONFIG_PROC_FS`、`CONFIG_SYSFS`，不加 `ext4`、磁碟與 `systemd`），在本地 WSL（22 核 `x86_64`）以 **Linux 6.6.63** 實際編譯測試結果如下：
- **編譯時間**：`43.68 秒`（`make -j22 bzImage`）
- **`arch/x86/boot/bzImage` 大小**：**`861 KB`**
- **`vmlinux` 未壓縮區段（`size vmlinux`）**：`text = 4,341,700 B`、`data = 1,441,680 B`、`bss = 901,120 B`（合計約 6.37 MB）

把 `mysh.c` 靜態編譯成 `/init` 並打包 `initramfs`，即可用 QEMU 直接開機進入 `mysh>`：
```bash
mkdir -p rootfs/dev rootfs/proc rootfs/sys
gcc -std=gnu11 -Os -static -s -o rootfs/init mysh.c
(cd rootfs && find . | cpio -H newc -o | gzip > ../initramfs.cpio.gz)
qemu-system-x86_64 -kernel arch/x86/boot/bzImage -initrd initramfs.cpio.gz \
  -append "console=ttyS0 quiet" -nographic -no-reboot
```

---

## 4. 本地編譯與測試 `mysh` 快速指令（WSL）

```bash
cd /mnt/c/Users/Richuannnn/shell-lab
gcc -std=gnu11 -Wall -Wextra -Wunused -o mysh mysh.c
printf 'echo hello\nls -al | head -n 1\nls > /tmp/o\ncat < /tmp/o\ncalc 2 + 3\nexit\n' | ./mysh
```
