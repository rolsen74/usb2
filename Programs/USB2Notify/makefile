TARGET := bin/USB2Notify

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -mcrt=newlib -I../../inc_Private

.PHONY: all clean

all: $(TARGET)

$(TARGET): src/Main.c ../../inc_Private/USB2DesktopAlert.h makefile
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)
