OBJDIR := obj
BINDIR := bin
PCI_COMMON := ../Common/PCI

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -ffreestanding -MMD -MP -I../../../inc_Public -Isrc -I$(PCI_COMMON)
LDFLAGS := -nostdlib -Wl,-e,_start
SOURCES := $(sort $(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,$(OBJDIR)/%.o,$(SOURCES))
OBJECTS += $(patsubst $(PCI_COMMON)/%.c,$(OBJDIR)/common/%.o,$(wildcard $(PCI_COMMON)/*.c))

.PHONY: all clean

all: $(BINDIR)/$(TARGET)

$(BINDIR)/$(TARGET): $(OBJECTS) makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS)

$(OBJDIR)/%.o: src/%.c makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/common/%.o: $(PCI_COMMON)/%.c makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(BINDIR)/$(TARGET)

-include $(OBJECTS:.o=.d)
