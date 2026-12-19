#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <ctype.h>

#define MAXTOK 128
#define HISTLEN 10
#define MAXBG 64

extern char **environ;
static char *history[HISTLEN];
static int hist_count;
static pid_t bg_pids[MAXBG];
static int bg_count;

/* ---------------- 工具函式 ---------------- */

static void remember(const char *line)
{
    if (hist_count == HISTLEN) {
        free(history[0]);
        for (int i = 1; i < HISTLEN; i++)
            history[i - 1] = history[i];
        hist_count--;
    }
    history[hist_count++] = strdup(line);
}

static int tokenize(char *line, char **tok)
{
    int n = 0;
    char *p = line;
    while (*p) {
        while (*p == ' ' || *p == '\t')
            *p++ = '\0';
        if (*p == '\0')
            break;
        if (n < MAXTOK)
            tok[n++] = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
    }
    return n;
}

/* 把 < > >> 從 token 陣列裡抽出來，回傳清乾淨的 argv */
static int parse_redirects(char **tok, int n, char **argv,
                           char **in_file, char **out_file, int *append)
{
    int m = 0;
    *in_file = NULL;
    *out_file = NULL;
    *append = 0;

    for (int i = 0; i < n; i++) {
        if (strcmp(tok[i], "<") == 0 && i + 1 < n)
            *in_file = tok[++i];
        else if (strcmp(tok[i], ">") == 0 && i + 1 < n)
            *out_file = tok[++i];
        else if (strcmp(tok[i], ">>") == 0 && i + 1 < n) {
            *out_file = tok[++i];
            *append = 1;
        } else
            argv[m++] = tok[i];
    }
    argv[m] = NULL;
    return m;
}

static void apply_redirects(const char *in_file, const char *out_file, int append)
{
    if (in_file) {
        int fd = open(in_file, O_RDONLY);
        if (fd < 0) {
            perror("open(in)");
            _exit(1);
        }
        dup2(fd, 0);
        close(fd);
    }
    if (out_file) {
        int flags = O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC);
        int fd = open(out_file, flags, 0644);
        if (fd < 0) {
            perror("open(out)");
            _exit(1);
        }
        dup2(fd, 1);
        close(fd);
    }
}

static void track_bg(pid_t pid)
{
    if (pid > 0 && bg_count < MAXBG)
        bg_pids[bg_count++] = pid;
}

static void reap_zombies(void)
{
    pid_t p;
    while ((p = waitpid(-1, NULL, WNOHANG)) > 0) {
        for (int i = 0; i < bg_count; i++) {
            if (bg_pids[i] == p) {
                bg_pids[i] = bg_pids[--bg_count];
                break;
            }
        }
    }
}

static void search_dir(const char *dir, const char *kw)
{
    DIR *d = opendir(dir);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char path[1024];
        if (strcmp(dir, "/") == 0)
            snprintf(path, sizeof path, "/%s", e->d_name);
        else
            snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (strcmp(path, "/proc") == 0 || strcmp(path, "/sys") == 0)
            continue;
        if (strstr(e->d_name, kw))
            printf("%s\n", path);
        struct stat st;
        if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode))
            search_dir(path, kw);
    }
    closedir(d);
}

/* ---------------- 自訂內建指令（第 6 課） ---------------- */

static int builtin(char **argv, int argc)
{
    if (strcmp(argv[0], "cd") == 0) {
        const char *dir = argc > 1 ? argv[1] : getenv("HOME");
        if (!dir)
            dir = "/";
        if (chdir(dir) < 0)
            perror("cd");
        return 1;
    }
    if (strcmp(argv[0], "exit") == 0)
        exit(0);
    if (strcmp(argv[0], "mypid") == 0) {
        printf("mysh PID = %d\n", getpid());
        return 1;
    }
    if (strcmp(argv[0], "myhelp") == 0) {
        printf("Builtins: cd pwd es which clear export unset jobs exit mypid myhelp mytime hist calc\n");
        printf("History: !!  r  !N\n");
        printf("External: any executable in PATH\n");
        return 1;
    }
    if (strcmp(argv[0], "clear") == 0 || strcmp(argv[0], "cls") == 0) {
        printf("\033[H\033[2J");
        fflush(stdout);
        return 1;
    }
    if (strcmp(argv[0], "which") == 0) {
        if (argc < 2) {
            printf("用法：which <指令>\n");
            return 1;
        }
        const char *path = getenv("PATH");
        if (!path)
            return 1;
        char *copy = strdup(path), *save = NULL;
        for (char *dir = strtok_r(copy, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
            char full[1024];
            snprintf(full, sizeof full, "%s/%s", dir, argv[1]);
            if (access(full, X_OK) == 0) {
                printf("%s\n", full);
                free(copy);
                return 1;
            }
        }
        free(copy);
        fprintf(stderr, "%s: not found\n", argv[1]);
        return 1;
    }
    if (strcmp(argv[0], "export") == 0) {
        if (argc < 2) {
            for (char **e = environ; *e; e++)
                printf("%s\n", *e);
            return 1;
        }
        char *eq = strchr(argv[1], '=');
        if (eq) {
            *eq = '\0';
            setenv(argv[1], eq + 1, 1);
            *eq = '=';
        } else {
            fprintf(stderr, "用法：export KEY=VALUE\n");
        }
        return 1;
    }
    if (strcmp(argv[0], "unset") == 0) {
        if (argc >= 2)
            unsetenv(argv[1]);
        return 1;
    }
    if (strcmp(argv[0], "jobs") == 0) {
        for (int i = 0; i < bg_count; i++)
            printf("[%d] PID %d running\n", i + 1, bg_pids[i]);
        if (bg_count == 0)
            printf("無背景執行中的工作\n");
        return 1;
    }
    if (strcmp(argv[0], "pwd") == 0) {
        char cwd[1024];
        if (getcwd(cwd, sizeof cwd))
            printf("%s\n", cwd);
        else
            perror("pwd");
        return 1;
    }
    if (strcmp(argv[0], "es") == 0) {
        if (argc < 2) {
            printf("用法：es <關鍵字> [起始路徑]\n");
            return 1;
        }
        search_dir(argc > 2 ? argv[2] : ".", argv[1]);
        return 1;
    }
    if (strcmp(argv[0], "mytime") == 0) {
        time_t t = time(NULL);
        printf("%s", ctime(&t));
        return 1;
    }
    if (strcmp(argv[0], "hist") == 0) {
        for (int i = 0; i < hist_count; i++)
            printf("%3d  %s\n", i + 1, history[i]);
        return 1;
    }
    if (strcmp(argv[0], "calc") == 0) {
        if (argc != 4) {
            printf("用法：calc <數字> <+ - * /> <數字>\n");
            return 1;
        }
        long a = atol(argv[1]), b = atol(argv[3]);
        char op = argv[2][0];
        long r = 0;
        switch (op) {
        case '+': r = a + b; break;
        case '-': r = a - b; break;
        case '*': r = a * b; break;
        case '/':
            if (b == 0) { printf("除以零\n"); return 1; }
            r = a / b;
            break;
        default:
            printf("不支援的運算子：%c\n", op);
            return 1;
        }
        printf("%ld\n", r);
        return 1;
    }
    return 0;
}

/* ---------------- 執行單一命令（第 1+2+3+6 課） ---------------- */

static void run_single(char **tok, int n, int background)
{
    char *argv[MAXTOK], *in_file, *out_file;
    int append;

    int argc = parse_redirects(tok, n, argv, &in_file, &out_file, &append);
    if (argv[0] == NULL)
        return;

    if (builtin(argv, argc))
        return;

    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGINT, SIG_DFL);        /* 小孩的 Ctrl-C 要能用 */
        apply_redirects(in_file, out_file, append);
        execvp(argv[0], argv);
        fprintf(stderr, "mysh: exec 失敗：%s\n", argv[0]);
        _exit(127);
    }
    if (!background)
        waitpid(pid, NULL, 0);
    else {
        track_bg(pid);
        printf("[背景] PID %d\n", pid);
    }
}

/* ---------------- 執行兩段管線（第 4 課） ---------------- */

static void run_pipe(char **tok, int n, int pipe_idx, int background)
{
    char *lav[MAXTOK], *rav[MAXTOK], *li, *lo, *ri, *ro;
    int lapp, rapp;

    int nl = parse_redirects(tok, pipe_idx, lav, &li, &lo, &lapp);
    int nr = parse_redirects(tok + pipe_idx + 1, n - pipe_idx - 1,
                             rav, &ri, &ro, &rapp);

    if (nl == 0 || nr == 0) {
        fprintf(stderr, "mysh: 管線用法錯誤\n");
        return;
    }
    if (builtin(lav, nl)) {
        run_single(tok + pipe_idx + 1, n - pipe_idx - 1, background);
        return;
    }

    int fd[2];
    if (pipe(fd) < 0) {
        perror("pipe");
        return;
    }

    /* 左邊：輸出接水管寫端；若它自己又有 >，蓋掉水管 */
    pid_t p1 = fork();
    if (p1 == 0) {
        signal(SIGINT, SIG_DFL);
        dup2(fd[1], 1);
        close(fd[0]);
        close(fd[1]);
        apply_redirects(li, lo, lapp);
        execvp(lav[0], lav);
        fprintf(stderr, "mysh: exec 失敗：%s\n", lav[0]);
        _exit(127);
    }

    /* 右邊：從水管讀端讀；若它自己又有 < 或 >，照順序蓋掉 */
    pid_t p2 = fork();
    if (p2 == 0) {
        signal(SIGINT, SIG_DFL);
        dup2(fd[0], 0);
        close(fd[1]);
        close(fd[0]);
        apply_redirects(ri, ro, rapp);
        execvp(rav[0], rav);
        fprintf(stderr, "mysh: exec 失敗：%s\n", rav[0]);
        _exit(127);
    }

    /* 本尊必須關掉兩端，否則右邊等不到 EOF 會卡死 */
    close(fd[0]);
    close(fd[1]);

    if (!background) {
        waitpid(p1, NULL, 0);
        waitpid(p2, NULL, 0);
    } else {
        track_bg(p1);
        track_bg(p2);
        printf("[背景] PID %d %d\n", p1, p2);
    }
}

/* ---------------- 主迴圈 ---------------- */

int main(void)
{
    char line[4096];
    char *tok[MAXTOK];

    signal(SIGINT, SIG_IGN);       /* 保護 shell 自己不被 Ctrl-C 殺掉 */

    while (1) {
        reap_zombies();

        char host[128] = "ubuntu", cwd[1024] = "/";
        const char *user = getenv("USER");
        if (!user || !*user)
            user = "s1134568";
        if (gethostname(host, sizeof host) != 0 || !*host || strcmp(host, "(none)") == 0)
            strcpy(host, "ubuntu");
        if (!getcwd(cwd, sizeof cwd))
            strcpy(cwd, "/");
        printf("[mysh] %s@%s:%s$ ", user, host, cwd);
        fflush(stdout);

        if (!fgets(line, sizeof line, stdin))
            break;

        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '\0')
            continue;

        if (strcmp(line, "!!") == 0 || strcmp(line, "r") == 0) {
            if (hist_count == 0) {
                printf("沒有上一條指令\n");
                continue;
            }
            snprintf(line, sizeof line, "%s", history[hist_count - 1]);
            printf("%s\n", line);
        } else if (line[0] == '!' && isdigit((unsigned char)line[1])) {
            int idx = atoi(line + 1) - 1;
            if (idx < 0 || idx >= hist_count) {
                printf("無效的歷史編號：%s\n", line);
                continue;
            }
            snprintf(line, sizeof line, "%s", history[idx]);
            printf("%s\n", line);
        }

        remember(line);

        int background = 0;
        int n = tokenize(line, tok);
        if (n == 0)
            continue;
        if (strcmp(tok[n - 1], "&") == 0) {
            background = 1;
            n--;
            if (n == 0)
                continue;
        }

        int pipe_idx = -1;
        for (int i = 0; i < n; i++) {
            if (strcmp(tok[i], "|") == 0) {
                pipe_idx = i;
                break;
            }
        }

        if (pipe_idx < 0)
            run_single(tok, n, background);
        else
            run_pipe(tok, n, pipe_idx, background);
    }

    printf("\n");
    for (int i = 0; i < hist_count; i++)
        free(history[i]);
    return 0;
}
