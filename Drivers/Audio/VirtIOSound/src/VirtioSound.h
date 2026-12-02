/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DRIVERS_AUDIO_VIRTIO_SOUND_H
#define DRIVERS_AUDIO_VIRTIO_SOUND_H

#include "PCIAudio.h"
#include <exec/execbase.h>

#define VIRTIO_CONTROL 0
#define VIRTIO_EVENT 1
#define VIRTIO_TX 2
#define VIRTIO_RX 3

#define VIRTIO_STATUS_ACKNOWLEDGE 1
#define VIRTIO_STATUS_DRIVER 2
#define VIRTIO_STATUS_DRIVER_OK 4
#define VIRTIO_STATUS_FEATURES_OK 8
#define VIRTIO_STATUS_NEEDS_RESET 64
#define VIRTIO_STATUS_FAILED 128

#define VIRTIO_DEVICE_FEATURE_SELECT 0
#define VIRTIO_DEVICE_FEATURE 4
#define VIRTIO_DRIVER_FEATURE_SELECT 8
#define VIRTIO_DRIVER_FEATURE 12
#define VIRTIO_NUM_QUEUES 18
#define VIRTIO_DEVICE_STATUS 20
#define VIRTIO_CONFIG_GENERATION 21
#define VIRTIO_QUEUE_SELECT 22
#define VIRTIO_QUEUE_SIZE 24
#define VIRTIO_QUEUE_ENABLE 28
#define VIRTIO_QUEUE_NOTIFY_OFF 30
#define VIRTIO_QUEUE_DESC 32
#define VIRTIO_QUEUE_AVAIL 40
#define VIRTIO_QUEUE_USED 48

#define VIRTIO_DESC_NEXT 1
#define VIRTIO_DESC_WRITE 2
#define VIRTIO_USED_NO_NOTIFY 1
#define VIRTIO_AVAIL_NO_INTERRUPT 1

#define VIRTIO_PCM_INFO 0x0100
#define VIRTIO_PCM_SET_PARAMS 0x0101
#define VIRTIO_PCM_PREPARE 0x0102
#define VIRTIO_PCM_RELEASE 0x0103
#define VIRTIO_PCM_START 0x0104
#define VIRTIO_PCM_STOP 0x0105
#define VIRTIO_SND_OK 0x8000
#define VIRTIO_PCM_S16 5
#define VIRTIO_PCM_44100 6
#define VIRTIO_PCM_48000 7

#define Virtio_LE16( value ) __builtin_bswap16( value )
#define Virtio_LE32( value ) __builtin_bswap32( value )

struct VirtioDescriptor
{
	U32 Address;
	U32 AddressHigh;
	U32 Length;
	U16 Flags;
	U16 Next;
};

struct VirtioUsedEntry
{
	U32 Id;
	U32 Length;
};

struct VirtioRing
{
	struct VirtioDescriptor Desc[VIRTIO_RING_ENTRIES];
	struct
	{
		U16 Flags;
		U16 Index;
		U16 Entries[VIRTIO_RING_ENTRIES];
	} Avail __attribute__((aligned(64)));
	struct
	{
		U16 Flags;
		U16 Index;
		struct VirtioUsedEntry Entries[VIRTIO_RING_ENTRIES];
	} Used __attribute__((aligned(64)));
};

struct VirtioPCMInfo
{
	U32 Node;
	U32 Features;
	U32 Formats[2];
	U32 Rates[2];
	U8 Direction;
	U8 MinChannels;
	U8 MaxChannels;
	U8 Reserved[5];
};

struct VirtioPacket
{
	U32 Stream;
	U8 PCM[PCI_AUDIO_BLOCK_BYTES];
	U32 Status[2] __attribute__((aligned(64)));
};

struct VirtioDMA
{
	struct VirtioRing Rings[VIRTIO_QUEUES];
	U32 Request[6] __attribute__((aligned(64)));
	struct
	{
		U32 Status;
		struct VirtioPCMInfo Info;
	} Response __attribute__((aligned(64)));
	U32 Events[4][2] __attribute__((aligned(64)));
	struct VirtioPacket Packets[PCI_AUDIO_BUFFER_SLOTS];
};

_Static_assert( sizeof( struct VirtioDescriptor ) == 16, "VirtIO descriptor layout" );
_Static_assert( sizeof( struct VirtioPCMInfo ) == 32, "VirtIO sound PCM info layout" );

BOOL Virtio_FindRegions( struct PCIAudioBase *base );
U32 Virtio_Read( struct PCIAudioBase *base, const struct VirtioRegion *region, U32 offset, U32 size );
void Virtio_Write( struct PCIAudioBase *base, const struct VirtioRegion *region, U32 offset, U32 size, U32 value );
BOOL Virtio_InitQueue( struct PCIAudioBase *base, U16 index, U16 size );
void Virtio_Desc( struct PCIAudioBase *base, U16 queue, U16 slot, const void *buffer, U32 length, U16 flags, U16 next );
void Virtio_Offer( struct PCIAudioBase *base, U16 queue, U16 slot );
S32 Virtio_GetUsed( struct PCIAudioBase *base, U16 queue, U32 *id, U32 *length );
BOOL Virtio_Events( struct PCIAudioBase *base );
BOOL Virtio_FindStream( struct PCIAudioBase *base, struct DOSIFace *dos );
BOOL Virtio_PrepareStream( struct PCIAudioBase *base, U32 period );
BOOL Virtio_StartStream( struct PCIAudioBase *base );
BOOL Virtio_StopStream( struct PCIAudioBase *base );

#endif
