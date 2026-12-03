.PHONY: all clean

TARGET := USB2AudioTest
HOSTOS := $(shell uname)
CFLAGS := -O2 -I../../../inc_Public -W -Wall -D__USE_INLINE__ -mcrt=newlib

ifeq ($(HOSTOS),AmigaOS)
CC := gcc
RM := delete
else ifeq ($(HOSTOS),Linux)
CC := ppc-amigaos-gcc
RM := rm -f
else
$(error Unknown host: $(HOSTOS))
endif

all: $(TARGET)

$(TARGET): AudioTest.c HDCPTest.c ../Common/Wav.c ../Common/Wav.h ../Common/AudioDevice.h ../../../inc_Public/devices/usb2audio.h ../../../inc_Public/devices/usb2pcm.h
	$(CC) $(CFLAGS) -o $@ AudioTest.c HDCPTest.c ../Common/Wav.c

clean:
	$(RM) $(TARGET)
