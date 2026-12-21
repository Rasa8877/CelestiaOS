# Toolchain
AS       = nasm
CC       = gcc
LD       = ld
OBJCOPY  = objcopy
GRUB     = grub-mkrescue
QEMU     = qemu-system-x86_64

# Directories
SRCDIR   = source
OBJDIR   = objects
INCDIR   = $(SRCDIR)

# Flags
ASFLAGS  = -f elf32
CFLAGS   = -m32 -ffreestanding -nostdlib -Wall -Wextra -Isource -Wno-unused-function -Wno-unused-parameter
LDFLAGS  = -m elf_i386 -T linker.ld

# Files
SOURCES_C = $(SRCDIR)/kernel.c $(SRCDIR)/screen.c $(SRCDIR)/keyboard.c \
            $(SRCDIR)/shell.c $(SRCDIR)/splash.c $(SRCDIR)/disk.c \
            $(SRCDIR)/varstore.c $(SRCDIR)/basic.c
OBJECTS   = $(addprefix $(OBJDIR)/, $(notdir $(SOURCES_C:.c=.o))) $(OBJDIR)/boot.o
TARGET    = $(OBJDIR)/kernel.elf
ISO       = CelestiaOS.iso
BOOTLOADER_BIN = bootloader.bin
FLOPPY    = CelestiaOS.img
KERNEL_BIN = kernel.bin

# Default: build ISO (GRUB)
all: $(ISO)

# Create directories
$(OBJDIR):
	mkdir -p $(OBJDIR)

# Assemble boot.o (for GRUB)
$(OBJDIR)/boot.o: $(SRCDIR)/boot.asm | $(OBJDIR)
	$(AS) $(ASFLAGS) $< -o $@

# Compile C sources
$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Link kernel (GRUB)
$(TARGET): $(OBJECTS)
	$(LD) $(LDFLAGS) -o $@ $(OBJDIR)/boot.o $(filter-out $(OBJDIR)/boot.o, $(OBJECTS))

# Build ISO
$(ISO): $(TARGET)
	mkdir -p iso/boot/grub
	cp $(TARGET) iso/boot/kernel.elf
	echo 'set timeout=0' > iso/boot/grub/grub.cfg
	echo 'set default=0' >> iso/boot/grub/grub.cfg
	echo 'menuentry "CelestiaOS" {' >> iso/boot/grub/grub.cfg
	echo '  multiboot /boot/kernel.elf' >> iso/boot/grub/grub.cfg
	echo '  boot' >> iso/boot/grub/grub.cfg
	echo '}' >> iso/boot/grub/grub.cfg
	$(GRUB) -o $@ iso/

# --- Optional: Custom bootloader (floppy) ---
# Assemble bootloader
$(BOOTLOADER_BIN): $(SRCDIR)/bootloader.asm
	nasm -f bin $< -o $@

# Extract flat binary from kernel ELF (for custom bootloader)
$(KERNEL_BIN): $(TARGET)
	$(OBJCOPY) -O binary $< $@

# Build floppy image
$(FLOPPY): $(BOOTLOADER_BIN) $(KERNEL_BIN)
	dd if=/dev/zero of=$@ bs=512 count=2880
	dd if=$(BOOTLOADER_BIN) of=$@ bs=512 count=1 conv=notrunc
	dd if=$(KERNEL_BIN) of=$@ bs=512 seek=1 conv=notrunc

# Run ISO in QEMU
run: $(ISO) disk.img
	$(QEMU) -cdrom $(ISO) -drive file=disk.img,format=raw

# Run floppy (custom bootloader)
run_floppy: $(FLOPPY)
	$(QEMU) -drive file=$(FLOPPY),format=raw

# Create disk.img (persistent storage for ISO)
disk.img:
	dd if=/dev/zero of=disk.img bs=512 count=4096

# Clean
clean:
	rm -f $(OBJECTS) $(TARGET) $(ISO) $(BOOTLOADER_BIN) $(KERNEL_BIN) $(FLOPPY) disk.img
	rm -rf iso/ $(OBJDIR)

# Update ISO (preserve disk.img)
update: clean_objects $(ISO)
	@echo "ISO updated, disk.img preserved."

clean_objects:
	rm -f $(OBJECTS) $(TARGET) $(ISO)
	rm -rf iso/

.PHONY: all clean run update clean_objects run_floppy