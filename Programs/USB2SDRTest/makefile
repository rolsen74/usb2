TARGET := USB2SDRTest
TOOL_BINDIR := bin
OBJDIR := obj

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -MMD -MP -mcrt=newlib -I../../inc_Public -D__USE_INLINE__
SOURCES := $(sort $(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,$(OBJDIR)/%.o,$(SOURCES))
OBJECTS += $(OBJDIR)/Wav.o
SDR_DRIVER := ../../Drivers/SDR
SDR_LIBRARY := $(SDR_DRIVER)/bin/libusb2sdr.a

.PHONY: all clean FORCE

all: $(TOOL_BINDIR)/$(TARGET)

$(TOOL_BINDIR)/$(TARGET): $(OBJECTS) $(SDR_LIBRARY)
	mkdir -p $(TOOL_BINDIR)
	$(CC) -mcrt=newlib -o $@ $(OBJECTS) $(SDR_LIBRARY) -lm

$(SDR_LIBRARY): FORCE
	$(MAKE) -C $(SDR_DRIVER)

FORCE:

$(OBJDIR)/%.o: src/%.c makefile
	mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/Wav.o: ../../Drivers/Audio/Test/Wav.c makefile
	mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TOOL_BINDIR)/$(TARGET)

-include $(OBJECTS:.o=.d)
