#ifndef VARSTORE_H
#define VARSTORE_H

#define MAX_VARS 256
#define NAME_LEN 256
#define VALUE_LEN 256

void varstore_init(void);
int  varstore_set(const char *name, const char *value);
const char* varstore_get(const char *name);
void varstore_delete(const char *name);
void varstore_clear_all(void);
void varstore_flush(void);
const char* varstore_get_name(int index);

#endif