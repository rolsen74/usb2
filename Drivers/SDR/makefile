TARGET := bin/libusb2sdr.a
SOURCES := $(sort $(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,obj/%.o,$(SOURCES))

ifeq ($(shell uname),AmigaOS)
CC := gcc
AR := ar
else
CC := ppc-amigaos-gcc
AR := ppc-amigaos-ar
endif

CFLAGS := -O2 -Wall -Wextra -MMD -MP -mcrt=newlib -I../../inc_Public -D__USE_INLINE__

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJECTS) makefile
	mkdir -p bin
	$(AR) rcs $@ $(OBJECTS)

obj/%.o: src/%.c makefile
	mkdir -p obj
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET)

-include $(OBJECTS:.o=.d)
