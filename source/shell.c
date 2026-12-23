#include "screen.h"
#include "keyboard.h"
#include "shell.h"
#include "varstore.h"
#include "disk.h"
#include "version.h"
#include "basic.h"

#define NULL 0

#define MAX_CMD_LEN 256
#define MAX_PATH 256
#define HISTORY_SIZE 16
#define STORAGE_SECTOR_SIZE 512
#define STORAGE_TOTAL_SECTORS 4096
#define STORAGE_TOTAL_BYTES (STORAGE_SECTOR_SIZE * STORAGE_TOTAL_SECTORS)

// ---------- Global state ----------
static char cmd_buf[MAX_CMD_LEN];
static int cmd_pos = 0;
static char cwd[MAX_PATH] = {0};

// ---------- string helpers ----------
static int strcmp(const char *s1, const char *s2) {
    while (*s1 && *s2 && *s1 == *s2) { s1++; s2++; }
    return *s1 - *s2;
}

static int strncmp(const char *s1, const char *s2, int n) {
    while (n-- && *s1 && *s2 && *s1 == *s2) { s1++; s2++; }
    if (n == -1) return 0;
    return *s1 - *s2;
}

static int strlen(const char *s) {
    int len = 0;
    while (*s++) len++;
    return len;
}

static void strcpy(char *dst, const char *src) {
    while (*src) *dst++ = *src++;
    *dst = '\0';
}

static void strcat(char *dst, const char *src) {
    while (*dst) dst++;
    strcpy(dst, src);
}

static char* strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    return NULL;
}

static int parse_three_ints(const char *str, int *a, int *b, int *c) {
    while (*str == ' ') str++;
    if (*str < '0' || *str > '9') return 0;
    *a = 0;
    while (*str >= '0' && *str <= '9') { *a = *a * 10 + (*str - '0'); str++; }
    while (*str == ' ') str++;
    if (*str < '0' || *str > '9') return 0;
    *b = 0;
    while (*str >= '0' && *str <= '9') { *b = *b * 10 + (*str - '0'); str++; }
    while (*str == ' ') str++;
    if (*str < '0' || *str > '9') return 0;
    *c = 0;
    while (*str >= '0' && *str <= '9') { *c = *c * 10 + (*str - '0'); str++; }
    return 1;
}

static void int_to_str(int num, char *out) {
    int i = 0;
    if (num == 0) {
        out[0] = '0';
        out[1] = '\0';
        return;
    }
    char tmp[12];
    int j = 0;
    while (num) {
        tmp[j++] = '0' + (num % 10);
        num /= 10;
    }
    while (j--) {
        out[i++] = tmp[j];
    }
    out[i] = '\0';
}

// ---------- Built-in commands for tab completion ----------
static const char *builtin_commands[] = {
    "say", "sv", "delv", "version", "help", "cl", "clear",
    "ld", "fd", "qw", "md", "rem", "remd", "yremd",
    "size", "reboot", "shutdown", "rooted", "ed", "runB", "basicHow", NULL
};

// ---------- history ----------
static char history[HISTORY_SIZE][MAX_CMD_LEN];
static int history_count = 0;
static int history_pos = 0;

static void history_add(const char *cmd) {
    if (cmd[0] == '\0') return;
    if (history_count == HISTORY_SIZE) {
        for (int i = 1; i < HISTORY_SIZE; i++) {
            strcpy(history[i-1], history[i]);
        }
        history_count = HISTORY_SIZE - 1;
    }
    strcpy(history[history_count], cmd);
    history_count++;
    history_pos = history_count;
}

static const char* history_prev(void) {
    if (history_pos > 0) {
        history_pos--;
        return history[history_pos];
    }
    return NULL;
}

static const char* history_next(void) {
    if (history_pos < history_count - 1) {
        history_pos++;
        return history[history_pos];
    }
    return NULL;
}

// ---------- I/O helpers ----------
static inline void outw(unsigned short port, unsigned short val) {
    asm volatile ("outw %0, %1" : : "a"(val), "d"(port));
}
static inline void outb(unsigned short port, unsigned char val) {
    asm volatile ("outb %0, %1" : : "a"(val), "d"(port));
}

// ---------- path helpers ----------
static void normalize_path(char *out, const char *cwd, const char *input) {
    char full[MAX_PATH];
    if (input[0] == '/') {
        strcpy(full, input);
    } else {
        if (cwd[0] != '\0') {
            strcpy(full, cwd);
            strcat(full, "/");
        } else {
            full[0] = '\0';
        }
        strcat(full, input);
    }

    static char components[64][MAX_PATH];
    int count = 0;
    char *p = full;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;

        char *start = p;
        while (*p && *p != '/') p++;
        int len = p - start;

        int i;
        for (i = 0; i < len && i < MAX_PATH-1; i++) {
            components[count][i] = start[i];
        }
        components[count][i] = '\0';

        if (len == 1 && components[count][0] == '.') {
            // ignore
        } else if (len == 2 && components[count][0] == '.' && components[count][1] == '.') {
            if (count > 0) count--;
        } else {
            count++;
        }
    }

    out[0] = '\0';
    for (int i = 0; i < count; i++) {
        if (i > 0) strcat(out, "/");
        strcat(out, components[i]);
    }
}

static int is_dir(const char *path) {
    if (path[0] == '\0') return 1;
    char key[MAX_PATH + 8];
    strcpy(key, "DIR:");
    strcat(key, path);
    return varstore_get(key) != NULL;
}

static int is_empty_dir(const char *path) {
    int len = strlen(path);
    for (int i = 0; i < MAX_VARS; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;
        const char *real = name;
        if (strncmp(name, "DIR:", 4) == 0) real = name + 4;
        if (strncmp(real, path, len) == 0 && real[len] == '/') {
            return 0;
        }
    }
    return 1;
}

static void delete_all_entries_under(const char *path) {
    int len = strlen(path);
    for (int i = 0; i < MAX_VARS; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;
        const char *real = name;
        if (strncmp(name, "DIR:", 4) == 0) real = name + 4;
        if (strncmp(real, path, len) == 0 && real[len] == '/') {
            varstore_delete(name);
        }
    }
}

// ---------- size helpers ----------
static void print_uint(unsigned int num) {
    char buf[16];
    int i = 0;
    if (num == 0) {
        screen_putchar('0');
        return;
    }
    while (num > 0) {
        buf[i++] = '0' + (num % 10);
        num /= 10;
    }
    while (i > 0) screen_putchar(buf[--i]);
}

static int is_hidden_entry(const char *name) {
    const char *base = name;
    const char *p = name;
    while (*p) {
        if (*p == '/') base = p + 1;
        p++;
    }
    return (base[0] == '_' && base[1] == '_') || base[0] == '.';
}

static int entry_under_dir(const char *real, const char *dir) {
    int dir_len = strlen(dir);
    if (dir_len == 0) return 1;
    return strncmp(real, dir, dir_len) == 0 && real[dir_len] == '/';
}

// Returns total file data bytes under dir (recursive), and fills hidden/count stats if given.
static unsigned int directory_size(const char *dir, unsigned int *hidden_bytes, int *file_count) {
    unsigned int total = 0;
    unsigned int hidden = 0;
    int count = 0;
    for (int i = 0; i < MAX_VARS; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;

        int is_dir_item = (strncmp(name, "DIR:", 4) == 0);
        const char *real = is_dir_item ? name + 4 : name;
        if (!entry_under_dir(real, dir)) continue;
        if (is_dir_item) continue;

        const char *val = varstore_get(name);
        unsigned int len = val ? (unsigned int)strlen(val) : 0;
        total += len;
        count++;
        if (is_hidden_entry(real)) hidden += len;
    }
    if (hidden_bytes) *hidden_bytes = hidden;
    if (file_count) *file_count = count;
    return total;
}

// Prints the size of every file under dir (recursive), optionally including hidden files.
static void print_file_sizes(const char *dir, int include_hidden) {
    int found = 0;
    for (int i = 0; i < MAX_VARS; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;
        if (strncmp(name, "DIR:", 4) == 0) continue;
        if (!entry_under_dir(name, dir)) continue;
        if (!include_hidden && is_hidden_entry(name)) continue;

        const char *val = varstore_get(name);
        unsigned int len = val ? (unsigned int)strlen(val) : 0;

        const char *p = name;
        while (*p) screen_putchar(*p++);
        const char *sep = ": ";
        while (*sep) screen_putchar(*sep++);
        print_uint(len);
        const char *b = " bytes\n";
        while (*b) screen_putchar(*b++);
        found = 1;
    }
    if (!found) {
        const char *msg = "(no files)\n";
        while (*msg) screen_putchar(*msg++);
    }
}

// ---------- directory listing ----------
static void list_directory(const char *dir) {
    int found = 0;
    int dir_len = strlen(dir);
    for (int i = 0; i < MAX_VARS; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;
        if (name[0] == '_' && name[1] == '_') continue; // skip internal

        int is_dir_item = 0;
        const char *display = name;
        if (strncmp(name, "DIR:", 4) == 0) {
            is_dir_item = 1;
            display = name + 4;
        }

        int match = 0;
        if (dir_len == 0) {
            if (strchr(display, '/') == NULL) match = 1;
        } else {
            if (strncmp(display, dir, dir_len) == 0 && display[dir_len] == '/') {
                const char *rem = display + dir_len + 1;
                if (strchr(rem, '/') == NULL) match = 1;
            }
        }
        if (!match) continue;

        const char *basename = display;
        if (dir_len > 0) basename += dir_len + 1;

        if (is_dir_item) {
            screen_putchar('[');
            while (*basename) screen_putchar(*basename++);
            screen_putchar(']');
        } else {
            while (*basename) screen_putchar(*basename++);
        }
        screen_putchar(' ');
        found = 1;
    }
    if (!found) {
        const char *msg = "(empty)";
        while (*msg) screen_putchar(*msg++);
    }
    screen_putchar('\n');
}

// ---------- prompt and redraw ----------
static int prompt_row = 0;
static int prompt_col = 0;

static void print_prompt(void) {
    const char *prompt = "Celestia";
    while (*prompt) screen_putchar(*prompt++);
    if (cwd[0] != '\0') {
        screen_putchar('/');
        const char *p = cwd;
        while (*p) screen_putchar(*p++);
    }
    screen_putchar(' ');
    screen_putchar('>');
    screen_putchar(' ');
    screen_get_cursor(&prompt_row, &prompt_col);
}

static void redraw_line(const char *input, int cursor_pos) {
    screen_clear_line(prompt_row);
    screen_set_cursor(prompt_row, 0);
    print_prompt();
    const char *p = input;
    while (*p) screen_putchar(*p++);
    screen_set_cursor(prompt_row, prompt_col + cursor_pos);
}

// ---------- tab completion ----------
static void complete_word(void) {
    if (cmd_pos == 0) return;

    int start = cmd_pos - 1;
    while (start > 0 && cmd_buf[start-1] != ' ') start--;
    char word[MAX_PATH];
    int len = cmd_pos - start;
    for (int i = 0; i < len; i++) word[i] = cmd_buf[start+i];
    word[len] = '\0';

    static char matches[64][MAX_PATH];
    int match_count = 0;
    int cwd_len = strlen(cwd);

    if (start == 0) {
        for (int i = 0; builtin_commands[i] != NULL; i++) {
            const char *cmd = builtin_commands[i];
            if (strncmp(cmd, word, len) == 0) {
                strcpy(matches[match_count], cmd);
                match_count++;
                if (match_count >= 64) break;
            }
        }
    }

    for (int i = 0; i < MAX_VARS && match_count < 64; i++) {
        const char *name = varstore_get_name(i);
        if (!name) continue;
        if (name[0] == '_' && name[1] == '_') continue;

        const char *real = name;
        if (strncmp(name, "DIR:", 4) == 0) real = name + 4;

        int under = 0;
        if (cwd_len == 0) {
            if (strchr(real, '/') == NULL) under = 1;
        } else {
            if (strncmp(real, cwd, cwd_len) == 0 && real[cwd_len] == '/') {
                const char *rem = real + cwd_len + 1;
                if (strchr(rem, '/') == NULL) under = 1;
            }
        }
        if (!under) continue;
        const char *basename = real;
        if (cwd_len > 0) basename += cwd_len + 1;
        if (strncmp(basename, word, len) == 0) {
            strcpy(matches[match_count], basename);
            match_count++;
        }
    }

    if (match_count == 0) {
        screen_putchar('\n');
        const char *msg = "No matches\n";
        while (*msg) screen_putchar(*msg++);
        redraw_line(cmd_buf, cmd_pos);
        return;
    } else if (match_count == 1) {
        char new_buf[MAX_CMD_LEN];
        int new_pos = 0;
        for (int i = 0; i < start; i++) new_buf[new_pos++] = cmd_buf[i];
        const char *m = matches[0];
        while (*m) new_buf[new_pos++] = *m++;
        if (start == 0) {
            int is_cmd = 0;
            for (int i = 0; builtin_commands[i] != NULL; i++) {
                if (strcmp(builtin_commands[i], matches[0]) == 0) {
                    is_cmd = 1;
                    break;
                }
            }
            if (is_cmd) new_buf[new_pos++] = ' ';
        }
        for (int i = start + len; i < cmd_pos; i++) new_buf[new_pos++] = cmd_buf[i];
        new_buf[new_pos] = '\0';
        strcpy(cmd_buf, new_buf);
        cmd_pos = new_pos;
        redraw_line(cmd_buf, cmd_pos);
    } else {
        screen_putchar('\n');
        for (int i = 0; i < match_count; i++) {
            const char *m = matches[i];
            while (*m) screen_putchar(*m++);
            screen_putchar(' ');
        }
        screen_putchar('\n');
        redraw_line(cmd_buf, cmd_pos);
    }
}

// ---------- simple line editor ----------
static void editor(const char *filename) {
    #define MAX_LINES 256
    #define LINE_LEN  256

    static char lines[MAX_LINES][LINE_LEN];
    static char save_buffer[65536];   // static to avoid stack overflow
    int line_count = 0;
    int modified = 0;

    const char *content = varstore_get(filename);
    if (content) {
        const char *s = content;
        while (*s && line_count < MAX_LINES) {
            int i = 0;
            while (*s && *s != '\n' && i < LINE_LEN - 1) {
                lines[line_count][i++] = *s++;
            }
            lines[line_count][i] = '\0';
            line_count++;
            if (*s == '\n') s++;
        }
    }

    while (1) {
        const char *prompt = "[ed] ";
        while (*prompt) screen_putchar(*prompt++);

        char cmd_buf[64];
        int cmd_pos = 0;
        while (1) {
            int c = keyboard_read();
            if (c == 0) continue;
            if (c == '\n') {
                cmd_buf[cmd_pos] = '\0';
                break;
            } else if (c == '\b') {
                if (cmd_pos > 0) {
                    cmd_pos--;
                    screen_putchar('\b');
                }
            } else if (c >= ' ' && c <= '~') {
                if (cmd_pos < 63) {
                    cmd_buf[cmd_pos++] = (char)c;
                    screen_putchar((char)c);
                }
            }
        }
        screen_putchar('\n');

        char *cmd = cmd_buf;
        while (*cmd == ' ') cmd++;
        if (*cmd == '\0') continue;

        char op = cmd[0];
        char *arg = cmd + 1;
        while (*arg == ' ') arg++;

        if (op == 'l') {
            if (line_count == 0) {
                const char *msg = "(empty)\n";
                while (*msg) screen_putchar(*msg++);
            } else {
                for (int i = 0; i < line_count; i++) {
                    int num = i + 1;
                    if (num < 100) screen_putchar(' ');
                    if (num < 10) screen_putchar(' ');
                    char numbuf[4];
                    int_to_str(num, numbuf);
                    char *n = numbuf;
                    while (*n) screen_putchar(*n++);
                    screen_putchar(' ');
                    char *p = lines[i];
                    while (*p) screen_putchar(*p++);
                    screen_putchar('\n');
                }
            }
        } else if (op == 'a') {
            if (line_count >= MAX_LINES) {
                const char *msg = "Maximum lines reached\n";
                while (*msg) screen_putchar(*msg++);
                continue;
            }
            const char *prompt2 = "> ";
            while (*prompt2) screen_putchar(*prompt2++);
            char line[LINE_LEN];
            int pos = 0;
            while (1) {
                int c = keyboard_read();
                if (c == 0) continue;
                if (c == '\n') {
                    line[pos] = '\0';
                    break;
                } else if (c == '\b') {
                    if (pos > 0) { pos--; screen_putchar('\b'); }
                } else if (c >= ' ' && c <= '~') {
                    if (pos < LINE_LEN - 1) {
                        line[pos++] = (char)c;
                        screen_putchar((char)c);
                    }
                }
            }
            screen_putchar('\n');
            int i = 0;
            while (i < LINE_LEN - 1 && line[i]) {
                lines[line_count][i] = line[i];
                i++;
            }
            lines[line_count][i] = '\0';
            line_count++;
            modified = 1;
        } else if (op == 'i') {
            int num = 0;
            while (*arg >= '0' && *arg <= '9') {
                num = num * 10 + (*arg - '0');
                arg++;
            }
            if (num < 1 || num > line_count + 1) {
                const char *msg = "Invalid line number\n";
                while (*msg) screen_putchar(*msg++);
                continue;
            }
            if (line_count >= MAX_LINES) {
                const char *msg = "Maximum lines reached\n";
                while (*msg) screen_putchar(*msg++);
                continue;
            }
            for (int i = line_count; i >= num; i--) {
                strcpy(lines[i], lines[i-1]);
            }
            const char *prompt2 = "> ";
            while (*prompt2) screen_putchar(*prompt2++);
            char line[LINE_LEN];
            int pos = 0;
            while (1) {
                int c = keyboard_read();
                if (c == 0) continue;
                if (c == '\n') {
                    line[pos] = '\0';
                    break;
                } else if (c == '\b') {
                    if (pos > 0) { pos--; screen_putchar('\b'); }
                } else if (c >= ' ' && c <= '~') {
                    if (pos < LINE_LEN - 1) {
                        line[pos++] = (char)c;
                        screen_putchar((char)c);
                    }
                }
            }
            screen_putchar('\n');
            int i = 0;
            while (i < LINE_LEN - 1 && line[i]) {
                lines[num-1][i] = line[i];
                i++;
            }
            lines[num-1][i] = '\0';
            line_count++;
            modified = 1;
        } else if (op == 'd') {
            int num = 0;
            while (*arg >= '0' && *arg <= '9') {
                num = num * 10 + (*arg - '0');
                arg++;
            }
            if (num < 1 || num > line_count) {
                const char *msg = "Invalid line number\n";
                while (*msg) screen_putchar(*msg++);
                continue;
            }
            for (int i = num-1; i < line_count - 1; i++) {
                strcpy(lines[i], lines[i+1]);
            }
            line_count--;
            modified = 1;
        } else if (op == 'w') {
            int pos = 0;
            for (int i = 0; i < line_count; i++) {
                char *p = lines[i];
                while (*p && pos < (int)sizeof(save_buffer)-2) {
                    save_buffer[pos++] = *p++;
                }
                if (i < line_count - 1 && pos < (int)sizeof(save_buffer)-1) {
                    save_buffer[pos++] = '\n';
                }
            }
            save_buffer[pos] = '\0';
            if (varstore_set(filename, save_buffer) == 0) {
                const char *msg = "File saved.\n";
                while (*msg) screen_putchar(*msg++);
                modified = 0;
            } else {
                const char *msg = "Error saving file (no space?).\n";
                while (*msg) screen_putchar(*msg++);
            }
        } else if (op == 'q') {
            if (modified) {
                const char *msg = "File modified. Save (y/n)? ";
                while (*msg) screen_putchar(*msg++);
                while (1) {
                    int c = keyboard_read();
                    if (c == 0) continue;
                    if (c == 'y' || c == 'Y') {
                        int pos = 0;
                        for (int i = 0; i < line_count; i++) {
                            char *p = lines[i];
                            while (*p && pos < (int)sizeof(save_buffer)-2) {
                                save_buffer[pos++] = *p++;
                            }
                            if (i < line_count - 1 && pos < (int)sizeof(save_buffer)-1) {
                                save_buffer[pos++] = '\n';
                            }
                        }
                        save_buffer[pos] = '\0';
                        varstore_set(filename, save_buffer);
                        screen_putchar('\n');
                        return;
                    } else if (c == 'n' || c == 'N') {
                        screen_putchar('\n');
                        return;
                    }
                }
            } else {
                return;
            }
        } else if (op == 'h') {
            const char *help =
                "Commands:\n"
                "  l               - list all lines\n"
                "  a               - append a line\n"
                "  i N             - insert a line before line N\n"
                "  d N             - delete line N\n"
                "  w               - write (save) file\n"
                "  q               - quit (asks if modified)\n"
                "  h               - show this help\n";
            while (*help) screen_putchar(*help++);
        } else {
            const char *msg = "Unknown command. 'h' for help.\n";
            while (*msg) screen_putchar(*msg++);
        }
    }
}

// ---------- command execution ----------
static void execute_command(char *cmd) {
    int rooted_count = 0;
    while (strncmp(cmd, "rooted ", 7) == 0) {
        rooted_count++;
        cmd += 7;
        while (*cmd == ' ') cmd++;
    }
    if (*cmd == '\0') return;
    // Strip trailing spaces (to fix tab completion issue)
    int len = strlen(cmd);
    while (len > 0 && cmd[len-1] == ' ') {
        cmd[len-1] = '\0';
        len--;
    }

    // ---- setbgcolor ----
    if (strncmp(cmd, "setbgcolor ", 11) == 0) {
        if (rooted_count < 1) {
            screen_putchar('\n');
            const char *err = "rooted: command requires root privileges\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        char *arg = cmd + 11;
        int r, g, b;
        if (parse_three_ints(arg, &r, &g, &b)) {
            if (r < 0) r = 0; if (r > 255) r = 255;
            if (g < 0) g = 0; if (g > 255) g = 255;
            if (b < 0) b = 0; if (b > 255) b = 255;
            screen_set_bg_color((unsigned char)r, (unsigned char)g, (unsigned char)b);
            char rbuf[4], gbuf[4], bbuf[4];
            int_to_str(r, rbuf); int_to_str(g, gbuf); int_to_str(b, bbuf);
            varstore_set("__bg_r", rbuf);
            varstore_set("__bg_g", gbuf);
            varstore_set("__bg_b", bbuf);
            screen_putchar('\n');
        } else {
            screen_putchar('\n');
            const char *err = "Usage: rooted setbgcolor R G B (0-255)\n";
            while (*err) screen_putchar(*err++);
        }
        return;
    }

    // ---- say ----
    if (strncmp(cmd, "say ", 4) == 0) {
        char *arg = cmd + 4;
        char output[256];
        int outpos = 0;
        while (*arg) {
            if (*arg == '$') {
                arg++;
                char varname[NAME_LEN];
                int vpos = 0;
                while (*arg && ((*arg >= 'a' && *arg <= 'z') || (*arg >= 'A' && *arg <= 'Z') ||
                                (*arg >= '0' && *arg <= '9') || *arg == '_' || *arg == '/')) {
                    varname[vpos++] = *arg++;
                }
                varname[vpos] = '\0';
                const char *val = varstore_get(varname);
                if (val) {
                    while (*val && outpos < 255) output[outpos++] = *val++;
                }
            } else {
                if (outpos < 255) output[outpos++] = *arg++;
            }
        }
        output[outpos] = '\0';
        char *p = output;
        while (*p) screen_putchar(*p++);
        screen_putchar('\n');
        return;
    }

    // ---- sv ----
    if (strncmp(cmd, "sv ", 3) == 0) {
        char *eq = cmd + 3;
        while (*eq && *eq != '=') eq++;
        if (*eq == '=') {
            *eq = '\0';
            char *name = cmd + 3;
            char *value = eq + 1;
            if (varstore_set(name, value) != 0) {
                screen_putchar('\n');
                const char *err = "No space left\n";
                while (*err) screen_putchar(*err++);
            } else {
                screen_putchar('\n');
            }
        } else {
            screen_putchar('\n');
        }
        return;
    }

    // ---- delv ----
    if (strncmp(cmd, "delv ", 5) == 0) {
        char *name = cmd + 5;
        while (*name == ' ') name++;
        if (*name) varstore_delete(name);
        screen_putchar('\n');
        return;
    }

    // ---- version ----
    if (strcmp(cmd, "version") == 0) {
        screen_putchar('\n');
        const char *ver = "CelestiaOS " VERSION_STR "\n";
        while (*ver) screen_putchar(*ver++);
        const char *info = VERSION_INFO "\n";
        while (*info) screen_putchar(*info++);
        return;
    }

    // ---- help ----
    if (strcmp(cmd, "help") == 0) {
        screen_putchar('\n');
        const char *help_text =
            "Available commands:\n"
            "  sv name=value        - Save a variable\n"
            "  say [text]           - Print text ($var expands to variable)\n"
            "  delv name            - Delete a variable\n"
            "  ld                   - List current directory\n"
            "  fd [path]            - Change directory (or print current if no path)\n"
            "  qw filename [text]   - Write text to file, or read if no text\n"
            "  md path              - Create a directory\n"
            "  rem file             - Delete a file\n"
            "  remd dir             - Delete an empty directory\n"
            "  yremd dir            - Force delete a directory and all its contents\n"
            "  size path            - Show size of a file or directory (size / for storage)\n"
            "  rooted size /        - Show root storage and include hidden file sizes\n"
            "  ed filename          - Edit a file (line editor)\n"
            "  basicHow             - Show BASIC programming guide\n"
            "  runB                 - run BASIC programs\n"
            "  help                 - Show this help\n"
            "  version              - Show version\n"
            "  cl / clear           - Clear the screen\n"
            "  reboot               - Reboot (restart)\n"
            "  shutdown             - Shutdown (powers off)\n"
            "  rooted setbgcolor R G B   - Set background color (root)\n";
        while (*help_text) screen_putchar(*help_text++);
        return;
    }

    // ---- cl / clear ----
    if (strcmp(cmd, "cl") == 0 || strcmp(cmd, "clear") == 0) {
        screen_clear();
        return;
    }

    // ---- ld ----
    if (strcmp(cmd, "ld") == 0) {
        screen_putchar('\n');
        list_directory(cwd);
        return;
    }

    // ---- fd with argument ----
    if (strncmp(cmd, "fd ", 3) == 0) {
        char *path = cmd + 3;
        while (*path == ' ') path++;
        char new_cwd[MAX_PATH];
        normalize_path(new_cwd, cwd, path);
        if (is_dir(new_cwd)) {
            strcpy(cwd, new_cwd);
        } else {
            screen_putchar('\n');
            const char *err = "No such directory\n";
            while (*err) screen_putchar(*err++);
        }
        screen_putchar('\n');
        return;
    }
    // ---- fd without argument ----
    if (strcmp(cmd, "fd") == 0) {
        screen_putchar('\n');
        if (cwd[0] == '\0') {
            screen_putchar('/');
        } else {
            screen_putchar('/');
            const char *p = cwd;
            while (*p) screen_putchar(*p++);
        }
        screen_putchar('\n');
        return;
    }

    // ---- md ----
    if (strncmp(cmd, "md ", 3) == 0) {
        char *path = cmd + 3;
        while (*path == ' ') path++;
        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, path);
        if (varstore_get(fullpath) != NULL || is_dir(fullpath)) {
            screen_putchar('\n');
            const char *err = "Already exists\n";
            while (*err) screen_putchar(*err++);
        } else {
            char key[MAX_PATH + 8];
            strcpy(key, "DIR:");
            strcat(key, fullpath);
            if (varstore_set(key, "") != 0) {
                screen_putchar('\n');
                const char *err = "No space left\n";
                while (*err) screen_putchar(*err++);
            } else {
                screen_putchar('\n');
            }
        }
        return;
    }

    // ---- qw ----
    if (strncmp(cmd, "qw ", 3) == 0) {
        char *rest = cmd + 3;
        while (*rest == ' ') rest++;
        char *space = rest;
        while (*space && *space != ' ') space++;
        if (*space == '\0') {
            char fullpath[MAX_PATH];
            normalize_path(fullpath, cwd, rest);
            const char *content = varstore_get(fullpath);
            if (content) {
                screen_putchar('\n');
                while (*content) screen_putchar(*content++);
                screen_putchar('\n');
            } else {
                screen_putchar('\n');
                const char *err = "File not found\n";
                while (*err) screen_putchar(*err++);
            }
        } else {
            *space = '\0';
            char *filename = rest;
            char *text = space + 1;
            while (*text == ' ') text++;
            char fullpath[MAX_PATH];
            normalize_path(fullpath, cwd, filename);
            if (is_dir(fullpath)) {
                screen_putchar('\n');
                const char *err = "Is a directory\n";
                while (*err) screen_putchar(*err++);
            } else {
                if (varstore_set(fullpath, text) != 0) {
                    screen_putchar('\n');
                    const char *err = "No space left\n";
                    while (*err) screen_putchar(*err++);
                } else {
                    screen_putchar('\n');
                }
            }
        }
        return;
    }

    // ---- ed ----
    if (strncmp(cmd, "ed ", 3) == 0) {
        char *filename = cmd + 3;
        while (*filename == ' ') filename++;
        if (*filename == '\0') {
            screen_putchar('\n');
            const char *err = "Usage: ed filename\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, filename);
        editor(fullpath);
        screen_putchar('\n');
        return;
    }

    // ---- runB ----
    if (strncmp(cmd, "runB ", 5) == 0) {
        char *filename = cmd + 5;
        while (*filename == ' ') filename++;
        if (*filename == '\0') {
            screen_putchar('\n');
            const char *err = "Usage: runB filename\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        run_basic(filename);
        screen_putchar('\n');
        return;
    }

    // ---- basicHow ----
    if (strcmp(cmd, "basicHow") == 0) {
        screen_putchar('\n');
        const char *help =
            "BASIC Help (line-numbered):\n"
            "  PRINT \"text\" or expr      - Print text or expression\n"
            "  INPUT A                    - Input number into A (A-Z)\n"
            "  LET A = expr               - Assign variable (LET optional)\n"
            "  IF expr relop expr THEN N - Conditional jump to line N\n"
            "  GOTO N                     - Jump to line N\n"
            "  GOSUB N / RETURN           - Subroutine call/return\n"
            "  END                        - End program\n"
            "  REM comment                - Remark (ignore)\n"
            "  Operators: + - * /         - Only integers\n"
            "  Relational: =, <>, <, >, <=, >=\n"
            "  Variables: A-Z, case-insensitive\n"
            "  Strings only in PRINT \"...\".\n"
            "  Line numbers must be unique and ascending.\n"
            "  Use 'ed' to create/edit your BASIC program.\n";
        while (*help) screen_putchar(*help++);
        return;
    }

    // ---- rem ----
    if (strncmp(cmd, "rem ", 4) == 0) {
        char *path = cmd + 4;
        while (*path == ' ') path++;
        if (*path == '\0') {
            screen_putchar('\n');
            const char *err = "Missing file name\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, path);
        if (is_dir(fullpath)) {
            screen_putchar('\n');
            const char *err = "Is a directory, use 'remd' or 'yremd'\n";
            while (*err) screen_putchar(*err++);
        } else if (varstore_get(fullpath) == NULL) {
            screen_putchar('\n');
            const char *err = "File not found\n";
            while (*err) screen_putchar(*err++);
        } else {
            varstore_delete(fullpath);
            screen_putchar('\n');
        }
        return;
    }

    // ---- remd ----
    if (strncmp(cmd, "remd ", 5) == 0) {
        char *path = cmd + 5;
        while (*path == ' ') path++;
        if (*path == '\0') {
            screen_putchar('\n');
            const char *err = "Missing directory name\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, path);
        if (!is_dir(fullpath)) {
            screen_putchar('\n');
            const char *err = "Not a directory\n";
            while (*err) screen_putchar(*err++);
        } else if (!is_empty_dir(fullpath)) {
            screen_putchar('\n');
            const char *err = "Directory Not Empty, Run 'yremd' To Delete It\n";
            while (*err) screen_putchar(*err++);
        } else {
            char key[MAX_PATH + 8];
            strcpy(key, "DIR:");
            strcat(key, fullpath);
            varstore_delete(key);
            screen_putchar('\n');
        }
        return;
    }

    // ---- yremd ----
    if (strncmp(cmd, "yremd ", 6) == 0) {
        char *path = cmd + 6;
        while (*path == ' ') path++;
        if (*path == '\0') {
            screen_putchar('\n');
            const char *err = "Missing directory name\n";
            while (*err) screen_putchar(*err++);
            return;
        }
        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, path);
        if (!is_dir(fullpath)) {
            screen_putchar('\n');
            const char *err = "Not a directory\n";
            while (*err) screen_putchar(*err++);
        } else {
            delete_all_entries_under(fullpath);
            char key[MAX_PATH + 8];
            strcpy(key, "DIR:");
            strcat(key, fullpath);
            varstore_delete(key);
            screen_putchar('\n');
        }
        return;
    }

    // ---- size ----
    if (strcmp(cmd, "size") == 0) {
        screen_putchar('\n');
        const char *err = "Usage: size <file|directory|/>\n";
        while (*err) screen_putchar(*err++);
        return;
    }
    if (strncmp(cmd, "size ", 5) == 0) {
        char *path = cmd + 5;
        while (*path == ' ') path++;
        if (*path == '\0') {
            screen_putchar('\n');
            const char *err = "Usage: size <file|directory|/>\n";
            while (*err) screen_putchar(*err++);
            return;
        }

        char fullpath[MAX_PATH];
        normalize_path(fullpath, cwd, path);

        screen_putchar('\n');

        // Root directory: full filesystem summary including hidden entries
        if (fullpath[0] == '\0') {
            unsigned int hidden_bytes = 0;
            int file_count = 0;
            unsigned int used = directory_size("", &hidden_bytes, &file_count);
            unsigned int free_bytes = STORAGE_TOTAL_BYTES > used ? STORAGE_TOTAL_BYTES - used : 0;

            const char *p1 = "Used: ";
            while (*p1) screen_putchar(*p1++);
            print_uint(used);
            const char *p2 = " bytes (including hidden files)\n";
            while (*p2) screen_putchar(*p2++);

            const char *p3 = "Hidden files: ";
            while (*p3) screen_putchar(*p3++);
            print_uint(hidden_bytes);
            const char *p4 = " bytes\n";
            while (*p4) screen_putchar(*p4++);

            const char *p5 = "Files: ";
            while (*p5) screen_putchar(*p5++);
            print_uint((unsigned int)file_count);
            screen_putchar('\n');

            const char *p6 = "Free: ";
            while (*p6) screen_putchar(*p6++);
            print_uint(free_bytes);
            const char *p7 = " bytes\n";
            while (*p7) screen_putchar(*p7++);

            const char *p8 = "Total storage: ";
            while (*p8) screen_putchar(*p8++);
            print_uint(STORAGE_TOTAL_BYTES);
            const char *p9 = " bytes (";
            while (*p9) screen_putchar(*p9++);
            print_uint(STORAGE_TOTAL_BYTES / 1024);
            const char *p10 = " KB / ";
            while (*p10) screen_putchar(*p10++);
            print_uint(STORAGE_TOTAL_BYTES / (1024 * 1024));
            const char *p11 = " MB)\n";
            while (*p11) screen_putchar(*p11++);

            const char *p12 = "File sizes:\n";
            while (*p12) screen_putchar(*p12++);
            print_file_sizes("", rooted_count >= 1);
            return;
        }

        if (is_dir(fullpath)) {
            int file_count = 0;
            unsigned int total = directory_size(fullpath, NULL, &file_count);
            const char *p = fullpath;
            while (*p) screen_putchar(*p++);
            const char *sep = ": ";
            while (*sep) screen_putchar(*sep++);
            print_uint(total);
            const char *b = " bytes (";
            while (*b) screen_putchar(*b++);
            print_uint((unsigned int)file_count);
            const char *f = " files)\n";
            while (*f) screen_putchar(*f++);
            return;
        }

        const char *content = varstore_get(fullpath);
        if (content != NULL) {
            const char *p = fullpath;
            while (*p) screen_putchar(*p++);
            const char *sep = ": ";
            while (*sep) screen_putchar(*sep++);
            print_uint((unsigned int)strlen(content));
            const char *b = " bytes\n";
            while (*b) screen_putchar(*b++);
        } else {
            const char *err = "No such file or directory\n";
            while (*err) screen_putchar(*err++);
        }
        return;
    }

    // ---- reboot ----
    if (strcmp(cmd, "reboot") == 0) {
        screen_clear();
        outb(0x64, 0xFE);
        asm volatile ("cli; hlt");
    }

    // ---- shutdown ----
    if (strcmp(cmd, "shutdown") == 0) {
        varstore_flush();
        screen_blackout();
        outw(0x604, 0x2000);
        asm volatile ("cli; hlt");
    }
 
    // ---- selfdestruct (requires two rooted prefixes) ----
    if (rooted_count >= 2 && strcmp(cmd, "selfdestruct") == 0) {
        // Zero out the superblock and all variable sectors
        for (int i = 0; i < 1 + MAX_VARS; i++) {
            uint8_t zero[512] = {0};
            disk_write_sector(i, zero);
        }
        screen_putchar('\n');
        const char *msg = "Disk self-destructed. Shutting down...\n";
        while (*msg) screen_putchar(*msg++);
        outw(0x604, 0x2000);
        asm volatile ("cli; hlt");
    }

    // unknown command
    screen_putchar('\n');
    const char *unknown = "Unknown command\n";
    while (*unknown) screen_putchar(*unknown++);
}

// ---------- main shell loop ----------
void shell_run(void) {
    while (1) {
        print_prompt();
        cmd_pos = 0;
        cmd_buf[0] = '\0';

        while (1) {
            int c = keyboard_read();
            if (c == 0) continue;

            if (c == KEY_UP) {
                const char *hist = history_prev();
                if (hist) {
                    strcpy(cmd_buf, hist);
                    cmd_pos = strlen(cmd_buf);
                    redraw_line(cmd_buf, cmd_pos);
                }
            } else if (c == KEY_DOWN) {
                const char *hist = history_next();
                if (hist) {
                    strcpy(cmd_buf, hist);
                    cmd_pos = strlen(cmd_buf);
                    redraw_line(cmd_buf, cmd_pos);
                } else {
                    cmd_buf[0] = '\0';
                    cmd_pos = 0;
                    redraw_line(cmd_buf, cmd_pos);
                }
            } else if (c == KEY_LEFT) {
                if (cmd_pos > 0) {
                    cmd_pos--;
                    redraw_line(cmd_buf, cmd_pos);
                }
            } else if (c == KEY_RIGHT) {
                int len = strlen(cmd_buf);
                if (cmd_pos < len) {
                    cmd_pos++;
                    redraw_line(cmd_buf, cmd_pos);
                }
            } else if (c == KEY_PGUP) {
                for (int i = 0; i < 5; i++) {
                    const char *h = history_prev();
                    if (h) {
                        strcpy(cmd_buf, h);
                        cmd_pos = strlen(cmd_buf);
                        redraw_line(cmd_buf, cmd_pos);
                    } else break;
                }
            } else if (c == KEY_PGDN) {
                for (int i = 0; i < 5; i++) {
                    const char *h = history_next();
                    if (h) {
                        strcpy(cmd_buf, h);
                        cmd_pos = strlen(cmd_buf);
                        redraw_line(cmd_buf, cmd_pos);
                    } else {
                        cmd_buf[0] = '\0';
                        cmd_pos = 0;
                        redraw_line(cmd_buf, cmd_pos);
                        break;
                    }
                }
            } else if (c == KEY_TAB) {
                complete_word();
            } else if (c == '\n') {
                if (cmd_pos > 0) history_add(cmd_buf);
                screen_putchar('\n');
                cmd_buf[cmd_pos] = '\0';
                execute_command(cmd_buf);
                break;
            } else if (c == '\b') {
                if (cmd_pos > 0) {
                    cmd_pos--;
                    cmd_buf[cmd_pos] = '\0';
                    redraw_line(cmd_buf, cmd_pos);
                }
            } else if (c >= ' ' && c <= '~') {
                if (cmd_pos < MAX_CMD_LEN - 1) {
                    for (int i = cmd_pos; i < MAX_CMD_LEN - 1; i++) {
                        cmd_buf[i+1] = cmd_buf[i];
                    }
                    cmd_buf[cmd_pos] = (char)c;
                    cmd_pos++;
                    redraw_line(cmd_buf, cmd_pos);
                }
            }
        }
    }
}