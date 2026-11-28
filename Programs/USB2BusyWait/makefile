TARGET := bin/USB2BusyWait

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -mcrt=newlib -D__USE_INLINE__

.PHONY: all clean

all: $(TARGET)

$(TARGET): src/Main.c makefile
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)
