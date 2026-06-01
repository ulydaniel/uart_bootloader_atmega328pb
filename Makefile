MCU = atmega328pb
F_CPU = 16000000UL
BAUD = 115200UL

PREFIX = avr-
CC = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
OBJDUMP = $(PREFIX)objdump
SIZE = $(PREFIX)size

CFLAGS = -mmcu=$(MCU) -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
CFLAGS += -DF_CPU=$(F_CPU) -DUART_BAUD=$(BAUD)
LDFLAGS_COMMON = -mmcu=$(MCU) -Wl,--gc-sections

BOOT_SRC = \
	bootloader/bootloader.c \
	bootloader/uart.c \
	bootloader/protocol.c \
	bootloader/flash.c \
	bootloader/crc16.c \
	bootloader/watchdog.c

BOOT_OBJ = $(BOOT_SRC:.c=.o)

APP_SRC = application/main.c
APP_OBJ = $(APP_SRC:.c=.o)

.PHONY: all clean size

all: build/bootloader.hex build/application.hex size

build:
	mkdir -p build

build/bootloader.elf: $(BOOT_OBJ) linker/bootloader.ld | build
	$(CC) $(LDFLAGS_COMMON) -Wl,-Map,build/bootloader.map -T linker/bootloader.ld -o $@ $(BOOT_OBJ)

build/application.elf: $(APP_OBJ) linker/app.ld | build
	$(CC) $(LDFLAGS_COMMON) -Wl,-Map,build/application.map -T linker/app.ld -o $@ $(APP_OBJ)

build/bootloader.hex: build/bootloader.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

build/application.hex: build/application.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: build/bootloader.elf build/application.elf
	$(SIZE) -C --mcu=$(MCU) build/bootloader.elf
	$(SIZE) -C --mcu=$(MCU) build/application.elf

bootloader/%.o: bootloader/%.c
	$(CC) $(CFLAGS) -c $< -o $@

application/%.o: application/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(BOOT_OBJ) $(APP_OBJ) build/bootloader.elf build/application.elf build/*.map build/*.hex
