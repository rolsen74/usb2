TARGET := bin/USB2X5000AudioProbe

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

.PHONY: all clean

all: $(TARGET)

$(TARGET): src/Main.c makefile
	mkdir -p bin
	$(CC) -O2 -Wall -Wextra -ffreestanding -nostdlib -Wl,-e,_start -o $@ $<

clean:
	rm -f $(TARGET)
