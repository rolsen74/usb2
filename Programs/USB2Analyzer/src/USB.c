
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --
struct MsgPort *			USB2MsgPort				= NULL;
U32							USB2MsgPortBit			= 0;
struct IORequest *			USB2IOReq				= NULL;
struct Device *				USB2Base				= NULL;
struct USB2IFace *			IUSB2					= NULL;
// --
static struct MsgPort *		USBNotifyMsgPort		= NULL;
static PTR					USBHCDNotify			= NULL;
static PTR					USBFktNotify			= NULL;
static PTR					USBIfcNotify			= NULL;
static PTR					USBIONotify				= NULL;
U32							USBNotifyBit			= 0;
// --

static S32 Handle_Notify_HCD( struct USB2_NotifyMessage *msg, struct List *removed );
static S32 Handle_Notify_Function( struct USB2_NotifyMessage *msg, struct List *removed );
static S32 Handle_Notify_Interface( struct USB2_NotifyMessage *msg, struct List *removed );

// --

S32 USB_Setup( S32 capture )
{
S32 retval;

	retval = FALSE;

	USB2MsgPort = AllocSysObjectTags( ASOT_PORT,
		TAG_END
	);

	if ( ! USB2MsgPort )
	{
		DebugPrintF( "Error Creating USB Device MsgPort\n" );
		goto bailout;
	}

	USB2MsgPortBit = 1UL << USB2MsgPort->mp_SigBit;

	USB2IOReq = (PTR)AllocSysObjectTags( ASOT_IOREQUEST,
		ASOIOR_ReplyPort,	USB2MsgPort,
		ASOIOR_Size,		sizeof( struct IORequest ),
		TAG_END
	);

	if ( ! USB2IOReq )
	{
		DebugPrintF( "Error Creating USB Device IORequest\n" );
		goto bailout;
	}

	if ( OpenDevice( "usb2.device", 0, USB2IOReq, 0 ))
	{
		DebugPrintF( "Error Opening usb2.device\n" );
		goto bailout;
	}

	USB2Base = (PTR) USB2IOReq->io_Device;
	IUSB2 = (PTR) GetInterface( (PTR) USB2Base, "main", 1, NULL );

	if ( ! IUSB2 )
	{
		DebugPrintF( "Error Obtaining USB Interface\n" );
		goto bailout;
	}

	USBNotifyMsgPort = AllocSysObjectTags( ASOT_PORT,
		TAG_END
	);

	if ( ! USBNotifyMsgPort )
	{
		DebugPrintF( "Error allocating MsgPort" );
		goto bailout;
	}

	USBNotifyBit = 1UL << USBNotifyMsgPort->mp_SigBit;

	USBHCDNotify = USB2_Notify_Add( USBNT_HCD, USBNotifyMsgPort );

	if ( ! USBHCDNotify )
	{
		DebugPrintF( "Error setting up USB Notify" );
		goto bailout;
	}

	USBFktNotify = USB2_Notify_Add( USBNT_Function, USBNotifyMsgPort );

	if ( ! USBFktNotify )
	{
		DebugPrintF( "Error setting up USB Notify" );
		goto bailout;
	}

	USBIfcNotify = USB2_Notify_Add( USBNT_Interface, USBNotifyMsgPort );

	if ( ! USBIfcNotify )
	{
		DebugPrintF( "Error setting up USB Notify" );
		goto bailout;
	}

	if ( ( capture ) && ( ( USB2Base->dd_Library.lib_Version > 1 ) ||
		( USB2Base->dd_Library.lib_Revision >= 123 ) ) )
	{
		USBIONotify = USB2_Notify_Add( USBNT_IORequest, USBNotifyMsgPort );
	}

	retval = TRUE;

bailout:

	return( retval );
}

// --

S32
USB_Has_Capture( void )
{
	return ( USBIONotify != NULL );
}

// --

S32
USB_Has_Active_IO( void )
{
	return ( ( USB2Base->dd_Library.lib_Version > 1 ) || ( USB2Base->dd_Library.lib_Revision >= 124 ) );
}

// --

void
USB_Get_Stack_Version( U16 *version, U16 *revision )
{
	*version = USB2Base->dd_Library.lib_Version;
	*revision = USB2Base->dd_Library.lib_Revision;
}

// --

S32
USB_Set_Capture_Filter( const struct USB2_IOCaptureTarget *targets, U32 count )
{
	struct USB2_IOCaptureFilter filter;

	if ( ! USBIONotify )
	{
		return ( FALSE );
	}

	filter.Subscription = USBIONotify;
	filter.Count = count;
	filter.Targets = targets;

	return ( USB2_Attr_Set( 0, USB2Tag_Attr_IOCaptureFilter, &filter, sizeof( filter ) ) == sizeof( filter ) );
}

// --

void USB_Cleanup( void )
{
PTR msg;

	if ( USBIONotify )
	{
		USB2_Notify_Remove( USBIONotify );
		USBIONotify = NULL;
	}

	if ( USBIfcNotify )
	{
		USB2_Notify_Remove( USBIfcNotify );
		USBIfcNotify = NULL;
	}

	if ( USBFktNotify )
	{
		USB2_Notify_Remove( USBFktNotify );
		USBFktNotify = NULL;
	}

	if ( USBHCDNotify )
	{
		USB2_Notify_Remove( USBHCDNotify );
		USBHCDNotify = NULL;
	}

	if ( USBNotifyMsgPort )
	{
		while(( msg = GetMsg( USBNotifyMsgPort )))
		{
			ReplyMsg( msg );
		}

		FreeSysObject( ASOT_PORT, USBNotifyMsgPort );
		USBNotifyMsgPort = NULL;
	}

	if ( IUSB2 )
	{
		DropInterface( (PTR) IUSB2 );
		IUSB2 = NULL;
	}

	if ( USB2Base )
	{
		CloseDevice( USB2IOReq );
		USB2Base = NULL;
	}

	if ( USB2IOReq )
	{
		FreeSysObject( ASOT_IOREQUEST, USB2IOReq );
		USB2IOReq = NULL;
	}

	if ( USB2MsgPort )
	{
		FreeSysObject( ASOT_PORT, USB2MsgPort );
		USB2MsgPort = NULL;
	}
}

// --

void Handle_Notify( S32 refreshTree )
{
struct USB2_NotifyMessage *msg;
struct USB2_FktNode *node;
struct List removed;
struct List capture;

S32 rebuild;

	rebuild = refreshTree;

	NewList( &removed );

	NewList( &capture );

	while(( msg = (PTR) GetMsg( USBNotifyMsgPort )))
	{
		switch( msg->nm_Type )
		{
			case USBNT_HCD:
			{
				rebuild |= Handle_Notify_HCD( msg, &removed );
				break;
			}

			case USBNT_Function:
			{
				rebuild |= Handle_Notify_Function( msg, &removed );
				break;
			}

			case USBNT_Interface:
			{
				rebuild |= Handle_Notify_Interface( msg, &removed );
				break;
			}

			case USBNT_IORequest:
			{
				AddTail( &capture, &msg->nm_Message.mn_Node );

				continue;
			}

			default:
			{
				DebugPrintF( "Unknown Notify Type #%u\n", msg->nm_Type );
				break;
			}
		}

		ReplyMsg( & msg->nm_Message );
	}

	if ( ( rebuild ) && ( Main_WinObject ) )
	{
		Build_Device_Tree();
	}

	// The old list browser rows borrow these nodes until the tree is rebuilt.
	while( ( node = (PTR) RemHead( &removed ) ) )
	{
		FktNode_Delete( node );
	}

	// Keep the capture messages outstanding until this batch is displayed.
	if ( ! IsListEmpty( &capture ) )
	{
		Show_IO_Capture( &capture );

		while( ( msg = (PTR) RemHead( &capture ) ) )
		{
			ReplyMsg( &msg->nm_Message );
		}
	}
}

// --

static STR HCDNames[HCDTYPE_Last] =
{
	[HCDTYPE_UHCI]		= "UHCI",	// PCI
	[HCDTYPE_OHCI]		= "OHCI",	// PCI
	[HCDTYPE_EHCI]		= "EHCI",	// PCI
	[HCDTYPE_XHCI]		= "XHCI",	// PCI
	[HCDTYPE_TABOR]		= "EHCI",	// Tabor Onboard EHCI controller (A1222)
	[HCDTYPE_P5020]		= "EHCI",	// X5020 Onboard EHCI Controller
	[HCDTYPE_P5040]		= "EHCI",	// X5040 Onboard EHCI Controller
	[HCDTYPE_SAM440]	= "OHCI",	// SAM440 Onboard OHCI controller
	[HCDTYPE_SAM460]	= "OHCI",	// SAM460 Onboard OHCI controller
};

static S32 Handle_Notify_HCD( struct USB2_NotifyMessage *msg, struct List *removed )
{
struct USB2_FktNode *node;
STR name;
S32 rebuild;

	rebuild = FALSE;

	switch( msg->nm_Command )
	{
		case USBNC_Adding:
		{
			node = FktNode_Alloc( TYPE_HCD, msg->nm_ID );

			if ( ! node )
			{
				break;
			}

			if ( msg->nm_Data.nm_HCD.nm_Type < HCDTYPE_Last )
			{
				name = HCDNames[msg->nm_Data.nm_HCD.nm_Type];
			}
			else
			{
				name = NULL;
			}

			if ( name )
			{
				name = ASPrintf( "%s #%ld", name, msg->nm_Data.nm_HCD.nm_Index );
			}
			else
			{
				name = ASPrintf( "Unknown #%ld", msg->nm_Data.nm_HCD.nm_Index );
			}

			node->Name = name;
			node->HCDType = msg->nm_Data.nm_HCD.nm_Type;

			// --

			AddTail( & DeviceTreeUSBList, (PTR) node );

			rebuild = TRUE;
			break;
		}

		case USBNC_Updating:
		{
			node = FktNode_Find( & DeviceTreeUSBList, msg->nm_ID );

			if ( node )
			{

				// There are nothing that can change atm

			}
			break;
		}

		case USBNC_Removing:
		{
			node = FktNode_Find( & DeviceTreeUSBList, msg->nm_ID );

			if ( node )
			{
				Remove( (PTR) node );

				AddTail( removed, &node->Node );

				rebuild = TRUE;
			}
			break;
		}

		default:
		{
			DebugPrintF( "HCD : Unknown : %lx\n", msg->nm_ID );
			break;
		}
	}

	return(	rebuild );
}

// --

static void
Read_Device_String( USB2_ID id, U32 tag, STR text, U32 size )
{
	U8 descriptor[255];
	U32 actual;
	U32 length;
	U32 index;
	U32 used;
	U16 code;

	text[0] = 0;
	used = 0;

	actual = USB2_Attr_Get( id, tag, descriptor, sizeof( descriptor ) );

	if ( actual < 4 )
	{
		return;
	}

	length = descriptor[0];

	if ( ( length < 4 ) || ( length > actual ) || ( length & 1 ) || ( descriptor[1] != DSCTYPE_String ) )
	{
		return;
	}

	for( index = 2; ( index < length ) && ( used + 1 < size ); index += 2 )
	{
		code = descriptor[index] | ( (U16) descriptor[index + 1] << 8 );

		if ( ! code )
		{
			break;
		}

		text[used++] = ( ( code >= 32 && code < 127 ) || ( code >= 160 && code <= 255 ) ) ? code : '?';
	}

	text[used] = 0;
}

// --

static S32 Handle_Notify_Function( struct USB2_NotifyMessage *msg, struct List *removed )
{
struct USB2_HUB_Desc HUBDsc;
struct USB2_FktNode *parent;
struct USB2_FktNode *node;
struct USB2_FktNode *child;
U32 ports;
S32 rebuild;

	rebuild = FALSE;

	switch( msg->nm_Command )
	{
		case USBNC_Adding:
		{
			if ( FktNode_Find( & DeviceTreeUSBList, msg->nm_ID ) )
			{
				break;
			}

			parent = FktNode_Find( & DeviceTreeUSBList, msg->nm_Data.nm_Function.nm_Parent_ID );

			if ( ! parent )
			{
				DebugPrintF( "USB2Analyzer: Cannot add device %llu, parent %llu is missing\n",
					(unsigned long long) msg->nm_ID,
					(unsigned long long) msg->nm_Data.nm_Function.nm_Parent_ID );
				break;
			}

			node = FktNode_Alloc( TYPE_FUNCTION, msg->nm_ID );

			if ( ! node )
			{
				DebugPrintF( "Error Allocating Memory" );
				break;
			}

			node->Port	= msg->nm_Data.nm_Function.nm_PortNr;
			node->HCD_ID = msg->nm_Data.nm_Function.nm_HCD_ID;

			// --

			if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_DeviceDesc,
				& node->DevDsc, sizeof( node->DevDsc ) ) != sizeof( node->DevDsc ) )
			{
				FktNode_Delete( node );
				break;
			}

			// --

			if ( node->DevDsc.DeviceClass == USBCLASS_HUB )
			{
				ports = 0;

				if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_HUBPorts,
					& ports, sizeof( ports ) ) != sizeof( ports ) )
				{
					if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_HUBDesc,
						& HUBDsc, sizeof( HUBDsc ) ) == sizeof( HUBDsc ) )
					{
						ports = HUBDsc.NbrPorts;
					}
				}

				node->Ports = ports;

				if ( node->Ports )
				{
					node->Functions = AllocVecTags( node->Ports * sizeof( *node->Functions ),
						AVT_Clear, 0,
						TAG_END
					);

					if ( ! node->Functions )
					{
						DebugPrintF( "Error Allocating Memory" );
						FktNode_Delete( node );
						break;
					}
				}
			}

			if ( ( parent->Functions ) &&
				( ( node->Port < 1 ) || ( node->Port > parent->Ports ) ) )
			{
				FktNode_Delete( node );
				break;
			}

			// --

			if ( ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_ConfigSize,
				& node->CfgSize, sizeof( U32 ) ) != sizeof( U32 ) ) ||
				( node->CfgSize <= 0 ) || ( node->CfgSize > 65535 ) )
			{
				FktNode_Delete( node );
				break;
			}
			// IUSB2->Stack_GetAttribute( msg->nm_ID, USB2Tag_FKT_ConfigDescriptorSize, &node->Data.Function.ConfigSize, sizeof( U32 ));

			node->CfgDesc = AllocVecTags( node->CfgSize + 2,	// Adding empty Type+Len
				AVT_Clear, 0,
				TAG_END
			);

			if ( ! node->CfgDesc )
			{
				FktNode_Delete( node );
				break;
			}

			if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_ConfigDesc,
				node->CfgDesc, (U32) node->CfgSize ) != (U32) node->CfgSize )
			{
				FktNode_Delete( node );
				break;
			}
			// IUSB2->Stack_GetAttribute( msg->nm_ID, USB2Tag_FKT_ConfigDescriptor, node->Data.Function.ConfigDesc, node->Data.Function.ConfigSize );

			// --

			node->Speed = ~0U;

			USB2_Attr_Get( node->ID, USB2Tag_Attr_Speed, & node->Speed, sizeof( node->Speed ) );

			Read_Device_String( node->ID, USB2Tag_Attr_ManufacturerStr, node->ManufacturerStr, sizeof( node->ManufacturerStr ) );

			Read_Device_String( node->ID, USB2Tag_Attr_ProductStr, node->ProductStr, sizeof( node->ProductStr ) );

			Read_Device_String( node->ID, USB2Tag_Attr_SerialStr, node->SerialStr, sizeof( node->SerialStr ) );

			// --

			if ( parent->Functions )
			{
				parent->Functions[ node->Port-1 ] = node;
			}

			AddTail( & parent->Header, (PTR) node );

			rebuild = TRUE;
			break;
		}

		case USBNC_Updating:
		{
			node = FktNode_Find( & DeviceTreeUSBList, msg->nm_ID );

			if ( node )
			{
				if ( node->DevDsc.DeviceClass == USBCLASS_HUB )
				{
					ports = 0;

					if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_HUBPorts,
						& ports, sizeof( ports ) ) != sizeof( ports ) )
					{
						if ( USB2_Attr_Get( msg->nm_ID, USB2Tag_Attr_HUBDesc,
							& HUBDsc, sizeof( HUBDsc ) ) == sizeof( HUBDsc ) )
						{
							ports = HUBDsc.NbrPorts;
						}
					}

					if ( ( node->Ports == 0 ) && ( ports > 0 ) )
					{
						node->Functions = AllocVecTags( ports * sizeof( *node->Functions ),
							AVT_Clear, 0,
							TAG_END
						);

						if ( node->Functions )
						{
							node->Ports = ports;

							for ( child = (PTR) GetHead( & node->Header ); child;
								child = (PTR) GetSucc( (PTR) child ) )
							{
								if ( ( child->Type == TYPE_FUNCTION ) &&
									( child->Port >= 1 ) && ( child->Port <= node->Ports ) )
								{
									node->Functions[child->Port-1] = child;
								}
							}
						}
					}

					// The descriptor can become available with the port count unchanged.
					rebuild = TRUE;
				}
			}
			break;
		}

		case USBNC_Removing:
		{
			node = FktNode_Find( & DeviceTreeUSBList, msg->nm_ID );

			// Removing a hub also removes all descendants from this tree.
			if ( ! node )
			{
				break;
			}

			parent = FktNode_Find( & DeviceTreeUSBList, msg->nm_Data.nm_Function.nm_Parent_ID );

			if ( ( parent ) && ( parent->Functions ) &&
				( node->Port >= 1 ) && ( node->Port <= parent->Ports ) &&
				( parent->Functions[node->Port-1] == node ) )
			{
				parent->Functions[ node->Port-1 ] = NULL;
			}

			Remove( (PTR) node );

			AddTail( removed, &node->Node );

			rebuild = TRUE;
			break;
		}

		default:
		{
			break;
		}
	}

	return(	rebuild );
}

// --

static void
Select_Interface_Descriptor( struct USB2_FktNode *node, struct USB2_FktNode *parent,
	const struct USB2_NotifyMessage *msg )
{
	struct USB2_Descriptor *dsc;
	struct USB2_Config_Desc *config;
	struct USB2_Interface_Desc *interface;

	const U8 *bytes;
	U32 number;
	S32 config_length;
	S32 length;

	dsc = (PTR) parent->CfgDesc;
	length = parent->CfgSize;
	config_length = 0;
	number = ~0U;
	node->IfcDesc = NULL;
	node->IfcSize = 0;
	node->Config = msg->nm_Data.nm_Interface.nm_Config_Nr;
	node->InterfaceNumber = msg->nm_Data.nm_Interface.nm_Interface_Nr;
	node->Speed = parent->Speed;
	node->DevDsc = parent->DevDsc;
	node->FunctionID = parent->ID;

	while ( ( dsc ) && ( length >= 2 ) )
	{
		if ( ( dsc->Length < 2 ) || ( dsc->Length > length ) )
		{
			break;
		}

		if ( ( dsc->DescriptorType == DSCTYPE_Configuration ) &&
			( dsc->Length >= sizeof( *config ) ) )
		{
			config = (PTR) dsc;
			number = config->ConfigurationValue;
			bytes = (const U8 *) dsc;
			config_length = bytes[2] | ( (U32) bytes[3] << 8 );
		}
		else if ( ( dsc->DescriptorType == DSCTYPE_Interface ) &&
			( dsc->Length >= sizeof( *interface ) ) &&
			( number == node->Config ) && ( dsc->Length <= config_length ) )
		{
			interface = (PTR) dsc;

			if ( ( interface->InterfaceNumber == node->InterfaceNumber ) &&
				( interface->AlternateSetting == msg->nm_Data.nm_Interface.nm_Interface_AltNr ) )
			{
				node->IfcDesc = interface;
				node->IfcSize = ( config_length < length ) ? config_length : length;

				return;
			}
		}

		config_length -= dsc->Length;
		length -= dsc->Length;
		dsc = (PTR) ( (U8 *) dsc + dsc->Length );
	}
}

// --

static S32
Handle_Notify_Interface( struct USB2_NotifyMessage *msg, struct List *removed )
{
	struct USB2_FktNode *parent;
	struct USB2_FktNode *node;

	node = FktNode_Find( & DeviceTreeUSBList, msg->nm_ID );

	if ( msg->nm_Command == USBNC_Removing )
	{
		if ( ! node )
		{
			return ( FALSE );
		}

		Remove( (PTR) node );

		AddTail( removed, &node->Node );

		return ( TRUE );
	}

	if ( ( msg->nm_Command != USBNC_Adding ) && ( msg->nm_Command != USBNC_Updating ) )
	{
		return ( FALSE );
	}

	parent = FktNode_Find( & DeviceTreeUSBList, msg->nm_Data.nm_Interface.nm_Function_ID );

	if ( ! parent )
	{
		return ( FALSE );
	}

	if ( node )
	{
		Select_Interface_Descriptor( node, parent, msg );

		return ( TRUE );
	}

	node = FktNode_Alloc( TYPE_INTERFACE, msg->nm_ID );

	if ( ! node )
	{
		return ( FALSE );
	}

	Select_Interface_Descriptor( node, parent, msg );

	AddTail( & parent->Header, (PTR) node );

	return ( TRUE );
}

// --

static STR
GetCDCClassName( U32 subclass )
{
	static STR const names[] =
	{
		[0x01] = "CDC Direct Line Control",
		[0x02] = "CDC Abstract Control Model (ACM)",
		[0x03] = "CDC Telephone Control",
		[0x04] = "CDC Multi-Channel Control (ISDN)",
		[0x05] = "CDC CAPI Control",
		[0x06] = "CDC Ethernet Networking Control (ECM)",
		[0x07] = "CDC ATM Networking Control",
		[0x08] = "CDC Wireless Handset Control (WHCM)",
		[0x09] = "CDC Device Management (DMM)",
		[0x0a] = "CDC Mobile Direct Line (MDLM)",
		[0x0b] = "CDC Object Exchange (OBEX)",
		[0x0c] = "CDC Ethernet Emulation Model (EEM)",
		[0x0d] = "CDC Network Control Model (NCM)",
		[0x0e] = "CDC Mobile Broadband Interface Model (MBIM)",
	};

	if ( ( subclass < sizeof( names ) / sizeof( names[0] ) ) && ( names[subclass] ) )
	{
		return ( names[subclass] );
	}

	return ( "Communications and CDC Control" );
}

// --

STR GetClassName( U32 class, U32 subclass, U32 protocol )
{
STR name;

	switch( class )
	{
		case USBCLASS_Audio:
		{
			switch( subclass )
			{
				case 0x01:
				{
					name = "Audio Control";
					break;
				}

				case 0x02:
				{
					name = "Audio Streaming";
					break;
				}

				case 0x03:
				{
					name = "Audio MIDI Streaming";
					break;
				}

				default:
				{
					name = "Audio";
					break;
				}
			}
			break;
		}

		case USBCLASS_CDC_Control:
		{
			name = GetCDCClassName( subclass );
			break;
		}

		case USBCLASS_HID:
		{
			name = "HID Device";

			if ( subclass == 1 ) // Boot Protocol mode
			{
				switch( protocol )
				{
					case 1:
					{
						name = "HID Keyboard";
						break;
					}

					case 2:
					{
						name = "HID Mouse";
						break;
					}

					default:
					{
						break;
					}
				}
			}

			break;
		}

		case USBCLASS_Physical:
		{
			name = "Physical Interface Device (PID)";
			break;
		}

		case USBCLASS_Image:
		{
			name = "Image";
			break;
		}

		case USBCLASS_Printer:
		{
			switch( protocol )
			{
				case 0x01:
				{
					name = "Unidirectional Printer";
					break;
				}

				case 0x02:
				{
					name = "Bidirectional Printer";
					break;
				}

				case 0x03:
				{
					name = "IEEE1284.4 Printer (Dot4)";
					break;
				}

				case 0x04:
				{
					name = "IPP over USB Printer";
					break;
				}

				case 0xff:
				{
					name = "Vendor Specific Printer";
					break;
				}

				default:
				{
					name = "Printer";
					break;
				}
			}
			break;
		}

		case USBCLASS_Mass_Storage:
		{
			switch( protocol )
			{
				default:
				{
					name = "Mass Storage";
					break;
				}
			}
			break;
		}

		case USBCLASS_HUB:
		{
			name = "Hub";
			break;
		}

		case USBCLASS_CDC_Data:
		{
			switch ( subclass ? 0 : protocol )
			{
				case 0x01: name = "CDC Data (NCM)"; break;
				case 0x02: name = "CDC Data (MBIM)"; break;
				case 0x93: name = "CDC Data (CAPI)"; break;
				default: name = "CDC Data"; break;
			}

			break;
		}

		case USBCLASS_Smart_Card:
		{
			switch ( subclass ? 0xff : protocol )
			{
				case 0: name = "Smart Card (CCID)"; break;
				case 1: name = "Smart Card (ICCD Version A)"; break;
				case 2: name = "Smart Card (ICCD Version B)"; break;
				default: name = "Smart Card"; break;
			}
			break;
		}

		case 0x0C:
		{
			name = "Unassigned USB class";
			break;
		}

		case USBCLASS_Content_Security:
		{
			name = "Content Security";
			break;
		}

		case USBCLASS_Video:
		{
			switch( subclass )
			{
				case 0x01:
				{
					name = "Video Control";
					break;
				}

				case 0x02:
				{
					name = "Video Streaming";
					break;
				}

				case 0x03:
				{
					name = "Video Collection";
					break;
				}

				default:
				{
					name = "Video";
					break;
				}
			}
			break;
		}

		case USBCLASS_Personal_Healthcase:
		{
			name = "Personal Healthcare";
			break;
		}

		case USBCLASS_AV_Device:
		{
			switch ( subclass )
			{
				case 0x01:
					name = "Audio/Video Control";
					break;

				case 0x02:
					name = "AV Video Streaming";
					break;

				case 0x03:
					name = "AV Audio Streaming";
					break;

				default:
					name = "Audio/Video Device";
					break;
			}
			break;
		}

		case USBCLASS_Billboard_Device:
		{
			name = "Billboard Device";
			break;
		}

		case USBCLASS_TypeC_Bridge:
		{
			name = "USB Type-C Bridge";
			break;
		}

		case USBCLASS_Bulk_Display:
		{
			name = "USB Bulk Display";
			break;
		}

		case USBCLASS_MCTP:
		{
			static const char *names[] =
			{
				"MCTP Management Endpoint",
				"MCTP Host Interface",
				"MCTP Management Endpoint (Packet Spanning)",
				"MCTP Host Interface (Packet Spanning)"
			};

			name = ( subclass < 4 ) ? names[subclass] : "MCTP over USB";
			break;
		}

		case USBCLASS_I3C:
		{
			name = "I3C Device";
			break;
		}

		case USBCLASS_Diagnostic_Device:
		{
			name = "Diagnostic Device";
			break;
		}

		case USBCLASS_Wireless_Controller:
		{
			name = "Wireless Controller";

			if ( subclass == 0x01 )
			{
				switch ( protocol )
				{
					case 1: name = "Bluetooth HCI"; break;
					case 2: name = "UWB Radio Control Interface"; break;
					case 3: name = "Remote NDIS"; break;
					case 4: name = "Bluetooth AMP Controller"; break;
				}
			}
			else if ( subclass == 0x02 )
			{
				switch ( protocol )
				{
					case 1: name = "Wireless USB Host Wire Adapter"; break;
					case 2: name = "Wireless USB Device Wire Adapter"; break;
					case 3: name = "Wireless USB Device Wire Adapter Isochronous"; break;
				}
			}

			break;
		}

		case USBCLASS_Miscellaneous:
		{
			name = "Miscellaneous";

			if ( ( subclass == 0x01 ) && ( protocol == 0x01 ) )
			{
				name = "ActiveSync";
			}
			else if ( ( subclass == 0x01 ) && ( protocol == 0x02 ) )
			{
				name = "Palm Sync";
			}
			else if ( ( subclass == 0x02 ) && ( protocol == 0x01 ) )
			{
				name = "Composite Device (Interface Associations)";
			}
			else if ( ( subclass == 0x02 ) && ( protocol == 0x02 ) )
			{
				name = "Wireless USB Wire Adapter";
			}
			else if ( ( subclass == 0x03 ) && ( protocol == 0x01 ) )
			{
				name = "Wireless USB Cable Association";
			}

			break;
		}

		case USBCLASS_Application_Specific:
		{
			name = "Application";
			break;
		}

		default:
		case USBCLASS_Vendor_Specific:
		{
			name = "Vendor Specific";
			break;
		}
	}

	return( name );
}

// --
