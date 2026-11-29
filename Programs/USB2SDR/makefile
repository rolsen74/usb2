TARGET := bin/USB2SDR
SDR_DRIVER := ../../Drivers/SDR
SDR_LIBRARY := $(SDR_DRIVER)/bin/libusb2sdr.a
SOURCES := $(sort $(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,obj/%.o,$(SOURCES))

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -MMD -MP -mcrt=newlib -I../../inc_Public -D__USE_INLINE__

.PHONY: all clean FORCE

all: $(TARGET)

$(TARGET): $(OBJECTS) $(SDR_LIBRARY)
	mkdir -p bin
	$(CC) -mcrt=newlib -o $@ $(OBJECTS) $(SDR_LIBRARY) -lm

$(SDR_LIBRARY): FORCE
	$(MAKE) -C $(SDR_DRIVER)

FORCE:

obj/%.o: src/%.c makefile
	mkdir -p obj
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET)

-include $(OBJECTS:.o=.d)
