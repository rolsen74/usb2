
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "VirtioSound.h"

// --

#define PCI_CAP_LIST 0x34
#define PCI_STATUS_CAPABILITIES 0x10
#define PCI_CAP_VENDOR 0x09
#define VIRTIO_CAP_COMMON 1
#define VIRTIO_CAP_NOTIFY 2
#define VIRTIO_CAP_DEVICE 4
#define VIRTIO_CAP_ACCESS 5
#define VIRTIO_CAP_BAR 4
#define VIRTIO_CAP_OFFSET 8
#define VIRTIO_CAP_LENGTH 12
#define VIRTIO_CAP_DATA 16

static BOOL
ReadRegion( struct PCIAudioBase *base, struct VirtioRegion *region, U32 cap, U32 minimum, U32 alignment )
{
	U32 offset;
	U32 length;
	U8 bar;

	bar = base->Device->ReadConfigByte( cap + VIRTIO_CAP_BAR );

	offset = base->Device->ReadConfigLong( cap + VIRTIO_CAP_OFFSET );

	length = base->Device->ReadConfigLong( cap + VIRTIO_CAP_LENGTH );

	if ( ( bar >= PCI_NUM_RESOURCE_RANGES ) || ( offset & ( alignment - 1 ) ) ||
		( length < minimum ) || ( offset > 0xffffffffU - ( length - 1 ) ) )
	{
		return ( FALSE );
	}

	region->Bar = bar;
	region->Offset = offset;
	region->Length = length;

	return ( TRUE );
}

// --

static BOOL
IsIOBAR( struct PCIAudioBase *base, U8 bar )
{
	return ( ( base->Device->ReadConfigLong( PCI_BASE_ADDRESS_0 + bar * 4 ) & 1 ) != 0 );
}

// --

static void
ReadNotify( struct PCIAudioBase *base, U32 cap )
{
	struct PCIAudioHardware *hardware;
	struct VirtioRegion notify;

	hardware = &base->Hardware;

	if ( ! ReadRegion( base, &notify, cap, 2, 2 ) )
	{
		return;
	}

	// QEMU's PCI configuration window can resolve overlapping offsets against the wrong BAR.
	if ( ( hardware->Notify.Length ) &&
		( ( ! IsIOBAR( base, hardware->Notify.Bar ) ) || ( IsIOBAR( base, notify.Bar ) ) ) )
	{
		return;
	}

	hardware->Notify = notify;

	hardware->NotifyMultiplier = base->Device->ReadConfigLong( cap + VIRTIO_CAP_DATA );
}

// --

BOOL
Virtio_FindRegions( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct PCIDevice *device;

	U32 cap;
	U32 count;
	U32 length;
	U8 type;

	hardware = &base->Hardware;
	device = base->Device;

	if ( ! ( device->ReadConfigWord( PCI_STATUS ) & PCI_STATUS_CAPABILITIES ) )
	{
		return ( FALSE );
	}

	cap = device->ReadConfigByte( PCI_CAP_LIST ) & 0xfc;

	for( count = 0; ( cap >= 0x40 ) && ( count < 48 ); count++ )
	{
		if ( ( cap <= 0xf0 ) && ( device->ReadConfigByte( cap ) == PCI_CAP_VENDOR ) )
		{
			length = device->ReadConfigByte( cap + 2 );

			if ( ( length >= 16 ) && ( length <= 256 - cap ) )
			{
				type = device->ReadConfigByte( cap + 3 );

				switch( type )
				{
					case VIRTIO_CAP_COMMON:
						if ( ! hardware->Common.Length )
						{
							ReadRegion( base, &hardware->Common, cap, 56, 4 );
						}
						break;

					case VIRTIO_CAP_NOTIFY:
						if ( length >= 20 )
						{
							ReadNotify( base, cap );
						}
						break;

					case VIRTIO_CAP_DEVICE:
						if ( ! hardware->Config.Length )
						{
							ReadRegion( base, &hardware->Config, cap, 12, 4 );
						}
						break;

					case VIRTIO_CAP_ACCESS:
						if ( ( length >= 20 ) && ( ! hardware->Access ) )
						{
							hardware->Access = cap;
						}
						break;
				}
			}
		}

		cap = device->ReadConfigByte( cap + 1 ) & 0xfc;
	}

	return ( ( hardware->Common.Length ) && ( hardware->Notify.Length ) &&
		( hardware->Config.Length ) && ( hardware->Access ) );
}

// --

// The PCI configuration window also works when a firmware has left the BAR unmapped.
static U32
SelectWindow( struct PCIAudioBase *base, const struct VirtioRegion *region, U32 offset, U32 size )
{
	struct PCIDevice *device;

	U32 cap;

	device = base->Device;
	cap = base->Hardware.Access;

	device->WriteConfigByte( cap + VIRTIO_CAP_BAR, region->Bar );

	device->WriteConfigLong( cap + VIRTIO_CAP_OFFSET, region->Offset + offset );

	device->WriteConfigLong( cap + VIRTIO_CAP_LENGTH, size );

	return ( cap + VIRTIO_CAP_DATA );
}

// --

U32
Virtio_Read( struct PCIAudioBase *base, const struct VirtioRegion *region, U32 offset, U32 size )
{
	U32 window;

	window = SelectWindow( base, region, offset, size );

	switch( size )
	{
		case 1: return ( base->Device->ReadConfigByte( window ) );
		case 2: return ( base->Device->ReadConfigWord( window ) );
		default: return ( base->Device->ReadConfigLong( window ) );
	}
}

// --

void
Virtio_Write( struct PCIAudioBase *base, const struct VirtioRegion *region, U32 offset, U32 size, U32 value )
{
	U32 window;

	window = SelectWindow( base, region, offset, size );

	switch( size )
	{
		case 1: base->Device->WriteConfigByte( window, value ); break;
		case 2: base->Device->WriteConfigWord( window, value ); break;
		default: base->Device->WriteConfigLong( window, value ); break;
	}
}

// --
