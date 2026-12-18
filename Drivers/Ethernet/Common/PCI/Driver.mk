OBJDIR := obj
BINDIR := bin
PCI_COMMON := ../Common/PCI

ifeq ($(shell uname),AmigaOS)
CC := gcc
else
CC := ppc-amigaos-gcc
endif

CFLAGS := -O2 -Wall -Wextra -ffreestanding -MMD -MP -I../../../inc_Public -Isrc -I$(PCI_COMMON) -I../Common

ifeq ($(USB2_QUIET),1)
CFLAGS += -DUSB2_QUIET
endif
LDFLAGS := -nostdlib -Wl,-e,_start
SANA_NAMES := CopyPacket DeliverReads AbortPending QueueEvent SignalEvent Multicast GetGlobalStats GetSpecialStats SetCopyHook TrackType
OBJECTS := $(addprefix $(OBJDIR)/sana/Sana2_,$(addsuffix .o,$(SANA_NAMES)))
OBJECTS += $(patsubst $(PCI_COMMON)/%.c,$(OBJDIR)/common/%.o,$(wildcard $(PCI_COMMON)/*.c))

CONTROLLER_SOURCES := $(wildcard $(CONTROLLER_DIR)/*.c)
OBJECTS += $(patsubst $(CONTROLLER_DIR)/%.c,$(OBJDIR)/controller/%.o,$(CONTROLLER_SOURCES))

.PHONY: all clean

all: $(BINDIR)/$(TARGET)

$(BINDIR)/$(TARGET): $(OBJECTS) makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS)

$(OBJDIR)/controller/%.o: $(CONTROLLER_DIR)/%.c makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/sana/Sana2_%.o: ../Common/Sana2_%.c makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR)/common/%.o: $(PCI_COMMON)/%.c makefile $(PCI_COMMON)/Driver.mk
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(BINDIR)/$(TARGET)

-include $(OBJECTS:.o=.d)
