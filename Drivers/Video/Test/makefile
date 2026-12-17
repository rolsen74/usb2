.PHONY: all clean

TARGET := USB2Video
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

SOURCES := VideoTest.c CaptureBuffers.c Preview.c PreviewAudio.c PreviewAvi.c PreviewRecording.c YUY2.c ../../Audio/Common/Wav.c
HEADERS := ../../../inc_Public/interfaces/usb2.h ../../../inc_Public/interfaces/usb2media.h ../../../inc_Public/devices/usb2defaults.h ../../../inc_Public/devices/usb2env.h ../../../inc_Public/devices/usb2audio.h ../../../inc_Public/interfaces/usb2units.h Preview.h PreviewAudio.h PreviewAvi.h PreviewRecording.h ../inc/VideoDevice.h ../../../inc_Public/devices/usb2video.h ../../Audio/Common/AudioDevice.h ../../Audio/Common/Wav.h

$(TARGET): $(SOURCES) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(SOURCES)

clean:
	$(RM) $(TARGET)
