/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DRIVERS_AUDIO_PCI_H
#define DRIVERS_AUDIO_PCI_H

#include <devices/timer.h>
#include <devices/usb2audio.h>
#include <dos/dos.h>
#include <expansion/pci.h>
#include <interfaces/dos.h>
#include <interfaces/exec.h>
#include <interfaces/expansion.h>
#include <interfaces/timer.h>

#include "Driver.h"

#ifndef PCI_AUDIO_MEDIA_INTERFACE
#define PCI_AUDIO_MEDIA_INTERFACE USB2_MEDIA_PCI_AUDIO_INTERFACE
#endif

#define PCI_AUDIO_FRAME_BYTES 4U
#define PCI_AUDIO_BLOCK_BYTES 4096U
#define PCI_AUDIO_BUFFER_SLOTS ( AUDIO_MAX_QUEUED_WRITES + 1 )
#define PCI_AUDIO_WAKE SIGBREAKF_CTRL_E
#define PCI_AUDIO_TIMEOUT_US 250000U

struct PCIAudioWrite
{
	struct IOStdReq *Request;
	U32 Offset;
	U32 Length;
};

struct PCIAudioBase
{
	struct Library Library;
	struct ExecIFace *Exec;
	struct PCIIFace *PCI;
	struct PCIDevice *Device;
	struct SignalSemaphore Lock;
	struct Task *Worker;
	struct TimerIFace *Timer;
	struct USB2AudioControlIFace *AudioControl;
	PTR DMA;
	struct IOStdReq *Ordinary;
	struct PCIAudioWrite Writes[PCI_AUDIO_BUFFER_SLOTS];
	U32 Submitted;
	U32 Rate;
	U32 Progress;
	U32 DMAAddress;
	struct PCIAudioHardware Hardware;
	U32 Head;
	U32 Count;
	U16 OriginalCommand;
	BOOL CommandChanged;
	BOOL KeepMasterDisabled;
	BOOL InUse;
	BOOL Started;
	BOOL Fault;
};

extern struct ExecIFace *IExec;

BOOL PCIAudio_Claim( struct PCIAudioBase *base );
U32 PCIAudio_IORange( struct PCIDevice *device, U32 index, U32 size );
BOOL PCIAudio_AllocateDMA( struct PCIAudioBase *base );
U32 PCIAudio_Now( struct PCIAudioBase *base );
void PCIAudio_Retire( struct PCIAudioBase *base, U32 bytes, S8 error );
void PCIAudio_FinishOrdinary( struct PCIAudioBase *base, S8 error );
void PCIAudio_FillOrdinary( struct PCIAudioBase *base );
void PCIAudio_Submit( struct PCIAudioBase *base, struct IOStdReq *request, U32 sent, U32 length );
void PCIAudio_Poll( struct PCIAudioBase *base );

BOOL PCIAudio_OpenHardware( struct PCIAudioBase *base, struct DOSIFace *dos );
#ifdef PCI_AUDIO_HAS_QUIESCE
BOOL PCIAudio_Quiesce( struct PCIAudioBase *base );
#endif
void PCIAudio_CloseHardware( struct PCIAudioBase *base );
BOOL PCIAudio_StartWorker( struct PCIAudioBase *base, struct DOSIFace *dos );
BOOL PCIAudio_Queue( struct PCIAudioBase *base, struct IOStdReq *request );
void PCIAudio_Stop( struct PCIAudioBase *base, S8 error );
void PCIAudio_DeviceOpen( struct DeviceManagerInterface *self, struct IORequest *request, U32 unit, U32 flags );
PTR PCIAudio_DeviceClose( struct DeviceManagerInterface *self, struct IORequest *request );
void PCIAudio_BeginIO( struct DeviceManagerInterface *self, struct IORequest *request );
void PCIAudio_AbortIO( struct DeviceManagerInterface *self, struct IORequest *request );

#endif
