TARGET := usb2.audio
BINDIR := bin
SOURCES := USB2AHI.c USB2AHI_Rates.c USB2AHI_Record.c USB2AHI_Filter.c
MODE_ID := 0x7f000001
HOSTOS := $(shell uname)
CFLAGS := -O2 -Wall -Wextra -ffreestanding -fno-tree-loop-distribute-patterns -D__USE_INLINE__ -I../../../inc_Public

ifeq ($(USB2_QUIET),1)
CFLAGS += -DUSB2_QUIET
endif

ifeq ($(HOSTOS),AmigaOS)
CC := gcc
OBJCOPY := objcopy
MKDIR := makedir ALL
RM := delete
else ifeq ($(HOSTOS),Linux)
CC := ppc-amigaos-gcc
OBJCOPY := ppc-amigaos-objcopy
MKDIR := mkdir -p
RM := rm -f
else
$(error Unknown host: $(HOSTOS))
endif

.PHONY: all clean force_mode

all: $(BINDIR)/$(TARGET) $(BINDIR)/USB2

$(BINDIR)/$(TARGET): $(SOURCES) USB2AHI.h USB2ModeTags.h ../Common/AudioDevice.h ../../../inc_Public/devices/usb2.h ../../../inc_Public/interfaces/usb2.h ../../../inc_Public/devices/usb2audio.h ../../../inc_Public/devices/usb2pcm.h ../../../inc_Public/devices/usb2defaults.h ../../../inc_Public/devices/usb2env.h | $(BINDIR)
	$(CC) $(CFLAGS) -nostartfiles -o $@ $(SOURCES)

$(BINDIR)/USB2: $(BINDIR)/USB2Mode-$(MODE_ID).o force_mode
	$(OBJCOPY) -O binary -j .rodata $< $@

$(BINDIR)/USB2Mode-$(MODE_ID).o: USB2Mode.S USB2ModeTags.h | $(BINDIR)
	$(CC) -DUSB2_AHI_MODE_ID=$(MODE_ID) -c $< -o $@

$(BINDIR):
	$(MKDIR) $(BINDIR)

clean:
	$(RM) $(BINDIR)/$(TARGET) $(BINDIR)/USB2 $(BINDIR)/USB2Mode-*.o
