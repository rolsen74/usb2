
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#ifdef DRV_EHCI
#include "Drivers/EHCI/EHCI.h"
#endif

// --

static struct RealFunctionNode *Find_Function( struct USBBase *usbbase, USB2_ID id );
#ifdef DRV_HID
SEC_CODE U32 HID_Touch_Calibration( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, S32 write );
SEC_CODE U32 HID_Touch_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 history );
SEC_CODE U32 HID_Gamepad_Snapshot( struct USBBase *usbbase, USB2_ID id, U32 tag, PTR buffer, U32 capacity );
#endif

// --

SEC_CODE static S32
StackInfo( struct USBBase *usbbase, struct USB2_StackInfo *info )
{
	struct TimeVal elapsed;
	enum USB2_FullBootState state;

	if ( ! usbbase->usb_ITimer )
	{
		return ( FALSE );
	}

	usbbase->usb_ITimer->GetUpTime( &elapsed );

	usbbase->usb_ITimer->SubTime( &elapsed, &usbbase->usb_StartupTime );

	info->UptimeSeconds = elapsed.Seconds;
	state = usbbase->usb_FullBootState;

	switch( state )
	{
		case USB2_FullBoot_Ready: info->State = USB2_STACK_READY; break;
		case USB2_FullBoot_Failed: info->State = USB2_STACK_FAILED; break;
		default: info->State = USB2_STACK_STARTING; break;
	}

	return ( TRUE );
}

// --

SEC_CODE static S32
PortPath( struct RealFunctionNode *fn, struct USB2_PortPath *path )
{
	struct USB2_HCDNode *hn;
	struct PCIDevice *pci;

	U8 ports[USB2_PORT_PATH_DEPTH];
	U8 bus;
	U8 device;
	U8 function;
	U8 depth;
	U8 index;

	hn = fn->fkt_HCD;
	depth = 0;

	while( fn->fkt_Parent )
	{
		if ( ( depth == USB2_PORT_PATH_DEPTH ) || ( ! fn->fkt_PortNr ) || ( fn->fkt_PortNr > 255 ) )
		{
			return ( FALSE );
		}

		ports[depth++] = fn->fkt_PortNr;
		fn = fn->fkt_Parent;
	}

	if ( ( ! hn ) || ( ! depth ) || ( fn->fkt_Tier != 0 ) )
	{
		return ( FALSE );
	}

	pci = hn->hn_PCIDevice;
	path->IsPCI = ( pci != NULL );
	path->Controller = hn->hn_PCIDevIOBase;
	path->Depth = depth;

	if ( pci )
	{
		pci->GetAddress( & bus, & device, & function );

		path->Controller = ( (U32) bus << 16 ) | ( (U32) device << 8 ) | function;
	}

	for( index = 0; index < depth; index++ )
	{
		path->Ports[index] = ports[depth - index - 1];
	}

	return ( TRUE );
}

// --

SEC_CODE static S32
ISOContinuation( struct RealFunctionNode *fn, struct USB2_ISOContinuation *limits )
{
	struct USB2_HCDNode *hn;

#ifdef DRV_EHCI
	U32 hub;
	U32 port;
#endif

	hn = fn->fkt_HCD;

	if ( ! hn )
	{
		return ( FALSE );
	}

	limits->MaxBatchPackets = 0;
	limits->MinBatchUsecs = 0;

#ifdef DRV_XHCI
	if ( ( hn->hn_HCDType == HCDTYPE_XHCI ) && ( hn->hn_HCD.XHCI.State ) &&
		( hn->hn_HCD.XHCI.State->Contiguous_Frame_ID ) && ( fn->fkt_Speed >= USBSPEED_Full ) )
	{
		limits->MaxPairUsecs = ( XHCI_ISO_FRAME_WINDOW - hn->hn_HCD.XHCI.State->ISO_Lead_Frames - 2 ) * 1000;
		limits->MaxBatchPackets = XHCI_ISO_PAIR_TRBS / 2;
		limits->MinBatchUsecs = ( hn->hn_HCD.XHCI.State->ISO_Lead_Frames + 1U ) * 1000;

		switch ( fn->fkt_Speed )
		{
			case USBSPEED_Full: limits->MaxInCapacity = 1023; break;
			case USBSPEED_High: limits->MaxInCapacity = 3 * 1024; break;
			case USBSPEED_Super: limits->MaxInCapacity = 48 * 1024; break;
			default: return ( FALSE );
		}

		limits->MaxOutCapacity = limits->MaxInCapacity;

		return ( TRUE );
	}
#endif

#ifdef DRV_EHCI
	if ( ( hn->hn_IsEHCI ) && ( hn->hn_HCD.EHCI.FrameList_Size > 5 ) )
	{
		limits->MaxPairUsecs = ( hn->hn_HCD.EHCI.FrameList_Size * 8 - EHCI_ISO_RETRY_LEAD - 8 ) * 125;

		if ( fn->fkt_Speed == USBSPEED_High )
		{
			limits->MaxInCapacity = 3 * 1024;
			limits->MaxOutCapacity = 3 * 1024;

			return ( TRUE );
		}

		if ( ( fn->fkt_Speed == USBSPEED_Full ) && ( EHCI_Get_TT( fn, &hub, &port ) ) )
		{
			limits->MaxInCapacity = 4 * EHCI_SITD_PAYLOAD;
			limits->MaxOutCapacity = 1023;

			return ( TRUE );
		}
	}
#endif

	if ( fn->fkt_Speed == USBSPEED_Full )
	{
		limits->MaxInCapacity = 1023;
		limits->MaxOutCapacity = 1023;

		if ( hn->hn_IsOHCI )
		{
			limits->MaxPairUsecs = 0x8000 * 1000;

			return ( TRUE );
		}

		if ( hn->hn_HCDType == HCDTYPE_UHCI )
		{
			limits->MaxPairUsecs = ( UHCI_ISO_MAX_SPAN - UHCI_ISO_LEAD ) * 1000;

			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE static U32 _main_Attr_Get( struct USB2IFace *Self, USB2_ID id, U32 tag, PTR buffer, U32 buffersize )
{
struct RealFunctionNode *fn;
struct USB2_PortPath path;
struct USB2_StackInfo stack;
struct USB2_MemoryUsage memory;
struct USB2_ISOContinuation iso_continuation;
struct USBBase *usbbase;
U32 value;
U32 len;
PTR mem;

	len = 0;
	mem = NULL;
	fn = NULL;

	usbbase = (PTR) Self->Data.LibBase;

	switch( tag )
	{
		case USB2Tag_Stack_StartupTime:
		{
			if ( ! id )
			{
				len = sizeof( usbbase->usb_StartupTime );
				mem = &usbbase->usb_StartupTime;
			}
			break;
		}

		case USB2Tag_Attr_AHIPlaybackRoute:
		{
			len = sizeof( usbbase->usb_AHIPlaybackRoute );

			if ( ( buffer ) && ( buffersize == len - sizeof( U32 ) ) )
			{
				len = buffersize;
			}

			if ( ( id ) || ( ( buffer ) && ( buffersize < len ) ) )
			{
				return ( 0 );
			}

			if ( buffer )
			{
				SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackRouteLock );

				MEM_COPY( &usbbase->usb_AHIPlaybackRoute, buffer, len );

				SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackRouteLock );
			}

			return ( len );
		}

#ifdef DRV_MSD
		case USB2Tag_Attr_MSDQuirks:
		{
			return ( id ? 0 : MSD_QuirkSnapshot( usbbase, buffer, buffersize ) );
		}
#endif

		case USB2Tag_Attr_Notifications:
		{
			if ( ! id )
			{
				value = USB2_Get_Device_Alerts( usbbase, NULL );
				len = sizeof( value );
				mem = &value;
			}
			break;
		}

		case USB2Tag_Attr_AudioPlaybackPeakWindow:
		{
			struct USB2_AudioPeakWindow window;

			U32 latest;
			U32 sequence;
			U32 pending;
			U32 peak;

			if ( ( id ) || ( ( buffer ) && ( buffersize < sizeof( window ) ) ) )
			{
				return ( 0 );
			}

			if ( buffer )
			{
				MEM_COPY( buffer, &window, sizeof( window ) );

				SEMAPHORE_OBTAIN( &usbbase->usb_AudioPlaybackPeakLock );

				latest = __atomic_load_n( &usbbase->usb_AudioPlaybackPeak, __ATOMIC_RELAXED );
				sequence = latest >> 16;
				pending = MIN( ( sequence - ( window.Previous >> 16 ) ) & 0xffffU, USB2_AUDIO_PEAK_HISTORY );
				peak = latest & 0xffffU;

				while ( pending > 1 )
				{
					pending--;
					peak = MAX( peak, usbbase->usb_AudioPlaybackPeaks[( sequence - pending ) % USB2_AUDIO_PEAK_HISTORY] );
				}

				SEMAPHORE_RELEASE( &usbbase->usb_AudioPlaybackPeakLock );

				window.Peak = ( sequence << 16 ) | peak;

				MEM_COPY( &window, buffer, sizeof( window ) );
			}

			return ( sizeof( window ) );
		}

		case USB2Tag_Attr_AHIUnitPeak:
		case USB2Tag_Attr_AudioPlaybackPeak:
		case USB2Tag_Attr_AudioCapturePeak:
		{
			const U32 *meter;

			if ( ( id >= ( ( tag == USB2Tag_Attr_AHIUnitPeak ) ? USB2_AHI_UNIT_COUNT * 2 : 1 ) ) ||
				( ( buffer ) && ( buffersize < sizeof( value ) ) ) )
			{
				return ( 0 );
			}

			if ( buffer )
			{
				meter = ( tag == USB2Tag_Attr_AHIUnitPeak ) ? &usbbase->usb_AHIUnitPeaks[id] :
					( tag == USB2Tag_Attr_AudioPlaybackPeak ) ? &usbbase->usb_AudioPlaybackPeak : &usbbase->usb_AudioCapturePeak;

				value = __atomic_load_n( meter, __ATOMIC_RELAXED );

				MEM_COPY( &value, buffer, sizeof( value ) );
			}

			return ( sizeof( value ) );
		}

		case USB2Tag_Attr_AHIPlaybackVolume:
		case USB2Tag_Attr_AHIPlaybackControl:
		case USB2Tag_Attr_AHIUnitLevel:
		{
			if ( ( id >= ( ( tag == USB2Tag_Attr_AHIPlaybackVolume ) ? 1 : USB2_AHI_UNIT_COUNT ) ) ||
				( ( buffer ) && ( buffersize < sizeof( value ) ) ) )
			{
				return ( 0 );
			}

			if ( buffer )
			{
				value = USB2_GetAHIPlaybackVolume( usbbase, id );

				if ( ( value & ~USB2_AHI_PLAYBACK_MUTED ) > USB2_AHI_PLAYBACK_VOLUME_FULL )
				{
					return ( 0 );
				}

				if ( ( tag != USB2Tag_Attr_AHIPlaybackControl ) && ( value & USB2_AHI_PLAYBACK_MUTED ) )
				{
					value = 0;
				}

				MEM_COPY( &value, buffer, sizeof( value ) );
			}

			return ( sizeof( value ) );
		}

		case USB2Tag_Attr_NotificationPrefs:
		{
			len = sizeof( struct USB2_NotificationPrefs );

			if ( ( id ) || ( ( buffer ) && ( buffersize < len ) ) )
			{
				return ( 0 );
			}

			if ( buffer )
			{
				USB2_Get_Device_Alerts( usbbase, buffer );
			}

			return ( len );
		}

		case USB2Tag_Attr_DevicePrefs:
		{
			if ( ( id ) || ( ! buffer ) || ( buffersize < sizeof( struct USB2_DevicePrefs ) ) )
			{
				return ( 0 );
			}

			USB2_GetDevicePrefs( usbbase, buffer );

			return ( sizeof( struct USB2_DevicePrefs ) );
		}

		case USB2Tag_Attr_StackInfo:
		{
			if ( StackInfo( usbbase, &stack ) )
			{
				len = sizeof( stack );
				mem = &stack;
			}
			break;
		}

#ifdef DRV_HID
		case USB2Tag_Attr_KeyboardLocks:
		{
			if ( ! id )
			{
				SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

				value = ( usbbase->usb_HID_NumLock ? USB2_KEYLOCK_NUM : 0 ) |
					( ( usbbase->usb_HID_Qualifiers & IEQUALIFIER_CAPSLOCK ) ? USB2_KEYLOCK_CAPS : 0 );

				SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

				mem = &value;
				len = sizeof( value );
			}
			break;
		}

		case USB2Tag_Attr_HIDReports:
		{
			return ( HID_Raw_Snapshot( usbbase, id, buffer, buffersize ) );
		}

		case USB2Tag_Attr_HIDReportDescriptor:
		{
			return ( HID_Raw_Descriptor( usbbase, id, buffer, buffersize ) );
		}

		case USB2Tag_Attr_PIDStates:
		{
			return ( HID_PID_States( usbbase, id, buffer, buffersize ) );
		}

		case USB2Tag_Attr_PIDReportInfo:
		case USB2Tag_Attr_PIDReports:
		{
			return ( HID_PID_Snapshot( usbbase, id, buffer, buffersize, tag == USB2Tag_Attr_PIDReportInfo ) );
		}

		case USB2Tag_Attr_PIDPoolInfo:
		case USB2Tag_Attr_PIDPools:
		{
			return ( HID_PID_Pools( usbbase, id, buffer, buffersize, tag == USB2Tag_Attr_PIDPoolInfo ) );
		}

		case USB2Tag_Attr_HIDTouchCalibration:
		{
			return ( HID_Touch_Calibration( usbbase, id, buffer, buffersize, FALSE ) );
		}

		case USB2Tag_Attr_HIDTouchFrames:
		case USB2Tag_Attr_HIDTouchHistory:
		{
			return ( HID_Touch_Snapshot( usbbase, id, buffer, buffersize, tag == USB2Tag_Attr_HIDTouchHistory ) );
		}

		case USB2Tag_Attr_HIDGamepads:
		case USB2Tag_Attr_HIDGamepadCaps:
		case USB2Tag_Attr_HIDGamepadCollections:
		{
			return ( HID_Gamepad_Snapshot( usbbase, id, tag, buffer, buffersize ) );
		}
#endif

		case USB2Tag_Attr_ActiveIORequests:
		{
			return ( USB2_IORequest_Snapshot( usbbase, buffer, buffersize ) );
		}

		case USB2Tag_Attr_DriverMatches:
		case USB2Tag_Attr_DriverTitles:
		case USB2Tag_Attr_DriverTitleSummary:
		{
			return ( USB2_Driver_Matches( usbbase, id, tag, buffer, buffersize ) );
		}

		case USB2Tag_Attr_DriverClassRules:
		{
			return ( id ? 0 : USB2_Driver_Class_Snapshot( usbbase, buffer, buffersize ) );
		}

		case USB2Tag_Attr_MemoryUsage:
		{
			if ( ( ! id ) && ( Memory_Snapshot( usbbase, &memory ) ) )
			{
				len = sizeof( memory );
				mem = &memory;
			}
			break;
		}

		case USB2Tag_Attr_MemoryPools:
		{
			return ( id ? 0 : Memory_Pool_Snapshot( usbbase, buffer, buffersize ) );
		}

		case USB2Tag_Attr_DeviceSize:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )	// Just Validating ID
			{
				value = sizeof( struct USB2_Device_Desc );
				len	= sizeof( U32 );
				mem = & value ;
			}
			break;
		}

		case USB2Tag_Attr_DeviceDesc:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len	= sizeof( struct USB2_Device_Desc );
				mem = fn->fkt_DeviceDescriptor;
			}
			break;
		}

		case USB2Tag_Attr_HUBSize:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )	// Just Validating ID
			{
				value = sizeof( struct USB2_HUB_Desc );
				len	= sizeof( U32 );
				mem = & value ;
			}
			break;
		}

		case USB2Tag_Attr_HUBDesc:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len	= sizeof( struct USB2_HUB_Desc );
				mem = fn->fkt_HUBDescriptor;
			}
			break;
		}

		case USB2Tag_Attr_HUBPorts:
		{
			fn = Find_Function( usbbase, id );

			if ( ( fn ) && ( fn->fkt_Class == USBCLASS_HUB ) )
			{
				value = fn->fkt_HUBDescriptor ? fn->fkt_HUBDescriptor->NbrPorts : 0;

				if ( ( ! value ) && ( fn->fkt_Tier == 0 ) && ( fn->fkt_HCD ) )
				{
					value = fn->fkt_HCD->hn_HUB_NumPorts;
				}

				len = sizeof( U32 );
				mem = &value;
			}
			break;
		}

		case USB2Tag_Attr_ActiveAlternate:
		{
			struct USB2_InterfaceHeader *ih;

			ih = Interface_LockPublished( usbbase, NULL, &id );

			if ( ih )
			{
				SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

				if ( ( ih->ih_Active ) && ( ! ih->ih_Changing ) )
				{
					value = ih->ih_Active->in_AltNumber;
					len = sizeof( value );
					mem = &value;
				}

				SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

				INTERFACE_UNLOCKHEADER( ih );
			}
			break;
		}

		case USB2Tag_Attr_USBAddress:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				value = fn->fkt_Address;
				len = sizeof( value );
				mem = &value;
			}
			break;
		}

		case USB2Tag_Attr_Speed:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				value = fn->fkt_Speed;
				len = sizeof( value );
				mem = & value;
			}
			break;
		}

		case USB2Tag_Attr_HCDType:
		{
			fn = Find_Function( usbbase, id );

			if ( ( fn ) && ( fn->fkt_HCD ) )
			{
				value = fn->fkt_HCD->hn_HCDType;
				len = sizeof( value );
				mem = &value;
			}
			break;
		}

		case USB2Tag_Attr_HCDController:
		{
			fn = Find_Function( usbbase, id );

			if ( ( fn ) && ( fn->fkt_HCD ) )
			{
				value = fn->fkt_HCD->hn_IsEHCI ? HCDTYPE_EHCI :
					fn->fkt_HCD->hn_IsOHCI ? HCDTYPE_OHCI : fn->fkt_HCD->hn_HCDType;
				len = sizeof( value );
				mem = &value;
			}

			break;
		}

		case USB2Tag_Attr_ISOContinuation:
		{
			fn = Find_Function( usbbase, id );

			if ( ( fn ) && ( ISOContinuation( fn, &iso_continuation ) ) &&
				( ( ! iso_continuation.MaxBatchPackets ) || ( buffersize >= sizeof( iso_continuation ) ) ) )
			{
				len = sizeof( iso_continuation );
				mem = &iso_continuation;
			}

			break;
		}

		case USB2Tag_Attr_PortPath:
		{
			path = (struct USB2_PortPath) { 0 };

			fn = Find_Function( usbbase, id );

			if ( ( fn ) && ( PortPath( fn, & path ) ) )
			{
				len = sizeof( path );
				mem = & path;
			}
			break;
		}

		case USB2Tag_Attr_PortPower:
		{
			fn = Find_Function( usbbase, id );

			SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

			if ( ( fn ) && ( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) )
			{
				value = fn->fkt_PowerState | ( fn->fkt_PowerRequest ? USB2_PORT_POWER_TRANSITION : 0 );
				len = sizeof( value );
				mem = &value;
			}

			SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

			break;
		}

		case USB2Tag_Attr_ConfigSize:
		{
			fn = Find_Function( usbbase, id );

			SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

			if ( ( fn ) && ( fn->fkt_Initialized ) )
			{
				value = fn->fkt_Config_Desc_Size;
				len	= sizeof( U32 );
				mem = & value ;
			}

			SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );
			break;
		}

		case USB2Tag_Attr_ConfigDesc:
		{
			fn = Find_Function( usbbase, id );

			SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

			if ( ( fn ) && ( fn->fkt_Initialized ) )
			{
				len	= fn->fkt_Config_Desc_Size;
				mem = fn->fkt_Config_Desc_Buf;
			}

			SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );
			break;
		}

		case USB2Tag_Attr_BOSDesc:
		case USB2Tag_Attr_BillboardStrings:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				if ( tag == USB2Tag_Attr_BOSDesc )
				{
					len = fn->fkt_BOSSize;
					mem = fn->fkt_BOSDescriptor;
				}
				else
				{
					len = fn->fkt_BillboardStringsSize;
					mem = fn->fkt_BillboardStrings;
				}
			}
			break;
		}

		case USB2Tag_Attr_ManufacturerStr:
		case USB2Tag_Attr_ProductStr:
		case USB2Tag_Attr_SerialStr:
		{
			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				if ( tag == USB2Tag_Attr_ManufacturerStr )
				{
					len = fn->fkt_ManufacturerStrLen;
					mem = fn->fkt_ManufacturerStr;
				}
				else if ( tag == USB2Tag_Attr_ProductStr )
				{
					len = fn->fkt_DeviceStrLen;
					mem = fn->fkt_DeviceStr;
				}
				else
				{
					len = fn->fkt_SerialStrLen;
					mem = fn->fkt_SerialStr;
				}
			}
			break;
		}

		default:
		{
			break;
		}
	}

	if (( mem ) && ( buffer ))
	{
		len = MIN( buffersize, len );

		if ( len )
		{
			MEM_COPY( mem, buffer, len );
		}
	}
	else if ( ( ! mem ) || ( ( tag != USB2Tag_Attr_BOSDesc ) && ( tag != USB2Tag_Attr_BillboardStrings ) ) )
	{
		len = 0;
	}

	if ( fn )
	{
		SEMAPHORE_RELEASE( & usbbase->usb_Fkt_Semaphore );
	}

	return( len );
}

// --

static struct RealFunctionNode *Find_Function( struct USBBase *usbbase, USB2_ID id )
{
struct RealFunctionNode *fn;
struct USB2_Node *n;

	SEMAPHORE_OBTAIN( & usbbase->usb_Fkt_Semaphore );

	fn = NULL;

	n = usbbase->usb_Fkt_Header.uh_Tail;

	while( n )
	{
		fn = n->un_Data;

		if (( fn ) && ( fn->fkt_NotifyID == id ))
		{
			break;
		}

		n = n->un_Prev;
	}

	if ( ! n )
	{
		fn = NULL;
	}

	if ( ! fn )
	{
		SEMAPHORE_RELEASE( & usbbase->usb_Fkt_Semaphore );
	}

	return(	fn );
}

// --

#if 0


static struct USB2_HCDNode *			Find_HCD(		struct USBBase *usbbase, uint64 id );
static struct USB2_FunctionNode *	Find_Function(	struct USBBase *usbbase, uint64 id );
static struct USB2_InterfaceNode *	Find_Interface( struct USBBase *usbbase, uint64 id );


/* -- Stack Attriubute -- */

/// Stack Get Attribute

U32 _main_Stack_GetAttribute( struct USB2IFace *Self, uint64 id, U32 tag, APTR buffer, U32 buffersize )
{
struct USB2_ConfigNode *cfgnode;
struct USB2_InterfaceNode *ifcnode;
struct USB2_FunctionNode *fn;
struct USB2_HCDNode *hn;
struct USBBase *usbbase;
U32 retval;
U32 len;
U32 l;
APTR data;

	usbbase = (APTR)Self->Data.LibBase;

	retval	= 0;

	data	= NULL;

	len		= 0;

	fn		= NULL;

	l		= 0;

	ifcnode	= NULL;

	if ( ! buffer )
	{
		SHOWMSG( "Storage Pointer is missing" );
		goto bailout;
	}

	switch( tag )
	{
		case USB2Tag_Stack_StartupTime:
		{
			SHOWMSG( "USB2Tag_Stack_StartupTime" );

			len		= sizeof( struct TimeVal );
			data	= &usbbase->usb_StartupTime;
			break;
		}

		case USB2Tag_Stack_Status:
		{
			SHOWMSG( "USB2Tag_Stack_Status" );

			len		= sizeof( U32 );
			data	= &usbbase->usb_StackStatus;
			break;
		}

		case USB2Tag_HCD_Type:
		{
			SHOWMSG( "USB2Tag_HCD_Type" );

			hn = Find_HCD( usbbase, id );

			if ( hn )
			{
				len		= sizeof( U32 );
				data	= &hn->hn_HCDType;
			}
			break;
		}

		case USB2Tag_HCD_Index:
		{
			SHOWMSG( "USB2Tag_HCD_Index" );

			hn = Find_HCD( usbbase, id );

			if ( hn )
			{
				len		= sizeof( U32 );
				data	= &hn->hn_HCDIndex;
			}
			break;
		}

		case USB2Tag_FKT_DeviceDescriptor:
		{
			SHOWMSG( "USB2Tag_FKT_DeviceDescriptor" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= sizeof( struct USB2_DeviceDescriptor );
				data	= fn->fkt_DeviceDescriptor;
			}
			break;
		}

		case USB2Tag_FKT_HUBDescriptor:
		{
			SHOWMSG( "USB2Tag_FKT_HUBDescriptor" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= sizeof( struct USB2_HUBDescriptor );
				data	= fn->fkt_HUBDescriptor;
			}
			break;
		}

		case USB2Tag_FKT_ConfigDescriptor:
		{
			SHOWMSG( "USB2Tag_FKT_ConfigDescriptor" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= fn->fkt_ConfigDescriptorSize;
				data	= fn->fkt_ConfigDescriptor;
			}
			break;
		}

		case USB2Tag_FKT_ConfigDescriptorSize:
		{
			SHOWMSG( "USB2Tag_FKT_ConfigDescriptorSize" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= sizeof( U32 );
				data	= &fn->fkt_ConfigDescriptorSize;
			}
			break;
		}

		case USB2Tag_FKT_ManufacturerStr:
		{
			SHOWMSG( "USB2Tag_FKT_ManufacturerStr" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= fn->fkt_ManufacturerStrLen;
				data	= fn->fkt_ManufacturerStr;
			}
			break;
		}

		case USB2Tag_FKT_ProductStr:
		{
			SHOWMSG( "USB2Tag_FKT_ProductStr" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= fn->fkt_ProductStrLen;
				data	= fn->fkt_ProductStr;
			}
			break;
		}

		case USB2Tag_FKT_SerialStr:
		{
			SHOWMSG( "USB2Tag_FKT_SerialStr" );

			fn = Find_Function( usbbase, id );

			if ( fn )
			{
				len		= fn->fkt_SerialStrLen;
				data	= fn->fkt_SerialStr;
			}
			break;
		}

		case USB2Tag_CFG_String:
		{
			SHOWMSG( "USB2Tag_CFG_String" );

			fn = Find_Function( usbbase, id );
			cfgnode = ( fn ) ? fn->fkt_ConfigActive : NULL;

			if ( cfgnode )
			{
				len		= cfgnode->cfg_StringLen;
				data	= cfgnode->cfg_String;
			}
			break;
		}

		case USB2Tag_IFC_String:
		{
			SHOWMSG( "USB2Tag_IFC_String" );

			ifcnode = Find_Interface( usbbase, id );

			if ( ifcnode )
			{
				len		= ifcnode->ifc_StringLen;
				data	= ifcnode->ifc_String;
			}
			break;
		}

//#define USB2Tag_Prefs_HUB_EnableTT	   ( USB2Tag_Dummy + 59 )   // v1.6  - U32

//#define USB2Tag_Prefs_HID_Protocol	   ( USB2Tag_Dummy + 60 )   // v1.6  - U32

		default:
		{
			SHOWMSG( "Unknown TagID (0x%08lx)", id );
			goto bailout;
		}
	}

	l = MIN( len, buffersize );

	SHOWMSG( "Data: %p, Len: %ld, Buffer: %p", data, l, buffer );

	if (( data ) && ( l ))
	{
		MEM_COPY( data, buffer, l );
	}

	retval = l;

bailout:

	if (( ifcnode ) || ( fn ))
	{
		SEMAPHORE_RELEASE( &usbbase->usb_USBFunctionSemaphore );
	}
	return(		retval );
}

///
/// Stack Set Attribute

U32 _main_Stack_SetAttribute( struct USB2IFace *Self, uint64 id UNUSED, U32 tag, APTR buffer, U32 buffersize )
{
//struct ExecIFace *IExec;
struct USBBase *usbbase;
U32 retval;
U32 len;
U32 l;
APTR data;

	usbbase	= (APTR)Self->Data.LibBase;

//	  IExec	  = usbbase->usb_IExec;

	retval	= 0;

	len		= 0;

	if ( ! buffer )
	{
		SHOWMSG( "Storage Pointer is missing" );
		goto bailout;
	}

	switch( tag )
	{


		default:
		{
			SHOWMSG( "Unknown TagID (0x%08lx)", id );
			goto bailout;
		}
	}

	l = MIN( len, buffersize );

	if ( l )
	{
		MEM_COPY( data, buffer, l );
//		  IExec->CopyMem( data, buffer, l );
	}

	retval = l;

bailout:
	return(		retval );
}

///

/* -- Internal -- */

/// Find HCD

static struct USB2_HCDNode *Find_HCD( struct USBBase *usbbase, uint64 id )
{
struct USB2_HCDNode *hcd;
//struct ExecIFace *IExec;

//	  IExec = usbbase->usb_IExec;

	hcd = usbbase->usb_HCDHeader.uh_Head;

	while( hcd )
	{
		if ( hcd->hn_NotifyID == id )
		{
			break;
		}
		else
		{
			hcd = hcd->hn_Node.un_Next;
		}
	}

	return(	hcd );
}


static struct USB2_InterfaceNode *Find_Interface( struct USBBase *usbbase, uint64 id )
{
struct USB2_ConfigNode *cfg;
struct USB2_InterfaceHeader *ih;
struct USB2_InterfaceGroup *ig;
struct USB2_InterfaceNode *in;
struct USB2_InterfaceNode *retval;
struct USB2_FunctionNode *fkt;

	retval = NULL;

	SEMAPHORE_OBTAIN( &usbbase->usb_USBFunctionSemaphore );

	fkt = usbbase->usb_USBFunctionHeader.uh_Head;

	while( fkt )
	{
		cfg = fkt->fkt_Configs.uh_Head;

		while( cfg )
		{
			ig = cfg->cfg_InterfaceGroups.uh_Head;

			while( ig )
			{
				ih = ig->ifc_Group.uh_Head;

				while( ih )
				{
					in = ih->ifc_AltSettings.uh_Head;

					while( in )
					{
						if ( in->ifc_StringID == id )
						{
							retval = in;
							break;
						}
						else
						{
							in = Node_Next( in );
						}
					}
			
					if ( retval )
					{
						break;
					}

					ih = Node_Next( ih );
				}

				if ( retval )
				{
					break;
				}

				ig = Node_Next( ig );
			}

			if ( retval )
			{
				break;
			}

			cfg = Node_Next( cfg );
		}

		if ( retval )
		{
			break;
		}

		fkt = Node_Next( fkt );
	}

	if ( ! retval )
	{
		SEMAPHORE_RELEASE( &usbbase->usb_USBFunctionSemaphore );
	}

	return(	retval );
}

// --



#endif

// --
