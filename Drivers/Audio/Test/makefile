.PHONY: all clean

TARGET := USB2Audio
MIX_LIBRARY := bin/libusb2mixer.a
MIX_EXAMPLE := bin/USB2MixTone
MOD_EXAMPLE := bin/USB2Mod
HOSTOS := $(shell uname)
CFLAGS := -O2 -I../../../inc_Public -W -Wall -D__USE_INLINE__ -mcrt=newlib

ifeq ($(HOSTOS),AmigaOS)
CC := gcc
AR := ar
RM := delete
else ifeq ($(HOSTOS),Linux)
CC := ppc-amigaos-gcc
AR := ppc-amigaos-ar
RM := rm -f
else
$(error Unknown host: $(HOSTOS))
endif

SOURCES := AudioTest.c EndpointList.c HDCPTest.c MixTest.c MixServer.c MixOutput.c MixIO.c MixOpen.c MixNotify.c MixConfig.c MixPrefs.c MixFader.c MixProbe.c MixSamples.c MixFilter.c MixWait.c WavFile.c ../Common/Wav.c
HEADERS := EndpointList.h MixTest.h MixFader.h WavFile.h ../Common/Wav.h ../Common/AudioDevice.h ../../../inc_Public/devices/usb2audio.h ../../../inc_Public/devices/usb2pcm.h ../../../inc_Public/devices/usb2env.h ../../../inc_Public/devices/usb2mixer.h ../../../inc_Public/interfaces/usb2.h ../../../inc_Public/devices/usb2.h

all: $(TARGET) $(MIX_EXAMPLE) $(MOD_EXAMPLE)

$(TARGET): $(SOURCES) $(HEADERS) $(MIX_LIBRARY)
	$(CC) $(CFLAGS) -o $@ $(SOURCES) $(MIX_LIBRARY) -lm

$(MIX_EXAMPLE): MixTone.c $(MIX_LIBRARY)
	$(CC) $(CFLAGS) -o $@ MixTone.c $(MIX_LIBRARY)

$(MOD_EXAMPLE): ModPlay.c Micromod/micromod.c Micromod/micromod.h $(HEADERS)
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ ModPlay.c Micromod/micromod.c -lm

$(MIX_LIBRARY): MixAPI.o
	mkdir -p bin
	$(AR) rcs $@ $^

MixAPI.o: MixAPI.c $(HEADERS)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	$(RM) $(TARGET) $(MIX_LIBRARY) $(MIX_EXAMPLE) $(MOD_EXAMPLE) MixAPI.o
