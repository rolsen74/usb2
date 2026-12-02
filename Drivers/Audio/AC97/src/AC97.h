/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DRIVERS_AUDIO_AC97_H
#define DRIVERS_AUDIO_AC97_H

#include <devices/timer.h>
#include <devices/usb2audio.h>
#include <dos/dos.h>
#include <expansion/pci.h>
#include <interfaces/dos.h>
#include <interfaces/exec.h>
#include <interfaces/expansion.h>
#include <interfaces/timer.h>

#define AC97_DRIVER "pci_AC97.Driver"
#define AC97_ID "pci-ac97-8086-2415"
#define AC97_TITLE "Intel 82801AA AC'97"
#define AC97_VENDOR 0x8086
#define AC97_PRODUCT 0x2415
#define AC97_RATE 48000U
#define AC97_FRAME_BYTES 4U
#define AC97_BATCH_US 16000U
#define AC97_BLOCK_BYTES 4096U
#define AC97_DMA_BYTES ( ( AUDIO_MAX_QUEUED_WRITES + 2 ) * AC97_BLOCK_BYTES )
#define AC97_DESCRIPTOR_MASK 31U
#define AC97_BUFFER_SLOTS ( AUDIO_MAX_QUEUED_WRITES + 1 )

#define AC97_PO_BDBAR 0x10
#define AC97_PO_CIV 0x14
#define AC97_PO_LVI 0x15
#define AC97_PO_SR 0x16
#define AC97_PO_PICB 0x18
#define AC97_PO_CR 0x1b
#define AC97_GLOB_CNT 0x2c
#define AC97_GLOB_STA 0x30
#define AC97_CAS 0x34
#define AC97_PRIMARY_READY 0x100
#define AC97_COLD_RESET_RELEASE 0x02
#define AC97_RESET 0x02
#define AC97_RUN 0x01
#define AC97_HALTED 0x01
#define AC97_CURRENT_EQUALS_LAST 0x02
#define AC97_LAST_COMPLETE 0x04
#define AC97_BUFFER_COMPLETE 0x08
#define AC97_FIFO_ERROR 0x10
#define AC97_STATUS_CLEAR ( AC97_LAST_COMPLETE | AC97_BUFFER_COMPLETE | AC97_FIFO_ERROR )
#define AC97_INTERRUPT_ON_COMPLETION ( 1UL << 31 )

struct AC97Descriptor
{
	U32 Address;
	U32 Control;
};

struct AC97Write
{
	struct IOStdReq *Request;
	U32 Length;
};

struct AC97Base
{
	struct Library Library;
	struct ExecIFace *Exec;
	struct PCIIFace *PCI;
	struct PCIDevice *Device;
	struct SignalSemaphore Lock;
	struct Task *Worker;
	struct TimerIFace *Timer;
	struct AC97Descriptor *DMA;
	struct IOStdReq *Ordinary;
	struct AC97Write Writes[AC97_BUFFER_SLOTS];
	U32 Submitted;
	U32 Progress;
	U32 DMAAddress;
	U32 Mixer;
	U32 Native;
	U32 Head;
	U32 Count;
	U16 OriginalCommand;
	BOOL CommandChanged;
	BOOL InUse;
	BOOL Started;
	BOOL Fault;
};

extern struct ExecIFace *IExec;

BOOL AC97_OpenHardware( struct AC97Base *base, struct DOSIFace *dos );
void AC97_CloseHardware( struct AC97Base *base );
BOOL AC97_StartWorker( struct AC97Base *base, struct DOSIFace *dos );
BOOL AC97_Queue( struct AC97Base *base, struct IOStdReq *request );
void AC97_Stop( struct AC97Base *base, S8 error );
void AC97_DeviceOpen( struct DeviceManagerInterface *self, struct IORequest *request, U32 unit, U32 flags );
PTR AC97_DeviceClose( struct DeviceManagerInterface *self, struct IORequest *request );
void AC97_BeginIO( struct DeviceManagerInterface *self, struct IORequest *request );
void AC97_AbortIO( struct DeviceManagerInterface *self, struct IORequest *request );

#endif
