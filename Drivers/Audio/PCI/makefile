OBJDIR := obj
BINDIR := bin

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -ffreestanding -MMD -MP -I../../../inc_Public -Isrc -I../PCI
LDFLAGS := -nostdlib -Wl,-e,_start
SOURCES := $(sort $(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,$(OBJDIR)/%.o,$(SOURCES))
OBJECTS += $(patsubst ../PCI/%.c,$(OBJDIR)/PCI_%.o,$(wildcard ../PCI/*.c))

.PHONY: all clean

all: $(BINDIR)/$(TARGET)

$(BINDIR)/$(TARGET): $(OBJECTS) makefile ../PCI/makefile
	mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS)

$(OBJDIR)/%.o: src/%.c makefile ../PCI/makefile
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/PCI_%.o: ../PCI/%.c makefile ../PCI/makefile
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(BINDIR)/$(TARGET)

-include $(OBJECTS:.o=.d)
