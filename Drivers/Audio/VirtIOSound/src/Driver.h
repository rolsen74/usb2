/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DRIVERS_AUDIO_VIRTIO_SOUND_DRIVER_H
#define DRIVERS_AUDIO_VIRTIO_SOUND_DRIVER_H

#define PCI_AUDIO_DRIVER "pci_VirtIOSound.Driver"
#define PCI_AUDIO_TITLE "VirtIO Sound"
#define PCI_AUDIO_ID "pci-virtio-sound-1af4-1059"
#define PCI_AUDIO_VENDOR 0x1af4
#define PCI_AUDIO_PRODUCT 0x1059
#define PCI_AUDIO_UNIT AUDIO_UNIT_VIRTIO_SOUND
#define PCI_AUDIO_RATE 48000U
#define PCI_AUDIO_MIN_RATE 44100U
#define PCI_AUDIO_RATE_COUNT 2
#define PCI_AUDIO_RATES { PCI_AUDIO_MIN_RATE, PCI_AUDIO_RATE }
#define PCI_AUDIO_BATCH_US 10000U
#define PCI_AUDIO_DMA_BYTES ( 5U * 4096U )
#define PCI_AUDIO_INDEX_MASK ( PCI_AUDIO_BUFFER_SLOTS - 1 )
#define PCI_AUDIO_MEDIA_INTERFACE USB2_MEDIA_PCI_AUDIO_MULTI_INTERFACE
#define PCI_AUDIO_HAS_QUIESCE
#define PCI_AUDIO_REVISION 0
#define PCI_AUDIO_VERSION "1.0"

#define VIRTIO_QUEUES 4
#define VIRTIO_RING_ENTRIES 16

struct VirtioRegion
{
	U32 Offset;
	U32 Length;
	U8 Bar;
};

struct VirtioQueue
{
	U32 NotifyOffset;
	U16 Size;
	U16 Available;
	U16 Used;
};

struct VirtioWrite
{
	BOOL Active;
	BOOL Done;
	BOOL Success;
};

struct PCIAudioHardware
{
	struct VirtioRegion Common;
	struct VirtioRegion Notify;
	struct VirtioRegion Config;
	struct VirtioQueue Queues[VIRTIO_QUEUES];
	struct VirtioWrite Writes[AUDIO_MAX_QUEUED_WRITES + 1];
	U32 NotifyMultiplier;
	U32 Stream;
	U32 Published;
	U8 Access;
	BOOL Initialized;
	BOOL BigEndianPCM;
};

#endif
