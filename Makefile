MCU = atmega328pb                    # Target microcontroller for -mmcu and size reports
F_CPU = 16000000UL                   # CPU clock in Hz passed into C as -DF_CPU
BAUD = 115200UL                      # UART baud passed into C as -DUART_BAUD

PREFIX = avr-                        # GNU Binutils/GCC toolchain prefix for AVR
CC = $(PREFIX)gcc                    # Cross-compiler for C sources
OBJCOPY = $(PREFIX)objcopy           # Converts ELF → Intel HEX for programmers
OBJDUMP = $(PREFIX)objdump           # Disassembler (available; not used by default targets)
SIZE = $(PREFIX)size                 # Reports text/data/bss usage of ELF files

CFLAGS = -mmcu=$(MCU) -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
# -mmcu: codegen for this MCU; -Os: size-optimize; -ffunction/-fdata-sections: enable GC
CFLAGS += -DF_CPU=$(F_CPU) -DUART_BAUD=$(BAUD)  # Inject clock/baud into the C sources
LDFLAGS_COMMON = -mmcu=$(MCU) -Wl,--gc-sections # Drop unused sections to shrink images

BOOT_SRC = \                         # All C files that make up the bootloader image
	bootloader/bootloader.c \
	bootloader/uart.c \
	bootloader/protocol.c \
	bootloader/flash.c \
	bootloader/crc16.c \
	bootloader/watchdog.c

BOOT_OBJ = $(BOOT_SRC:.c=.o)         # Object paths by swapping .c → .o

APP_SRC = application/main.c         # Single-file demo application
APP_OBJ = $(APP_SRC:.c=.o)           # Corresponding object file

.PHONY: all clean size               # These targets are not real files on disk

all: build/bootloader.hex build/application.hex size  # Default: build both HEX + print sizes

build:                               # Ensure output directory exists
	mkdir -p build

build/bootloader.elf: $(BOOT_OBJ) linker/bootloader.ld | build
	# Link bootloader objects with high-flash linker script; emit map file
	$(CC) $(LDFLAGS_COMMON) -Wl,-Map,build/bootloader.map -T linker/bootloader.ld -o $@ $(BOOT_OBJ)

build/application.elf: $(APP_OBJ) linker/app.ld | build
	# Link application into low 28 KiB flash with app.ld
	$(CC) $(LDFLAGS_COMMON) -Wl,-Map,build/application.map -T linker/app.ld -o $@ $(APP_OBJ)

build/bootloader.hex: build/bootloader.elf
	# Intel HEX for ISP/UPDI programmers; strip EEPROM section if present
	$(OBJCOPY) -O ihex -R .eeprom $< $@

build/application.hex: build/application.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: build/bootloader.elf build/application.elf
	# Human-readable memory usage for each image
	$(SIZE) -C --mcu=$(MCU) build/bootloader.elf
	$(SIZE) -C --mcu=$(MCU) build/application.elf

bootloader/%.o: bootloader/%.c       # Pattern rule: compile each bootloader .c → .o
	$(CC) $(CFLAGS) -c $< -o $@

application/%.o: application/%.c     # Pattern rule: compile application sources
	$(CC) $(CFLAGS) -c $< -o $@

clean:                               # Remove build products and intermediate objects
	rm -f $(BOOT_OBJ) $(APP_OBJ) build/bootloader.elf build/application.elf build/*.map build/*.hex
