.PHONY: all clean install

OBJDIR := obj/shared
BINDIR := bin
HOSTOS := $(shell uname)

CFLAGS := -O2 -I../Common -I../../../inc_Public $(SERIAL_CPPFLAGS) -W -Wall -MMD -MP -D__USE_INLINE__ -fno-builtin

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

SRCS := $(sort $(notdir $(wildcard ../Common/src/*.c src/*.c)))
OBJS := $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS))
vpath %.c src ../Common/src
DEPS := $(OBJS:.o=.d)

all: $(BINDIR)/$(TARGET)

$(BINDIR)/$(TARGET): $(OBJS) | $(BINDIR)
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

$(BINDIR):
	$(MKDIR) $(BINDIR)

$(OBJDIR)/%.o: %.c ../Common/Driver.mk makefile | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR):
	$(MKDIR) $(OBJDIR)

-include $(DEPS)

clean:
	$(RM) $(OBJDIR) $(BINDIR)

install: all
ifeq ($(HOSTOS),AmigaOS)
	copy $(BINDIR)/$(TARGET) Libs:USB2
	copy #?.Class Libs:USB2
else
	@echo "Copy $(BINDIR)/$(TARGET) and its .Class files to Libs:USB2 on AmigaOS."
endif
