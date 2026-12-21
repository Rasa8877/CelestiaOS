#ifndef DISK_H
#define DISK_H

#include <stdint.h>

// Read a single sector (512 bytes) from LBA address into buffer
void disk_read_sector(uint32_t lba, uint8_t *buffer);
// Write a single sector
void disk_write_sector(uint32_t lba, const uint8_t *buffer);

#endif