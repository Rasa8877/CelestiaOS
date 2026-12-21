#include "basic.h"
#include "screen.h"
#include "keyboard.h"
#include "varstore.h"
#include <stdint.h>

#define MAX_LINES 100
#define MAX_LINE_LEN 128
#define BAS_MAX_VARS 26
#define MAX_STR_LEN 256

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

// ---------- BASIC state ----------
typedef struct {
    int number;
    char text[MAX_LINE_LEN];
} basic_line_t;

static basic_line_t lines[MAX_LINES];
static int line_count = 0;
static int current_line = 0;

// Numeric variables A-Z
static int num_vars[BAS_MAX_VARS];
// String variables A$ - Z$
static char str_vars[BAS_MAX_VARS][MAX_STR_LEN];

static int stack[16];
static int stack_ptr = 0;

// ---------- helpers ----------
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

static int parse_int(const char **s) {
    while (**s == ' ') (*s)++;
    int sign = 1;
    if (**s == '-') { sign = -1; (*s)++; }
    int num = 0;
    while (**s >= '0' && **s <= '9') {
        num = num * 10 + (**s - '0');
        (*s)++;
    }
    return num * sign;
}

static void skip_spaces(const char **s) {
    while (**s == ' ') (*s)++;
}

// Evaluate numeric expression (+, -, *, /)
static int eval_expr(const char **s) {
    int result = parse_int(s);
    while (1) {
        skip_spaces(s);
        char op = **s;
        if (op == '+') { (*s)++; result += parse_int(s); }
        else if (op == '-') { (*s)++; result -= parse_int(s); }
        else if (op == '*') { (*s)++; result *= parse_int(s); }
        else if (op == '/') { (*s)++; int d = parse_int(s); if (d) result /= d; }
        else break;
    }
    return result;
}

static int find_line(int num) {
    for (int i = 0; i < line_count; i++) {
        if (lines[i].number == num) return i;
    }
    return -1;
}

// Helper to get variable index and type (0 = numeric, 1 = string)
// Returns -1 if not a valid variable name.
static int get_var(const char **p, int *is_string) {
    if (**p >= 'A' && **p <= 'Z') {
        int idx = **p - 'A';
        (*p)++;
        if (**p == '$') {
            (*p)++;
            *is_string = 1;
            return idx;
        } else {
            *is_string = 0;
            return idx;
        }
    }
    return -1;
}

// ---------- execute one line ----------
static void execute_line(int idx) {
    if (idx < 0 || idx >= line_count) return;
    current_line = idx;
    const char *p = lines[idx].text;
    skip_spaces(&p);

    if (*p == '\0') return;

    char token[16];
    int tpos = 0;
    while (*p && *p != ' ' && *p != '\t' && tpos < 15) {
        token[tpos++] = *p++;
    }
    token[tpos] = '\0';
    skip_spaces(&p);

    // ---- PRINT ----
    if (strcmp(token, "PRINT") == 0) {
        if (*p == '\0') {
            screen_putchar('\n');
            return;
        }
        // Check for string literal
        if (*p == '"') {
            p++;
            while (*p && *p != '"') {
                screen_putchar(*p++);
            }
            if (*p == '"') p++;
            screen_putchar('\n');
            return;
        }
        // Check for variable (numeric or string)
        int is_str = 0;
        int idx = get_var(&p, &is_str);
        if (idx >= 0) {
            if (is_str) {
                // Print string variable
                char *s = str_vars[idx];
                while (*s) screen_putchar(*s++);
            } else {
                // Print numeric variable
                char numbuf[16];
                int_to_str(num_vars[idx], numbuf);
                char *n = numbuf;
                while (*n) screen_putchar(*n++);
            }
            screen_putchar('\n');
            return;
        }
        // Else it might be an expression (numeric)
        int val = eval_expr(&p);
        char numbuf[16];
        int_to_str(val, numbuf);
        char *n = numbuf;
        while (*n) screen_putchar(*n++);
        screen_putchar('\n');
        return;
    }

    // ---- INPUT ----
    if (strcmp(token, "INPUT") == 0) {
        int is_str = 0;
        int idx = get_var(&p, &is_str);
        if (idx >= 0) {
            const char *msg = "? ";
            while (*msg) screen_putchar(*msg++);
            if (is_str) {
                // Read a string (allow spaces)
                char buf[MAX_STR_LEN];
                int pos = 0;
                while (1) {
                    int c = keyboard_read();
                    if (c == 0) continue;
                    if (c == '\n') {
                        break;
                    }
                    if (c == '\b') {
                        if (pos > 0) {
                            pos--;
                            screen_putchar('\b');
                        }
                        continue;
                    }
                    if (c >= ' ' && c <= '~' && pos < MAX_STR_LEN - 1) {
                        buf[pos++] = (char)c;
                        screen_putchar((char)c);
                    }
                }
                buf[pos] = '\0';
                screen_putchar('\n');
                strcpy(str_vars[idx], buf);
            } else {
                // Read a number
                char buf[16];
                int pos = 0;
                while (1) {
                    int c = keyboard_read();
                    if (c == 0) continue;
                    if (c == '\n') break;
                    if (c == '\b') {
                        if (pos > 0) { pos--; screen_putchar('\b'); }
                        continue;
                    }
                    if ((c >= '0' && c <= '9') || (c == '-' && pos == 0)) {
                        if (pos < 15) {
                            buf[pos++] = (char)c;
                            screen_putchar((char)c);
                        }
                    }
                }
                buf[pos] = '\0';
                screen_putchar('\n');
                const char *s = buf;
                num_vars[idx] = parse_int(&s);
            }
        }
        return;
    }

    // ---- LET ----
    if (strcmp(token, "LET") == 0) {
        int is_str = 0;
        int idx = get_var(&p, &is_str);
        if (idx >= 0) {
            skip_spaces(&p);
            if (*p == '=') {
                p++;
                skip_spaces(&p);
                if (is_str) {
                    // String assignment
                    if (*p == '"') {
                        p++;
                        char *dst = str_vars[idx];
                        int i = 0;
                        while (*p && *p != '"' && i < MAX_STR_LEN - 1) {
                            dst[i++] = *p++;
                        }
                        dst[i] = '\0';
                        if (*p == '"') p++;
                    } else {
                        // Not a quoted string – maybe we could copy from another string variable?
                        // For simplicity, we just set to empty and print error.
                        str_vars[idx][0] = '\0';
                        const char *err = "String literal expected\n";
                        while (*err) screen_putchar(*err++);
                    }
                } else {
                    // Numeric assignment
                    num_vars[idx] = eval_expr(&p);
                }
            }
        }
        return;
    }

    // ---- IF ... THEN ----
    if (strcmp(token, "IF") == 0) {
        // We'll parse left side, then operator, then right side.
        // Simple: compare numbers or strings.
        // For strings, we only support equality ( = ) and inequality ( <> ).
        // We'll parse left expression, then operator, then right expression.
        // If left is a string variable or literal, we compare as string.
        // Otherwise numeric.

        int left_is_str = 0;
        int left_num = 0;
        char left_str[MAX_STR_LEN] = {0};

        // Check if left is a quoted string
        if (*p == '"') {
            p++;
            int i = 0;
            while (*p && *p != '"' && i < MAX_STR_LEN - 1) {
                left_str[i++] = *p++;
            }
            left_str[i] = '\0';
            if (*p == '"') p++;
            left_is_str = 1;
        } else {
            // Check if left is a variable
            int idx = get_var(&p, &left_is_str);
            if (idx >= 0) {
                if (left_is_str) {
                    strcpy(left_str, str_vars[idx]);
                } else {
                    left_num = num_vars[idx];
                }
            } else {
                // numeric expression
                left_num = eval_expr(&p);
                left_is_str = 0;
            }
        }

        skip_spaces(&p);
        // Read operator
        char relop[3] = {0};
        int ri = 0;
        while (*p && (*p == '<' || *p == '>' || *p == '=') && ri < 2) {
            relop[ri++] = *p++;
        }
        relop[ri] = '\0';
        skip_spaces(&p);

        // Parse right side similarly
        int right_is_str = 0;
        int right_num = 0;
        char right_str[MAX_STR_LEN] = {0};

        if (*p == '"') {
            p++;
            int i = 0;
            while (*p && *p != '"' && i < MAX_STR_LEN - 1) {
                right_str[i++] = *p++;
            }
            right_str[i] = '\0';
            if (*p == '"') p++;
            right_is_str = 1;
        } else {
            int idx = get_var(&p, &right_is_str);
            if (idx >= 0) {
                if (right_is_str) {
                    strcpy(right_str, str_vars[idx]);
                } else {
                    right_num = num_vars[idx];
                }
            } else {
                right_num = eval_expr(&p);
                right_is_str = 0;
            }
        }

        // Evaluate condition
        int condition = 0;
        if (left_is_str || right_is_str) {
            // String comparison (only = and <> support)
            if (strcmp(relop, "=") == 0) {
                condition = (strcmp(left_str, right_str) == 0);
            } else if (strcmp(relop, "<>") == 0) {
                condition = (strcmp(left_str, right_str) != 0);
            } else {
                // Other operators not supported for strings
                const char *err = "String comparison only = or <>\n";
                while (*err) screen_putchar(*err++);
                condition = 0;
            }
        } else {
            // Numeric comparison
            if (strcmp(relop, "=") == 0) condition = (left_num == right_num);
            else if (strcmp(relop, "<>") == 0) condition = (left_num != right_num);
            else if (strcmp(relop, "<") == 0) condition = (left_num < right_num);
            else if (strcmp(relop, ">") == 0) condition = (left_num > right_num);
            else if (strcmp(relop, "<=") == 0) condition = (left_num <= right_num);
            else if (strcmp(relop, ">=") == 0) condition = (left_num >= right_num);
        }

        if (condition) {
            // Find THEN and target line
            while (*p && strncmp(p, "THEN", 4) != 0) p++;
            if (*p) {
                p += 4;
                skip_spaces(&p);
                int target = parse_int(&p);
                int idx2 = find_line(target);
                if (idx2 >= 0) {
                    current_line = idx2;
                }
            }
        }
        return;
    }

    // ---- GOTO ----
    if (strcmp(token, "GOTO") == 0) {
        int target = parse_int(&p);
        int idx2 = find_line(target);
        if (idx2 >= 0) {
            current_line = idx2 - 1;
        }
        return;
    }

    // ---- GOSUB ----
    if (strcmp(token, "GOSUB") == 0) {
        int target = parse_int(&p);
        int idx2 = find_line(target);
        if (idx2 >= 0 && stack_ptr < 16) {
            stack[stack_ptr++] = current_line;
            current_line = idx2 - 1;
        }
        return;
    }

    // ---- RETURN ----
    if (strcmp(token, "RETURN") == 0) {
        if (stack_ptr > 0) {
            current_line = stack[--stack_ptr];
        }
        return;
    }

    // ---- END ----
    if (strcmp(token, "END") == 0) {
        current_line = line_count;
        return;
    }

    // ---- REM ----
    if (strcmp(token, "REM") == 0) {
        // do nothing
        return;
    }

    // unknown – ignore
}

// ---------- main runner ----------
void run_basic(const char *filename) {
    const char *content = varstore_get(filename);
    if (!content) {
        const char *err = "File not found\n";
        while (*err) screen_putchar(*err++);
        return;
    }

    // Parse lines
    line_count = 0;
    const char *s = content;
    while (*s && line_count < MAX_LINES) {
        int num = parse_int(&s);
        if (num == 0) {
            while (*s && *s != '\n') s++;
            if (*s == '\n') s++;
            continue;
        }
        skip_spaces(&s);
        char *dst = lines[line_count].text;
        int i = 0;
        while (*s && *s != '\n' && i < MAX_LINE_LEN - 1) {
            dst[i++] = *s++;
        }
        dst[i] = '\0';
        lines[line_count].number = num;
        line_count++;
        if (*s == '\n') s++;
    }

    // Initialize variables
    for (int i = 0; i < BAS_MAX_VARS; i++) {
        num_vars[i] = 0;
        str_vars[i][0] = '\0';
    }
    stack_ptr = 0;
    current_line = 0;

    // Execute
    while (current_line < line_count) {
        int next = current_line;
        execute_line(next);
        if (current_line == next) {
            current_line++;
        }
    }
}