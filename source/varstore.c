#include "varstore.h"
#include "disk.h"
#include <stdint.h>

#define NULL 0

typedef struct {
    char name[NAME_LEN];
    char value[VALUE_LEN];
} var_entry_t;

static var_entry_t table[MAX_VARS];
static int dirty = 0;

static int str_equal(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == *b;
}

static void str_copy(char *dst, const char *src, int max) {
    while (max-- && *src) *dst++ = *src++;
    *dst = '\0';
}

static int find_var(const char *name) {
    for (int i = 0; i < MAX_VARS; i++) {
        if (table[i].name[0] != '\0' && str_equal(table[i].name, name))
            return i;
    }
    return -1;
}

void varstore_init(void) {
    uint8_t sector[512];
    disk_read_sector(0, sector);
    uint32_t magic = *((uint32_t*)sector);
    if (magic != 0xCAFEBABE) {
        for (int i = 0; i < MAX_VARS; i++) table[i].name[0] = '\0';
        *((uint32_t*)sector) = 0xCAFEBABE;
        disk_write_sector(0, sector);
        dirty = 1;
        varstore_flush();
        dirty = 0;
        return;
    }
    for (int i = 0; i < MAX_VARS; i++) {
        uint8_t buf[512];
        disk_read_sector(1 + i, buf);
        var_entry_t *entry = (var_entry_t*)buf;
        str_copy(table[i].name, entry->name, NAME_LEN);
        str_copy(table[i].value, entry->value, VALUE_LEN);
    }
}

void varstore_flush(void) {
    if (!dirty) return;
    for (int i = 0; i < MAX_VARS; i++) {
        uint8_t buf[512] = {0};
        var_entry_t *entry = (var_entry_t*)buf;
        str_copy(entry->name, table[i].name, NAME_LEN);
        str_copy(entry->value, table[i].value, VALUE_LEN);
        disk_write_sector(1 + i, buf);
    }
    dirty = 0;
}

int varstore_set(const char *name, const char *value) {
    int idx = find_var(name);
    if (idx == -1) {
        for (int i = 0; i < MAX_VARS; i++) {
            if (table[i].name[0] == '\0') {
                idx = i;
                break;
            }
        }
        if (idx == -1) return -1;
    }
    str_copy(table[idx].name, name, NAME_LEN);
    str_copy(table[idx].value, value, VALUE_LEN);
    dirty = 1;
    varstore_flush();
    return 0;
}

const char* varstore_get(const char *name) {
    int idx = find_var(name);
    if (idx == -1) return NULL;
    return table[idx].value;
}

void varstore_delete(const char *name) {
    int idx = find_var(name);
    if (idx == -1) return;
    table[idx].name[0] = '\0';
    table[idx].value[0] = '\0';
    dirty = 1;
    varstore_flush();
}

void varstore_clear_all(void) {
    for (int i = 0; i < MAX_VARS; i++) {
        table[i].name[0] = '\0';
        table[i].value[0] = '\0';
    }
    dirty = 1;
    varstore_flush();
}

const char* varstore_get_name(int index) {
    if (index < 0 || index >= MAX_VARS) return NULL;
    if (table[index].name[0] == '\0') return NULL;
    return table[index].name;
}