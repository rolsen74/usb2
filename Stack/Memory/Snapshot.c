
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

static const struct
{
	enum MEMID ID;
	char Name[32];
} PoolNames[] =
{
	{ MEMID_HCD_4k, "4 KiB buffers" },
	{ MEMID_HCD_8k, "8 KiB buffers" },
	{ MEMID_HCD_20k, "20 KiB buffers" },
	{ MEMID_HCD_64k, "64 KiB buffers" },
	{ MEMID_USBIORequest, "I/O requests" },
	{ MEMID_USBSetupData, "USB setup packets" },
	{ MEMID_USBEndPoint, "Endpoints" },
	{ MEMID_USBEndPointResource, "Endpoint resources" },
	{ MEMID_USBFunction, "Functions" },
	{ MEMID_USBInterfaceGroup, "Interface groups" },
	{ MEMID_USBInterfaceHeader, "Interface headers" },
	{ MEMID_USBInterfaceNode, "Interfaces" },
	{ MEMID_USBConfig, "Configurations" },
	{ MEMID_USBRegister, "Registrations" },
	{ MEMID_USBDriver, "Driver instances" },
	{ MEMID_USBFktDriver, "Driver rules" },
	{ MEMID_USBTask, "Tasks" },
	{ MEMID_USBTaskMsg, "Task messages" },
	{ MEMID_USBHCD, "Host controllers" },
	{ MEMID_EHCI_QH, "EHCI queue heads" },
	{ MEMID_EHCI_TD, "EHCI transfer descriptors" },
	{ MEMID_EHCI_ITD, "EHCI isochronous descriptors" },
	{ MEMID_OHCI_ED, "OHCI endpoint descriptors" },
	{ MEMID_OHCI_TD, "OHCI transfer descriptors" },
	{ MEMID_OHCI_HCCA, "OHCI communication areas" },
	{ MEMID_UHCI_QH, "UHCI queue heads" },
	{ MEMID_UHCI_TD, "UHCI transfer descriptors" },
	{ MEMID_NotifyNode, "Notification registrations" },
	{ MEMID_NotifyMessage, "Notification messages" }
};

_Static_assert( sizeof( PoolNames ) / sizeof( PoolNames[0] ) == MEMID_Last, "Memory pool names must cover all pools" );

// --

SEC_CODE static void
Read_Pool( struct USBBase *usbbase, struct Mem_HeaderNode *h, struct USB2_MemoryPoolStats *stats )
{
	struct Mem_PageNode *page;

	stats->Allocated = 0;
	stats->InUse = 0;
	stats->Bytes.Reserved = 0;

	SEMAPHORE_OBTAIN( &h->mhn_Semaphore );

	if ( h->mhn_Align > 1 )
	{
		for ( page = Header_Head( &h->Mem.Align.Pages ); page; page = Node_Next( page ) )
		{
			stats->Allocated += page->mpn_Total;
			stats->InUse += page->mpn_Total - page->mpn_Free;
			stats->Bytes.Reserved += h->Mem.Align.Real_Size;
		}
	}
	else
	{
		stats->Allocated = h->Mem.Normal.Total_Count;
		stats->InUse = h->Mem.Normal.Total_Count - h->Mem.Normal.Free_Count;
		stats->Bytes.Reserved = (U64) stats->Allocated * h->mhn_Mem_Size;
	}

	stats->Bytes.InUse = (U64) stats->InUse * h->mhn_Mem_Size;

	SEMAPHORE_RELEASE( &h->mhn_Semaphore );
}

// --

SEC_CODE static void
Read_IO_Buffers( struct USBBase *usbbase, struct USB2_MemoryPoolStats *stats )
{
	struct Mem_IOBuffer *buffer;

	stats->Allocated = 0;
	stats->Bytes.InUse = 0;
	stats->Bytes.Reserved = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_IOBufferSemaphore );

	for ( buffer = Header_Head( &usbbase->usb_IOBuffers ); buffer; buffer = Node_Next( buffer ) )
	{
		stats->Allocated++;
		stats->Bytes.InUse += buffer->Length;
		stats->Bytes.Reserved += buffer->Allocated;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_IOBufferSemaphore );

	stats->InUse = stats->Allocated;
}

// --

SEC_CODE S32
Memory_Snapshot( struct USBBase *usbbase, struct USB2_MemoryUsage *usage )
{
	struct Mem_HeaderNode *headers;
	struct Mem_HeaderNode *h;
	struct USB2_MemoryPoolStats stats;
	struct USB2_MemoryBytes *bytes;

	U32 index;

	headers = usbbase->usb_Memory_Headers;

	if ( ! headers )
	{
		return ( FALSE );
	}

	MEM_SET( usage, 0, sizeof( *usage ) );

	for ( index = 0; index < MEMID_Last; index++ )
	{
		h = &headers[index];

		Read_Pool( usbbase, h, &stats );

		bytes = ( h->mhn_Align > 1 ) ? &usage->DMAPools : &usage->ObjectPools;
		bytes->InUse += stats.Bytes.InUse;
		bytes->Reserved += stats.Bytes.Reserved;
	}

	Read_IO_Buffers( usbbase, &stats );

	usage->DMAIOBuffers = stats.Bytes;

	return ( TRUE );
}

// --

SEC_CODE U32
Memory_Pool_Snapshot( struct USBBase *usbbase, PTR buffer, U32 capacity )
{
	struct Mem_HeaderNode *headers;
	struct USB2_MemoryPoolStats stats;

	static const char io_name[sizeof( stats.Name )] = "DMA I/O buffers";
	U8 *out;
	U32 size;
	U32 count;
	U32 index;

	headers = usbbase->usb_Memory_Headers;
	out = buffer;
	size = ( MEMID_Last + 1 ) * sizeof( stats );
	count = MIN( capacity / sizeof( stats ), MEMID_Last + 1 );

	if ( ! headers )
	{
		return ( 0 );
	}

	if ( ! out )
	{
		return ( size );
	}

	for ( index = 0; index < count; index++ )
	{
		if ( index < MEMID_Last )
		{
			MEM_COPY( (PTR) PoolNames[index].Name, stats.Name, sizeof( stats.Name ) );

			Read_Pool( usbbase, &headers[PoolNames[index].ID], &stats );
		}
		else
		{
			MEM_COPY( (PTR) io_name, stats.Name, sizeof( stats.Name ) );

			Read_IO_Buffers( usbbase, &stats );
		}

		MEM_COPY( &stats, out, sizeof( stats ) );

		out += sizeof( stats );
	}

	return ( size );
}

// --
