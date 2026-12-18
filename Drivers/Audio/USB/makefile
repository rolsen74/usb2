#
# Audio external USB2 class driver for AmigaOS 4
#

.PHONY: all clean install

TARGET := cls_Audio.Driver
OBJDIR := obj
BINDIR := bin
HOSTOS := $(shell uname)

CFLAGS := -O2 -I. -I../Common -I../../../inc_Public -W -Wall -MMD -MP -D__USE_INLINE__ -fno-builtin

ifeq ($(USB2_QUIET),1)
CFLAGS += -DUSB2_QUIET
endif
LDFLAGS := -nostartfiles

ifeq ($(HOSTOS),AmigaOS)
CC := gcc
MKDIR := makedir ALL
RM := delete
else ifeq ($(HOSTOS),Linux)
CC := ppc-amigaos-gcc
MKDIR := mkdir -p
RM := rm -rf
else
$(error Unknown host: $(HOSTOS))
endif

SRCS := $(sort $(wildcard src/*.c))
OBJS := $(patsubst src/%.c,$(OBJDIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

all: $(BINDIR)/$(TARGET)

$(BINDIR)/$(TARGET): $(OBJS) | $(BINDIR)
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

$(BINDIR):
	$(MKDIR) $(BINDIR)

$(OBJDIR)/%.o: src/%.c | $(OBJDIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(OBJDIR):
	$(MKDIR) $(OBJDIR)

-include $(DEPS)

clean:
	$(RM) $(OBJDIR) $(BINDIR)

install: all
ifeq ($(HOSTOS),AmigaOS)
	copy $(BINDIR)/$(TARGET) Libs:USB2
	copy cls_Audio.Class Libs:USB2
else
	@echo "Copy $(BINDIR)/$(TARGET) and cls_Audio.Class to Libs:USB2 on AmigaOS."
endif
