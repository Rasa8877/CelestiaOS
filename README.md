# CelestiaOS

**A lightweight 32-bit operating system written in C and Assembly.**

CelestiaOS is an experimental operating system project built from scratch, featuring a custom kernel, command-line interface, low-level hardware interaction, and persistent variable storage.

> **Current version:** 0.1.5.2 \n
> **Status:** Early development  
> **Architecture:** x86 (32-bit)

## Features

- Custom 32-bit kernel written in C and Assembly.
- GRUB bootloader support.
- Command-line interface (CLI).
- Screen and keyboard interaction.
- Basic disk I/O using ATA PIO.
- Persistent variable storage.
- Virtual machine support through QEMU.

## Requirements

To build and run CelestiaOS, you will need:

- GCC with 32-bit compilation support.
- GNU Binutils.
- NASM.
- GNU Make.
- GRUB utilities (`grub-mkrescue`).
- QEMU.
- xorriso.

## Building

Clone the repository:

```bash
git clone https://github.com/Rasa8877/CelestiaOS.git
cd CelestiaOS
```

Build the ISO:

```bash
make
```

This generates:

```text
CelestiaOS.iso
```

## Running

Run CelestiaOS using QEMU:

```bash
make run
```

The build system launches the bootable ISO with a separate virtual disk for persistent storage.

## Project Structure

```text
CelestiaOS/
├── source/          # Kernel and system source files
├── objects/         # Compiled object files
├── iso/             # ISO filesystem staging directory
├── Makefile         # Build system
├── linker.ld        # Kernel linker script
└── CelestiaOS.iso   # Generated bootable image
```

*Generated directories and files may not be present in a fresh clone.*

## Development

CelestiaOS is actively being developed. Its architecture, features, and internal implementations may change between releases.

This project is primarily an educational and experimental exploration of operating system development, low-level programming, and computer architecture.

## License

[LICENSE](https://github.com/Rasa8877/CelestiaOS/blob/main/LICENSE)
