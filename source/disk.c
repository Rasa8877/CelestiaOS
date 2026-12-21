#include "disk.h"
#include <stdint.h>

#define DATA_PORT    0x1F0
#define ERR_PORT     0x1F1
#define SECT_COUNT   0x1F2
#define LBA_LOW      0x1F3
#define LBA_MID      0x1F4
#define LBA_HIGH     0x1F5
#define DRIVE_HEAD   0x1F6
#define STATUS_CMD   0x1F7
#define ALT_STATUS   0x3F6

static inline void outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "d"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    asm volatile ("inb %1, %0" : "=a"(ret) : "d"(port));
    return ret;
}

static inline void outw(uint16_t port, uint16_t val) {
    asm volatile ("outw %0, %1" : : "a"(val), "d"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    asm volatile ("inw %1, %0" : "=a"(ret) : "d"(port));
    return ret;
}

// Wait for not busy, with timeout
static int wait_ready(void) {
    int timeout = 1000000;  // about 1 second
    while (timeout--) {
        uint8_t status = inb(ALT_STATUS);
        if (!(status & 0x80)) return 1;   // ready
    }
    return 0; // timeout
}

// Wait for DRQ (data request) with timeout
static int wait_drq(void) {
    int timeout = 1000000;
    while (timeout--) {
        uint8_t status = inb(ALT_STATUS);
        if (status & 0x08) return 1;   // DRQ set
    }
    return 0;
}

void disk_read_sector(uint32_t lba, uint8_t *buffer) {
    if (!wait_ready()) return;

    outb(DRIVE_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(SECT_COUNT, 1);
    outb(LBA_LOW, (uint8_t)(lba & 0xFF));
    outb(LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(LBA_HIGH, (uint8_t)((lba >> 16) & 0xFF));
    outb(STATUS_CMD, 0x20);  // read

    if (!wait_ready()) return;
    if (!wait_drq()) return;

    for (int i = 0; i < 256; i++) {
        ((uint16_t*)buffer)[i] = inw(DATA_PORT);
    }
}

void disk_write_sector(uint32_t lba, const uint8_t *buffer) {
    if (!wait_ready()) return;

    outb(DRIVE_HEAD, 0xE0 | ((lba >> 24) & 0x0F));
    outb(SECT_COUNT, 1);
    outb(LBA_LOW, (uint8_t)(lba & 0xFF));
    outb(LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(LBA_HIGH, (uint8_t)((lba >> 16) & 0xFF));
    outb(STATUS_CMD, 0x30);  // write

    if (!wait_ready()) return;
    if (!wait_drq()) return;

    for (int i = 0; i < 256; i++) {
        outw(DATA_PORT, ((uint16_t*)buffer)[i]);
    }

    // Wait for write to complete (cache flush)
    wait_ready();
}