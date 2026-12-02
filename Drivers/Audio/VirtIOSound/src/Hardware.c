
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "VirtioSound.h"
#include <devices/usb2env.h>

// --

#define VIRTIO_BIG_ENDIAN_VAR USB2_ENV( "USB2-VirtIOSound-BigEndian" )

static BOOL
BigEndianPCM( struct DOSIFace *dos )
{
	char setting[4];
	S32 length;

	length = dos->GetVar( VIRTIO_BIG_ENDIAN_VAR, setting, sizeof( setting ), GVF_GLOBAL_ONLY );

	if ( length < 0 )
	{
		length = USB2_ReadEnvArchive( dos, USB2_ENV_ARCHIVE VIRTIO_BIG_ENDIAN_VAR, setting, sizeof( setting ) );
	}

	return ( ( length > 0 ) && ( setting[0] == '1' ) &&
		( ( length == 1 ) || ( ( length == 2 ) && ( setting[1] == '\n' ) ) ) );
}

// --

static BOOL
Reset( struct PCIAudioBase *base )
{
	struct VirtioRegion *common;

	U32 attempt;

	common = &base->Hardware.Common;

	Virtio_Write( base, common, VIRTIO_DEVICE_STATUS, 1, 0 );

	for( attempt = 0; attempt < 4096; attempt++ )
	{
		if ( ! Virtio_Read( base, common, VIRTIO_DEVICE_STATUS, 1 ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

BOOL
PCIAudio_Quiesce( struct PCIAudioBase *base )
{
	U16 command;

	if ( ! base->Hardware.Initialized )
	{
		return ( TRUE );
	}

	if ( Reset( base ) )
	{
		base->Hardware.Initialized = FALSE;

		return ( TRUE );
	}

	command = base->Device->ReadConfigWord( PCI_COMMAND );

	base->Device->WriteConfigWord( PCI_COMMAND, command & ~PCI_COMMAND_MASTER );

	command = base->Device->ReadConfigWord( PCI_COMMAND );

	base->Exec->DebugPrintF( "USB2 Audio: VirtIO Sound device reset failed\n" );

	return ( ! ( command & PCI_COMMAND_MASTER ) );
}

// --

static BOOL
Negotiate( struct PCIAudioBase *base )
{
	struct VirtioRegion *common;

	U8 status;

	common = &base->Hardware.Common;
	status = VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER;

	Virtio_Write( base, common, VIRTIO_DEVICE_STATUS, 1, VIRTIO_STATUS_ACKNOWLEDGE );

	Virtio_Write( base, common, VIRTIO_DEVICE_STATUS, 1, status );

	Virtio_Write( base, common, VIRTIO_DEVICE_FEATURE_SELECT, 4, 1 );

	if ( ! ( Virtio_Read( base, common, VIRTIO_DEVICE_FEATURE, 4 ) & 1 ) )
	{
		return ( FALSE );
	}

	// Select VERSION_1 only, with split queues and message-based PCM.
	Virtio_Write( base, common, VIRTIO_DRIVER_FEATURE_SELECT, 4, 0 );

	Virtio_Write( base, common, VIRTIO_DRIVER_FEATURE, 4, 0 );

	Virtio_Write( base, common, VIRTIO_DRIVER_FEATURE_SELECT, 4, 1 );

	Virtio_Write( base, common, VIRTIO_DRIVER_FEATURE, 4, 1 );

	Virtio_Write( base, common, VIRTIO_DEVICE_STATUS, 1, status | VIRTIO_STATUS_FEATURES_OK );

	return ( Virtio_Read( base, common, VIRTIO_DEVICE_STATUS, 1 ) ==
		( status | VIRTIO_STATUS_FEATURES_OK ) );
}

// --

BOOL
PCIAudio_OpenHardware( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	struct VirtioDMA *dma;
	struct VirtioRegion *common;

	U32 index;
	U16 command;
	U8 status;

	if ( ( ! PCIAudio_Claim( base ) ) || ( ! Virtio_FindRegions( base ) ) || ( ! PCIAudio_AllocateDMA( base ) ) )
	{
		return ( FALSE );
	}

	dma = base->DMA;
	common = &base->Hardware.Common;

	base->Hardware.BigEndianPCM = BigEndianPCM( dos );

	command = ( base->OriginalCommand | PCI_COMMAND_MEMORY | PCI_COMMAND_INT_DISABLE ) & ~PCI_COMMAND_MASTER;
	base->CommandChanged = TRUE;
	base->KeepMasterDisabled = TRUE;

	base->Device->WriteConfigWord( PCI_COMMAND, command );

	if ( base->Device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MASTER )
	{
		return ( FALSE );
	}

	base->Hardware.Initialized = TRUE;

	if ( ( ! Reset( base ) ) || ( ! Negotiate( base ) ) ||
		( Virtio_Read( base, common, VIRTIO_NUM_QUEUES, 2 ) < VIRTIO_QUEUES ) ||
		( ! Virtio_InitQueue( base, VIRTIO_CONTROL, 2 ) ) ||
		( ! Virtio_InitQueue( base, VIRTIO_EVENT, 4 ) ) ||
		( ! Virtio_InitQueue( base, VIRTIO_TX, VIRTIO_RING_ENTRIES ) ) ||
		( ! Virtio_InitQueue( base, VIRTIO_RX, 2 ) ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < 4; index++ )
	{
		Virtio_Desc( base, VIRTIO_EVENT, index, dma->Events[index], sizeof( dma->Events[index] ), VIRTIO_DESC_WRITE, 0 );
	}

	base->Exec->CacheClearE( dma->Events, sizeof( dma->Events ), CACRF_ClearD );

	base->Device->WriteConfigWord( PCI_COMMAND, command | PCI_COMMAND_MASTER );

	if ( ! ( base->Device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MASTER ) )
	{
		return ( FALSE );
	}

	status = VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK;

	Virtio_Write( base, common, VIRTIO_DEVICE_STATUS, 1, status );

	if ( Virtio_Read( base, common, VIRTIO_DEVICE_STATUS, 1 ) != status )
	{
		return ( FALSE );
	}

	for( index = 0; index < 4; index++ )
	{
		Virtio_Offer( base, VIRTIO_EVENT, index );
	}

	return ( Virtio_FindStream( base, dos ) );
}

// --
