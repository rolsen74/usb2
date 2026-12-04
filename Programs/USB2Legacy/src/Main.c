
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "IPP.h"
#include "MCTP.h"
#include <errno.h>

// --

struct USB2IFace *IUSB2;

// --

S32
Legacy_Number( const char *text, U32 limit, U32 *number )
{
	char *end;
	unsigned long parsed;

	errno = 0;

	parsed = strtoul( text, &end, ( text[0] == '0' && ( text[1] == 'x' || text[1] == 'X' ) ) ? 16 : 10 );

	if ( ( text == end ) || ( *end ) || ( ( *text < '0' ) || ( *text > '9' ) ) || ( errno == ERANGE ) || ( parsed > limit ) )
	{
		return ( FALSE );
	}

	*number = parsed;

	return ( TRUE );
}

// --

static S32
Run( enum LegacyMode mode, int argc, char **argv )
{
	struct LegacyTarget target;
	struct LegacyDVBFunction dvb;
	struct USB2_Register *reg;

	static const struct
	{
		const char *Name;
		U8 Class;
		U8 Subclass;
		S32 Protocol;
	} classes[] =
	{
		[LEGACY_ACTIVESYNC] = { "ActiveSync", USBCLASS_Miscellaneous, 1, 1 },
		[LEGACY_PALM] = { "Palm Sync", USBCLASS_Miscellaneous, 1, 2 },
		[LEGACY_WAMP] = { "Wireless USB Wire Adapter", USBCLASS_Miscellaneous, 2, 2 },
		[LEGACY_CBAF] = { "Wireless USB Cable Association", USBCLASS_Miscellaneous, 3, 1 },
		[LEGACY_CONTENT_SECURITY] = { "Content Security", USBCLASS_Content_Security, 0, 0 },
		[LEGACY_HEALTHCARE] = { "Personal Healthcare", USBCLASS_Personal_Healthcase, 0, 0 },
		[LEGACY_BRIDGE] = { "USB Type-C Bridge", USBCLASS_TypeC_Bridge, 0, 0 },
		[LEGACY_MCTP] = { "MCTP over USB", USBCLASS_MCTP, 0, 1 },
		[LEGACY_I3C] = { "I3C Device", USBCLASS_I3C, 0, 0 },
		[LEGACY_IRDA] = { "USB IrDA Bridge", USBCLASS_Application_Specific, 2, 0 },
		[LEGACY_RECOVERY] = { "OCP Secure Firmware Recovery", USBCLASS_Miscellaneous, 8, 1 },
		[LEGACY_OBMF] = { "OCP OBMF-ICP", USBCLASS_Miscellaneous, 9, 1 },
		[LEGACY_VISION] = { "USB3 Vision Control", USBCLASS_Miscellaneous, 5, 0 },
		[LEGACY_VISION_EVENT] = { "USB3 Vision Event", USBCLASS_Miscellaneous, 5, 1 },
		[LEGACY_VISION_STREAM] = { "USB3 Vision Stream", USBCLASS_Miscellaneous, 5, 2 },
		[LEGACY_UVC] = { "UVC VideoControl", USBCLASS_Video, 1, -1 },
		[LEGACY_ICCD] = { "ICCD Version A", USBCLASS_Smart_Card, 0, 1 },
		[LEGACY_ICCD_B] = { "ICCD Version B", USBCLASS_Smart_Card, 0, 2 },
		[LEGACY_AMP] = { "Bluetooth AMP Controller", USBCLASS_Wireless_Controller, 1, 4 },
		[LEGACY_DVBCI] = { "DVB Common Interface Command", USBCLASS_Miscellaneous, 7, 1 },
		[LEGACY_DVBMEDIA] = { "DVB Common Interface Media", USBCLASS_Miscellaneous, 7, 2 },
		[LEGACY_GDB] = { "USB GNU Remote Debug", 0xdc, 2, 1 },
		[LEGACY_RNDIS] = { "RNDIS Control", USBCLASS_Miscellaneous, 4, -1 },
		[LEGACY_IPP] = { "IPP over USB", USBCLASS_Printer, 1, 4 },
		[LEGACY_NCM] = { "CDC NCM", USBCLASS_CDC_Control, 0x0d, -1 },
		[LEGACY_BULK_DISPLAY] = { "VESA Bulk Display", USBCLASS_Bulk_Display, 0, 0 }
	};

	const char *name;
	U8 base_class;
	U8 subclass;
	S32 protocol;
	U32 index;
	U32 count;
	U32 wanted;
	U32 number;
	S32 result;
	S32 matched;
	S32 iccd;

	base_class = classes[mode].Class;
	subclass = classes[mode].Subclass;
	protocol = classes[mode].Protocol;
	name = classes[mode].Name;
	wanted = 0;
	count = 0;
	iccd = ( mode == LEGACY_ICCD ) || ( mode == LEGACY_ICCD_B );

	if ( ( mode == LEGACY_MCTP ) && ( argc == 6 ) && ( ( ! strcmp( argv[2], "owner" ) ) || ( ! strcmp( argv[2], "bridge" ) ) ) )
	{
		return ( Legacy_MCTPOwner( argv[3], argv[4], argv[5], ! strcmp( argv[2], "bridge" ) ) );
	}

	if ( ( argc > 2 ) && ( ! Legacy_Number( argv[2], LEGACY_LIMIT, &wanted ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; ; index++ )
	{
		memset( &target, 0, sizeof( target ) );

		if ( ! USB2_Ifc_FindTags( USB2Tag_Find_Index, index, USB2Tag_Find_Copy, &target.Interface,
			( ( mode == LEGACY_UVC ) || ( iccd ) || ( mode == LEGACY_NCM ) || ( mode == LEGACY_BULK_DISPLAY ) ) ? USB2Tag_Find_SeeClaimed : TAG_IGNORE, FALSE, TAG_END ) )
		{
			break;
		}

		if ( iccd )
		{
			matched = Legacy_ICCDMatch( &target, protocol );
		}
		else
		{
			matched = ( mode == LEGACY_MCTP ) ? ( Legacy_MCTPMatch( &target ) > 0 ) :
				Legacy_Match( &target, base_class, subclass, protocol,
				( mode <= LEGACY_WAMP ) || ( mode == LEGACY_HEALTHCARE ),
				( mode == LEGACY_IPP ) || ( mode == LEGACY_HEALTHCARE ) || ( mode == LEGACY_BULK_DISPLAY ) || ( mode == LEGACY_CONTENT_SECURITY ) ? -1 : 0 );
		}

		if ( ( matched ) && ( mode == LEGACY_BRIDGE ) )
		{
			matched = Legacy_BridgeMatch( &target );
		}

		if ( ( ! matched ) && ( mode == LEGACY_GDB ) )
		{
			target.InputCount = 0;
			target.OutputCount = 0;

			matched = Legacy_Match( &target, base_class, 5, protocol, FALSE, 0 );
		}

		if ( ( ! matched ) ||
			( ( mode == LEGACY_NCM ) && ( target.Protocol ) && ( target.Protocol != 0xfe ) ) ||
			( ( subclass == 1 ) && ( mode != LEGACY_UVC ) && ( ( ! target.InputCount ) || ( ! target.OutputCount ) ) ) ||
			( ( ( mode == LEGACY_IRDA ) ||
				( mode == LEGACY_OBMF ) || ( mode == LEGACY_VISION ) || ( mode == LEGACY_GDB ) || ( mode == LEGACY_IPP ) ) &&
				( ( target.InputCount != 1 ) || ( target.OutputCount != 1 ) ) ) ||
			( ( ( mode == LEGACY_VISION_EVENT ) || ( mode == LEGACY_VISION_STREAM ) ) && ( target.InputCount != 1 ) ) ||
			( ( mode == LEGACY_AMP ) && ( ! target.InterruptIn ) ) ||
			( ( ( mode == LEGACY_DVBCI ) || ( mode == LEGACY_DVBMEDIA ) ) &&
				( ( target.InputCount != 1 ) || ( target.OutputCount != 1 ) ||
				( ! Legacy_DVBDiscover( &target, &dvb ) ) ||
				( target.Interface.IFC_Num >= sizeof( dvb.Members ) ) ||
				( dvb.Members[target.Interface.IFC_Num] != ( mode == LEGACY_DVBCI ? LEGACY_DVB_COMMAND : LEGACY_DVB_MEDIA ) ) ) ) ||
			( ( mode == LEGACY_RNDIS ) && ( ( target.Protocol < 2 ) || ( target.Protocol > 7 ) ||
				( ! target.InterruptIn ) ) ) )
		{
			continue;
		}

		if ( argc == 2 )
		{
			printf( "%u  %04X:%04X  interface %u  %s (protocol %02X)\n", (unsigned) count,
				(unsigned) LE_SWAP16( target.Device.VendorID ), (unsigned) LE_SWAP16( target.Device.DeviceID ),
				(unsigned) target.Interface.IFC_Num, name, (unsigned) target.Protocol );

			if ( ( mode == LEGACY_CONTENT_SECURITY ) && ( ! Legacy_ContentSecurityValid( &target ) ) )
			{
				puts( "   No valid Content Security descriptors in the cached alternates." );
			}

			if ( mode == LEGACY_DVBCI )
			{
				printf( "   DVB-CI interfaces %u-%u, command %u", (unsigned) dvb.FirstInterface,
					(unsigned) dvb.FirstInterface + dvb.InterfaceCount - 1, (unsigned) dvb.Command );

				for ( number = dvb.FirstInterface; number < (U32) dvb.FirstInterface + dvb.InterfaceCount; number++ )
				{
					if ( dvb.Members[number] == LEGACY_DVB_MEDIA )
					{
						printf( ", media %u", (unsigned) number );
					}
				}

				if ( dvb.EEM >= 0 )
				{
					printf( ", CDC EEM %u", (unsigned) dvb.EEM );
				}

				putchar( '\n' );
			}
		}
		else if ( count == wanted )
		{
			if ( ( mode == LEGACY_WAMP ) && ( argc == 3 ) )
			{
				return ( Legacy_WAMP( NULL, &target, 0, NULL ) );
			}

			if ( ( mode == LEGACY_CONTENT_SECURITY ) && ( argc == 3 ) )
			{
				return ( Legacy_ContentSecurity( NULL, &target, 0, NULL ) );
			}

			if ( ( mode == LEGACY_BRIDGE ) && ( argc == 3 ) )
			{
				return ( Legacy_Bridge( NULL, &target, 0, NULL ) );
			}

			if ( ( mode == LEGACY_RNDIS ) && ( argc == 4 ) && ( target.Protocol != 2 ) &&
				( ( ! strcmp( argv[3], "signal" ) ) || ( ! strcmp( argv[3], "association" ) ) || ( ! strcmp( argv[3], "network-types" ) ) ||
				  ( ! strcmp( argv[3], "infrastructure-mode" ) ) ) )
			{
				fputs( "RNDIS Wi-Fi diagnostics require a Wi-Fi interface (EF/04/02).\n", stderr );

				return ( FALSE );
			}

			reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &target.Interface.IFC_ID,
				USB2Tag_Reg_Title, name, TAG_END );

			if ( ! reg )
			{
				return ( FALSE );
			}

			if ( mode == LEGACY_WAMP )
			{
				result = Legacy_WAMP( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_CBAF )
			{
				result = Legacy_CBAF( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_CONTENT_SECURITY )
			{
				result = Legacy_ContentSecurity( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_HEALTHCARE )
			{
				result = Legacy_Healthcare( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_BRIDGE )
			{
				result = Legacy_Bridge( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_MCTP )
			{
				result = Legacy_MCTP( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_IPP )
			{
				result = Legacy_IPP( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_RNDIS )
			{
				enum LegacyRNDISMode query;

				query = LEGACY_RNDIS_OIDS;

				if ( ( argc == 4 ) && ( ! strcmp( argv[3], "link" ) ) )
				{
					query = LEGACY_RNDIS_LINK;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "physical-medium" ) ) )
				{
					query = LEGACY_RNDIS_PHYSICAL_MEDIUM;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "frame-limits" ) ) )
				{
					query = LEGACY_RNDIS_FRAME_LIMITS;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "hardware-status" ) ) )
				{
					query = LEGACY_RNDIS_HARDWARE_STATUS;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "station-addresses" ) ) )
				{
					query = LEGACY_RNDIS_STATION_ADDRESSES;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "packet-counters" ) ) )
				{
					query = LEGACY_RNDIS_PACKET_COUNTERS;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "vendor-info" ) ) )
				{
					query = LEGACY_RNDIS_VENDOR_INFO;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "multicast-capacity" ) ) )
				{
					query = LEGACY_RNDIS_MULTICAST_CAPACITY;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "media" ) ) )
				{
					query = LEGACY_RNDIS_MEDIA;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "signal" ) ) )
				{
					query = LEGACY_RNDIS_SIGNAL;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "association" ) ) )
				{
					query = LEGACY_RNDIS_ASSOCIATION;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "network-types" ) ) )
				{
					query = LEGACY_RNDIS_NETWORK_TYPES;
				}
				else if ( ( argc == 4 ) && ( ! strcmp( argv[3], "infrastructure-mode" ) ) )
				{
					query = LEGACY_RNDIS_INFRASTRUCTURE;
				}

				result = Legacy_RNDIS( reg, &target, query );
			}
			else if ( mode == LEGACY_GDB )
			{
				result = Legacy_GDB( reg, &target );
			}
			else if ( mode == LEGACY_DVBMEDIA )
			{
				result = Legacy_DVBMedia( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_DVBCI )
			{
				result = Legacy_DVBCI( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_AMP )
			{
				result = argc == 5 ? Legacy_AMPSession( reg, &target, argv[4] ) : Legacy_AMP( reg, &target );
			}
			else if ( mode == LEGACY_VISION_STREAM )
			{
				result = Legacy_VisionStream( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_VISION_EVENT )
			{
				result = Legacy_VisionEvent( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_VISION )
			{
				result = Legacy_Vision( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_UVC )
			{
				if ( ( ! strcmp( argv[3], "autofocus" ) ) || ( ! strcmp( argv[3], "set-autofocus" ) ) )
				{
					result = Legacy_UVCAutofocus( reg, &target, argv[4], argc == 6 ? argv[5] : NULL );
				}
				else if ( ( ! strcmp( argv[3], "exposure-mode" ) ) || ( ! strcmp( argv[3], "set-exposure-mode" ) ) )
				{
					result = Legacy_UVCAutoExposure( reg, &target, argv[4], argc == 6 ? argv[5] : NULL );
				}
				else if ( ( ! strcmp( argv[3], "exposure" ) ) || ( ! strcmp( argv[3], "exposure-info" ) ) ||
					( ! strcmp( argv[3], "set-exposure" ) ) )
				{
					result = Legacy_UVCExposure( reg, &target, argv[4], ! strcmp( argv[3], "exposure-info" ),
						argc == 6 ? argv[5] : NULL );
				}
				else
				{
					result = Legacy_UVCProcessing( reg, &target, argv[3], argv[4], argc == 6 ? argv[5] : NULL );
				}
			}
			else if ( mode == LEGACY_BULK_DISPLAY )
			{
				result = Legacy_BulkDisplay( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_NCM )
			{
				if ( ! strcmp( argv[3], "capabilities" ) )
				{
					result = Legacy_NCMCapabilities( reg, &target );
				}
				else
				{
					result = Legacy_NCMParameters( reg, &target, argv[3] );
				}
			}
			else if ( mode == LEGACY_ICCD )
			{
				if ( ( argc == 5 ) && ( ! strcmp( argv[3], "apdu-file" ) ) )
				{
					result = Legacy_ICCDAExtended( reg, &target, argv[4] );
				}
				else if ( argc == 5 )
				{
					result = Legacy_ICCDAPDU( reg, &target, argv[4] );
				}
				else
				{
					result = ! strcmp( argv[3], "atr" ) ? Legacy_ICCDAtr( reg, &target ) :
						Legacy_ICCDStatus( reg, &target );
				}
			}
			else if ( mode == LEGACY_ICCD_B )
			{
				if ( ( argc == 5 ) && ( ! strcmp( argv[3], "watch" ) ) )
				{
					U32 seconds;

					result = ( Legacy_Number( argv[4], 120, &seconds ) ) && ( seconds ) &&
						( Legacy_ICCDBEvent( reg, &target, seconds ) );
				}
				else if ( ( argc == 5 ) && ( ! strcmp( argv[3], "apdu-file" ) ) )
				{
					result = Legacy_ICCDBExtended( reg, &target, argv[4] );
				}
				else if ( argc == 5 )
				{
					result = Legacy_ICCDBAPDU( reg, &target, argv[4] );
				}
				else if ( ! strcmp( argv[3], "event" ) )
				{
					result = Legacy_ICCDBEvent( reg, &target, 0 );
				}
				else
				{
					result = ! strcmp( argv[3], "atr" ) ? Legacy_ICCDBAtr( reg, &target ) :
						Legacy_ICCDPowerOffStatus( reg, &target );
				}
			}
			else if ( mode == LEGACY_OBMF )
			{
				result = Legacy_OBMF( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_RECOVERY )
			{
				result = Legacy_Recovery( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_IRDA )
			{
				result = Legacy_IrDA( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_I3C )
			{
				result = Legacy_I3C( reg, &target, argc - 3, argv + 3 );
			}
			else
			{
				result = Legacy_Sync( reg, &target, argc - 3, argv + 3 );
			}

			Legacy_Unregister( reg );

			return ( result );
		}

		count++;
	}

	return ( ( argc == 2 ) && ( count ) );
}

// --

static enum LegacyMode
Mode( int argc, char **argv )
{
	if ( argc < 2 )
	{
		return ( 0 );
	}

	if ( ( ! strcmp( argv[1], "wamp" ) ) && ( argc <= 7 ) )
	{
		return ( LEGACY_WAMP );
	}

	if ( ( ! strcmp( argv[1], "cbaf" ) ) && ( ( argc <= 3 ) || ( argc == 6 ) ) )
	{
		return ( LEGACY_CBAF );
	}

	if ( ( ! strcmp( argv[1], "content" ) ) && ( argc <= 8 ) )
	{
		return ( LEGACY_CONTENT_SECURITY );
	}

	if ( ! strcmp( argv[1], "phdc" ) )
	{
		return ( LEGACY_HEALTHCARE );
	}

	if ( ! strcmp( argv[1], "bridge" ) )
	{
		S32 pdo;

		pdo = ( argc >= 4 ) && ( ( ! strcmp( argv[3], "source-pdo" ) ) ||
			( ! strcmp( argv[3], "source-pdo-advertised" ) ) || ( ! strcmp( argv[3], "source-pdo-maximum" ) ) ||
			( ! strcmp( argv[3], "sink-pdo" ) ) || ( ! strcmp( argv[3], "partner-source-pdo" ) ) ||
			( ! strcmp( argv[3], "partner-sink-pdo" ) ) );

		if ( ( argc >= 4 ) && ( ! strcmp( argv[3], "watch" ) ) )
		{
			return ( ( ( argc == 5 ) || ( argc == 6 ) ) ? LEGACY_BRIDGE : 0 );
		}

		if ( argc > 5 )
		{
			return ( ( ( argc == 7 ) && ( pdo ) ) ? LEGACY_BRIDGE : 0 );
		}

		if ( ( argc == 4 ) && ( ( pdo ) || ( ! strcmp( argv[3], "connector-capabilities" ) ) ) )
		{
			return ( 0 );
		}

		return ( LEGACY_BRIDGE );
	}

	if ( ( ! strcmp( argv[1], "mctp" ) ) && ( ( argc == 2 ) || ( ( argc == 4 ) &&
		( ! strcmp( argv[3], "endpoint" ) ) ) || ( argc == 5 ) || ( argc == 6 ) ||
		( ( argc == 7 ) && ( ( ! strcmp( argv[3], "get-version" ) ) || ( ! strcmp( argv[3], "get-routing-table" ) ) ) ) ) )
	{
		return ( LEGACY_MCTP );
	}

	if ( ( ! strcmp( argv[1], "i3c" ) ) && ( ( argc == 2 ) || ( argc >= 4 ) ) )
	{
		return ( LEGACY_I3C );
	}

	if ( ( ! strcmp( argv[1], "irda" ) ) && ( argc <= 7 ) )
	{
		return ( LEGACY_IRDA );
	}

	if ( ( ! strcmp( argv[1], "recovery" ) ) && ( argc <= 4 ) )
	{
		return ( LEGACY_RECOVERY );
	}

	if ( ( ! strcmp( argv[1], "obmf" ) ) && ( ( argc <= 3 ) || ( argc == 5 ) || ( argc == 6 ) ) )
	{
		return ( LEGACY_OBMF );
	}

	if ( ! strcmp( argv[1], "vision" ) )
	{
		return ( LEGACY_VISION );
	}

	if ( ! strcmp( argv[1], "vision-event" ) )
	{
		if ( argc < 4 )
		{
			return ( LEGACY_VISION_EVENT );
		}

		if ( ! strcmp( argv[3], "--count" ) )
		{
			return ( ( ( argc == 5 ) || ( argc == 6 ) ) ? LEGACY_VISION_EVENT : 0 );
		}

		return ( argc == 4 ? LEGACY_VISION_EVENT : 0 );
	}

	if ( ( ! strcmp( argv[1], "vision-stream" ) ) &&
		( ( argc == 2 ) || ( argc == 4 ) || ( ( argc == 5 ) && ( ( ! strcmp( argv[3], "--pgm" ) ) || ( ! strcmp( argv[3], "--ppm" ) ) ) ) ||
			( ( argc == 6 ) && ( ! strcmp( argv[3], "--count" ) ) ) ) )
	{
		return ( LEGACY_VISION_STREAM );
	}

	if ( ( ! strcmp( argv[1], "bdp" ) ) && ( ( argc == 2 ) ||
		( ( ( argc == 5 ) || ( argc == 6 ) ) && ( ! strcmp( argv[3], "watch" ) ) ) ||
		( ( argc == 6 ) && ( ( ! strcmp( argv[3], "time-sync" ) ) || ( ! strcmp( argv[3], "session" ) ) ) ) ||
		( ( argc == 7 ) && ( ( ! strcmp( argv[3], "command" ) ) || ( ! strcmp( argv[3], "secondary" ) ) ||
			( ! strcmp( argv[3], "response" ) ) ) ) ||
		( ( argc == 8 ) && ( ! strcmp( argv[3], "primary" ) ) ) ) )
	{
		return ( LEGACY_BULK_DISPLAY );
	}

	if ( ! strcmp( argv[1], "uvc" ) )
	{
		if ( ( argc == 2 ) ||
			( ( argc == 5 ) && ( ( ! strcmp( argv[3], "autofocus" ) ) || ( ! strcmp( argv[3], "exposure" ) ) ||
				( ! strcmp( argv[3], "exposure-info" ) ) || ( ! strcmp( argv[3], "exposure-mode" ) ) ||
				( Legacy_UVCProcessingCommand( argv[3], FALSE ) ) ) ) ||
			( ( argc == 6 ) && ( ( ! strcmp( argv[3], "set-autofocus" ) ) || ( ! strcmp( argv[3], "set-exposure" ) ) ||
				( ! strcmp( argv[3], "set-exposure-mode" ) ) || ( Legacy_UVCProcessingCommand( argv[3], TRUE ) ) ) ) )
		{
			return ( LEGACY_UVC );
		}

		return ( 0 );
	}

	if ( ( ! strcmp( argv[1], "amp" ) ) &&
		( ( argc <= 3 ) || ( ( argc == 5 ) && ( ! strcmp( argv[3], "session" ) ) ) ) )
	{
		return ( LEGACY_AMP );
	}

	if ( ( ! strcmp( argv[1], "ncm" ) ) &&
		( ( argc == 2 ) || ( ( argc == 4 ) &&
			( ( ! strcmp( argv[3], "capabilities" ) ) || ( Legacy_NCMParameterCommand( argv[3] ) ) ) ) ) )
	{
		return ( LEGACY_NCM );
	}

	if ( ( ! strcmp( argv[1], "iccd" ) ) &&
		( ( argc == 2 ) || ( ( argc == 4 ) &&
			( ( ! strcmp( argv[3], "status" ) ) || ( ! strcmp( argv[3], "atr" ) ) ) ) ||
			( ( argc == 5 ) && ( ( ! strcmp( argv[3], "apdu" ) ) || ( ! strcmp( argv[3], "apdu-file" ) ) ) ) ) )
	{
		return ( LEGACY_ICCD );
	}

	if ( ( ! strcmp( argv[1], "iccd-b" ) ) &&
		( ( argc == 2 ) || ( ( argc == 4 ) &&
			( ( ! strcmp( argv[3], "power-off-status" ) ) || ( ! strcmp( argv[3], "atr" ) ) ||
				  ( ! strcmp( argv[3], "event" ) ) ) ) ||
			( ( argc == 5 ) && ( ( ! strcmp( argv[3], "apdu" ) ) || ( ! strcmp( argv[3], "apdu-file" ) ) || ( ! strcmp( argv[3], "watch" ) ) ) ) ) )
	{
		return ( LEGACY_ICCD_B );
	}

	if ( ( ! strcmp( argv[1], "dvbci" ) ) &&
		( ( argc == 2 ) || ( argc == 5 ) || ( ( argc == 4 ) &&
			( ( ! strcmp( argv[3], "profile" ) ) || ( ! strcmp( argv[3], "application-info" ) ) ||
				( ! strcmp( argv[3], "ca-info" ) ) ) ) ) )
	{
		return ( LEGACY_DVBCI );
	}

	if ( ( ! strcmp( argv[1], "dvbmedia" ) ) && ( ( argc == 2 ) || ( argc == 6 ) ) )
	{
		return ( LEGACY_DVBMEDIA );
	}

	if ( ( ! strcmp( argv[1], "gdb" ) ) && ( argc <= 3 ) )
	{
		return ( LEGACY_GDB );
	}

	if ( ( ! strcmp( argv[1], "rndis" ) ) &&
		( ( argc <= 3 ) || ( ( argc == 4 ) &&
			( ( ! strcmp( argv[3], "link" ) ) || ( ! strcmp( argv[3], "physical-medium" ) ) ||
				( ! strcmp( argv[3], "frame-limits" ) ) || ( ! strcmp( argv[3], "hardware-status" ) ) ||
				( ! strcmp( argv[3], "station-addresses" ) ) || ( ! strcmp( argv[3], "packet-counters" ) ) ||
				( ! strcmp( argv[3], "multicast-capacity" ) ) ||
				( ! strcmp( argv[3], "vendor-info" ) ) || ( ! strcmp( argv[3], "media" ) ) ||
				( ! strcmp( argv[3], "signal" ) ) || ( ! strcmp( argv[3], "association" ) ) || ( ! strcmp( argv[3], "network-types" ) ) ||
				  ( ! strcmp( argv[3], "infrastructure-mode" ) ) ) ) ) )
	{
		return ( LEGACY_RNDIS );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[1], "ehset" ) ) && ( ! strcmp( argv[2], "arm" ) ) )
	{
		return ( LEGACY_EHSET );
	}

	// Print has at most 34 arguments before the repeated finishings pairs.
	if ( ( ! strcmp( argv[1], "ipp" ) ) && ( argc <= 34 + 2 * (int) IPP_FINISHINGS_MAX ) )
	{
		if ( argc >= 7 )
		{
			return ( ( ( ( ! strcmp( argv[argc - 2], "--copies" ) ) || ( ! strcmp( argv[argc - 2], "--sides" ) ) ||
				( ! strcmp( argv[argc - 2], "--media" ) ) || ( ! strcmp( argv[argc - 2], "--quality" ) ) ||
				( ! strcmp( argv[argc - 2], "--color-mode" ) ) || ( ! strcmp( argv[argc - 2], "--number-up" ) ) ||
				( ! strcmp( argv[argc - 2], "--orientation" ) ) || ( ! strcmp( argv[argc - 2], "--job-name" ) ) ||
				( ! strcmp( argv[argc - 2], "--output-bin" ) ) || ( ! strcmp( argv[argc - 2], "--output-bin-name" ) ) ||
				( ! strcmp( argv[argc - 2], "--output-bin-language" ) ) || ( ! strcmp( argv[argc - 2], "--finishings" ) ) ||
				( ! strcmp( argv[argc - 2], "--priority" ) ) || ( ! strcmp( argv[argc - 2], "--page-ranges" ) ) ||
				( ( argc >= 9 ) && ( ! strcmp( argv[argc - 4], "--resolution" ) ) ) ) &&
				( ( ! strcmp( argv[3], "print" ) ) ||
					( ( argc & 1 ) && ( ! strcmp( argv[3], "validate" ) ) ) ) ) ? LEGACY_IPP : 0 );
		}

		if ( argc > 3 )
		{
			if ( ! strcmp( argv[3], "jobs" ) )
			{
				return ( ( ( argc == 4 ) || ( ( argc == 5 ) && ( ! strcmp( argv[4], "completed" ) ) ) ) ? LEGACY_IPP : 0 );
			}

			if ( ( ! strcmp( argv[3], "identify" ) ) || ( ! strcmp( argv[3], "supplies" ) ) )
			{
				return ( argc == 4 ? LEGACY_IPP : 0 );
			}

			if ( ! strcmp( argv[3], "hold" ) )
			{
				return ( ( ( argc == 5 ) || ( argc == 6 ) ) ? LEGACY_IPP : 0 );
			}

			if ( ( ! strcmp( argv[3], "cancel" ) ) || ( ! strcmp( argv[3], "release" ) ) ||
				( ! strcmp( argv[3], "validate" ) ) )
			{
				return ( argc == 5 ? LEGACY_IPP : 0 );
			}
		}

		return ( LEGACY_IPP );
	}

	if ( ( argc != 2 ) && ( argc != 6 ) && ( argc != 7 ) )
	{
		return ( 0 );
	}

	if ( ! strcmp( argv[1], "activesync" ) )
	{
		return ( LEGACY_ACTIVESYNC );
	}

	if ( ! strcmp( argv[1], "palm" ) )
	{
		return ( LEGACY_PALM );
	}

	return ( 0 );
}

// --

int
main( int argc, char **argv )
{
	struct IORequest *request;
	enum LegacyMode mode;

	S32 result;
	S32 started;

	if ( ( argc == 3 ) && ( ! strcmp( argv[1], "printer-id" ) ) )
	{
		return ( Legacy_PrinterID( argv[2] ) );
	}

	if ( argc == 3 )
	{
		if ( ! strcmp( argv[1], "scsi-serial" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_SERIAL ) );
		}

		if ( ! strcmp( argv[1], "scsi-designators" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_DESIGNATORS ) );
		}

		if ( ! strcmp( argv[1], "scsi-block-characteristics" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_BLOCK_CHARACTERISTICS ) );
		}

		if ( ! strcmp( argv[1], "scsi-caching" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_CACHING ) );
		}

		if ( ! strcmp( argv[1], "scsi-provisioning" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_PROVISIONING ) );
		}

		if ( ! strcmp( argv[1], "scsi-block-limits" ) )
		{
			return ( Legacy_SCSIVPD( argv[2], LEGACY_SCSI_BLOCK_LIMITS ) );
		}
	}

	mode = Mode( argc, argv );

	if ( ! mode )
	{
		puts( "USB2Legacy activesync|palm [INDEX INPUT OUTPUT LIMIT [PAIR]]\nUSB2Legacy wamp [INDEX [RPIPE | status [RPIPE] | enable | disable | reset]]"
			"\nUSB2Legacy wamp INDEX descriptor|configure RPIPE FILE"
			"\nUSB2Legacy wamp INDEX abort|pipe-reset|pause|resume RPIPE"
			"\nUSB2Legacy wamp INDEX read RPIPE LIMIT OUTPUT"
			"\nUSB2Legacy wamp INDEX write RPIPE INPUT"
			"\nUSB2Legacy wamp INDEX control RPIPE SETUPFILE [FILE]"
			"\nUSB2Legacy wamp INDEX probe RPIPE"
			"\nUSB2Legacy wamp INDEX port PORT [reset | ack FEATURE]"
			"\nUSB2Legacy wamp INDEX port-event"
			"\nUSB2Legacy cbaf [INDEX [get|send DATAINDEX FILE]]"
			"\nUSB2Legacy cbaf INDEX associate CONTEXT BANDMASK"
			"\nUSB2Legacy content [INDEX [get CHANNEL | set CHANNEL METHOD | notify | watch [COUNT]]]"
			"\nUSB2Legacy content INDEX dtcp CHANNEL {get-command|get-response|get-data} FILE LENGTH"
			"\nUSB2Legacy content INDEX dtcp CHANNEL {put-command|put-response|put-data} FILE"
			"\nUSB2Legacy phdc [INDEX [exchange INPUT OUTPUT LIMIT [PAIR]]]"
			"\nUSB2Legacy phdc INDEX alternates"
			"\nUSB2Legacy phdc INDEX alternate NUMBER"
			"\nUSB2Legacy phdc INDEX session raw|metadata|resume-raw|resume-metadata"
			"\nUSB2Legacy phdc INDEX raw-send ENDPOINT INPUT"
			"\nUSB2Legacy phdc INDEX raw-receive ENDPOINT LIMIT OUTPUT"
			"\nUSB2Legacy phdc INDEX metadata on|off"
			"\nUSB2Legacy phdc INDEX send ENDPOINT QOS METADATA INPUT [INPUT ...]"
			"\nUSB2Legacy phdc INDEX receive ENDPOINT LIMIT PREFIX [[zlp] LENGTH ...]"
			"\nUSB2Legacy phdc INDEX interrupt ENDPOINT LIMIT OUTPUT"
			"\nUSB2Legacy bridge [INDEX [capabilities | connector-capabilities CONNECTOR | status CONNECTOR | source-pdo CONNECTOR [OFFSET COUNT] | sink-pdo CONNECTOR [OFFSET COUNT] | partner-source-pdo CONNECTOR [OFFSET COUNT] | partner-sink-pdo CONNECTOR [OFFSET COUNT]]]"
			"\nUSB2Legacy bridge INDEX watch COUNT [SECONDS]"
			"\nUSB2Legacy bridge INDEX reset"
			"\nUSB2Legacy bridge INDEX billboard [COUNT]"
			"\nUSB2Legacy bridge INDEX source-pdo-advertised|source-pdo-maximum CONNECTOR [OFFSET COUNT]"
			"\nUSB2Legacy mctp [INDEX send|send-13|send-frames|send-frames-13|receive FILE]"
			"\nUSB2Legacy mctp INDEX get-eid OWNER"
			"\nUSB2Legacy mctp INDEX get-uuid OWNER EID"
			"\nUSB2Legacy mctp INDEX get-network-id SOURCE-EID PEER-EID"
			"\nUSB2Legacy mctp INDEX get-types OWNER EID"
			"\nUSB2Legacy mctp INDEX get-version OWNER EID [TYPE]"
			"\nUSB2Legacy mctp INDEX get-rate-limit OWNER EID"
			"\nUSB2Legacy mctp INDEX get-vendor-support OWNER EID"
			"\nUSB2Legacy mctp INDEX get-routing-table OWNER EID [HANDLE]"
			"\nUSB2Legacy mctp INDEX discover OWNER EID"
			"\nUSB2Legacy mctp INDEX recovery-actions|recover-transport OWNER EID"
			"\nUSB2Legacy mctp INDEX endpoint"
			"\nUSB2Legacy mctp owner|bridge OWNER FIRST LAST"
			"\nUSB2Legacy i3c [INDEX [capabilities [FILE] | targets [FILE] | target-details | buffer-available]]"
			"\nUSB2Legacy i3c INDEX init | init-table FILE [MODE] | retry-init | retry-init-table FILE [MODE]"
			"\nUSB2Legacy i3c INDEX discover | address OLD NEW | target-config ADDRESS FLAGS LIMIT | target-config-clear ADDRESS"
			"\nUSB2Legacy i3c INDEX notify | watch | feature FEATURE on|off | credits ADDRESS add|subtract COUNT | credits-drain ADDRESS"
			"\nUSB2Legacy i3c INDEX exchange INPUT OUTPUT LIMIT | vendor INPUT OUTPUT LIMIT | handoff ADDRESS OUTPUT"
			"\nUSB2Legacy i3c INDEX bus MODE RATE [error-policy N] COMMAND [COMMAND ...]"
			"\nUSB2Legacy i3c INDEX drain | abort | cancel | resume | raw-finish | reset"
			"\nUSB2Legacy i3c INDEX read ADDRESS LENGTH OUTPUT"
			"\nUSB2Legacy i3c INDEX write ADDRESS INPUT"
			"\nUSB2Legacy i3c INDEX transfer ADDRESS COMMAND [COMMAND ...]"
			"\n  COMMAND is read LENGTH OUTPUT or write INPUT"
			"\nUSB2Legacy irda [INDEX [receiving | check-busy | sniff 0|1 | unicast [FILE] | receive FILE | send FILE [SPEED [BOFS]]]]"
			"\nUSB2Legacy recovery [INDEX [capabilities|identity|status|configuration|recovery-status|hardware-status|indirect-status]]"
			"\nUSB2Legacy obmf [INDEX [exchange REQUEST RESPONSE]]"
			"\nUSB2Legacy obmf INDEX send|receive|interrupt-send|interrupt-receive FILE"
			"\nUSB2Legacy vision [INDEX [read ADDRESS LENGTH FILE | write ADDRESS FILE]]"
			"\nUSB2Legacy vision INDEX read-stack OUTPUT ADDRESS LENGTH ADDRESS LENGTH [ADDRESS LENGTH ...]"
			"\nUSB2Legacy vision INDEX write-stack ADDRESS FILE ADDRESS FILE [ADDRESS FILE ...]"
			"\nUSB2Legacy vision-event [INDEX [FILE]]"
			"\nUSB2Legacy vision-event INDEX --count COUNT [FILE]"
			"\nUSB2Legacy bdp [INDEX watch ALTERNATE [COUNT]]"
			"\nUSB2Legacy bdp INDEX command ALTERNATE SINK FILE"
			"\nUSB2Legacy bdp INDEX response ALTERNATE SINK LENGTH"
			"\nUSB2Legacy bdp INDEX time-sync ALTERNATE REPORT"
			"\nUSB2Legacy bdp INDEX session ALTERNATE SCRIPT"
			"\nUSB2Legacy bdp INDEX primary ALTERNATE SINK HEADER PAYLOAD"
			"\nUSB2Legacy bdp INDEX secondary ALTERNATE HEADER PAYLOAD"
			"\nUSB2Legacy uvc [INDEX CONTROL UNIT]"
			"\nUSB2Legacy uvc INDEX CONTROL-info UNIT"
			"\nUSB2Legacy uvc INDEX set-CONTROL UNIT VALUE"
			"\nUSB2Legacy uvc INDEX set-white-balance-component UNIT BLUE,RED"
			"\nUVC controls: backlight-compensation, brightness, contrast, gain, power-line-frequency,"
			"\n  hue, saturation, sharpness, gamma, white-balance-temperature, white-balance-temperature-auto,"
			"\n  white-balance-component, white-balance-component-auto, digital-multiplier,"
			"\n  digital-multiplier-limit, hue-auto, contrast-auto"
			"\nRead-only UVC controls: analog-video-standard, analog-lock-status"
			"\nUSB2Legacy uvc INDEX autofocus TERMINAL"
			"\nUSB2Legacy uvc INDEX set-autofocus TERMINAL on|off"
			"\nUSB2Legacy uvc INDEX exposure|exposure-info TERMINAL"
			"\nUSB2Legacy uvc INDEX set-exposure TERMINAL VALUE"
			"\nUSB2Legacy uvc INDEX exposure-mode TERMINAL"
			"\nUSB2Legacy uvc INDEX set-exposure-mode TERMINAL manual|auto|shutter-priority|aperture-priority"
			"\nUSB2Legacy iccd [INDEX status|atr]"
			"\nUSB2Legacy iccd INDEX apdu HEX"
			"\nUSB2Legacy iccd INDEX apdu-file FILE"
			"\nUSB2Legacy iccd-b [INDEX power-off-status|atr]"
			"\nUSB2Legacy iccd-b INDEX apdu HEX"
			"\nUSB2Legacy iccd-b INDEX apdu-file FILE"
			"\nUSB2Legacy iccd-b INDEX event"
			"\nUSB2Legacy iccd-b INDEX watch SECONDS"
			"\nUSB2Legacy ncm [INDEX capabilities|parameters|net-address|ntb-format|input-size|max-datagram|crc-mode]"
			"\nUSB2Legacy vision-stream [INDEX FILE]"
			"\nUSB2Legacy vision-stream INDEX --pgm|--ppm FILE"
			"\nUSB2Legacy vision-stream INDEX --count COUNT PREFIX"
			"\nUSB2Legacy amp [INDEX [session SCRIPT]]"
			"\nUSB2Legacy dvbci [INDEX (profile | application-info | ca-info | send FILE | receive FILE)]"
			"\nUSB2Legacy dvbmedia [INDEX send|receive LTS FILE]"
			"\nUSB2Legacy gdb [INDEX]"
			"\nUSB2Legacy rndis [INDEX [link|physical-medium|frame-limits|hardware-status|station-addresses|multicast-capacity|packet-counters|vendor-info|media|signal|association|network-types|infrastructure-mode]]"
			"\nUSB2Legacy ehset arm"
			"\nUSB2Legacy printer-id UNIT"
			"\nUSB2Legacy scsi-serial UNIT"
			"\nUSB2Legacy scsi-designators UNIT"
			"\nUSB2Legacy scsi-block-limits UNIT"
			"\nUSB2Legacy scsi-block-characteristics UNIT"
			"\nUSB2Legacy scsi-provisioning UNIT"
			"\nUSB2Legacy scsi-caching UNIT"
			"\nUSB2Legacy ipp [INDEX [info | supplies | identify | jobs [completed]]]"
			"\nUSB2Legacy ipp INDEX print FILE [MIME-TYPE] [--copies COUNT] [--sides SIDES] [--media KEYWORD] [--quality QUALITY] [--resolution X Y dpi|dpcm] [--color-mode monochrome|color] [--number-up COUNT] [--orientation ORIENTATION] [--job-name NAME] [--output-bin KEYWORD|--output-bin-name NAME [--output-bin-language LANG]] [--finishings ENUM]... [--priority 1-100] [--page-ranges LIST]"
			"\nUSB2Legacy ipp INDEX validate MIME-TYPE [--copies COUNT] [--sides SIDES] [--media KEYWORD] [--quality QUALITY] [--resolution X Y dpi|dpcm] [--color-mode monochrome|color] [--number-up COUNT] [--orientation ORIENTATION] [--job-name NAME] [--output-bin KEYWORD|--output-bin-name NAME [--output-bin-language LANG]] [--finishings ENUM]... [--priority 1-100] [--page-ranges LIST]"
			"\nUSB2Legacy ipp INDEX (status | cancel | release) JOB-ID"
			"\nUSB2Legacy ipp INDEX hold JOB-ID [PERIOD]" );

		return ( RETURN_WARN );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return ( RETURN_FAIL );
	}

	result = FALSE;
	started = FALSE;

	if ( ! OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

		if ( IUSB2 )
		{
			started = TRUE;

			result = mode == LEGACY_EHSET ? Legacy_EHSET() : Run( mode, argc, argv );

			DropInterface( (PTR) IUSB2 );
		}

		CloseDevice( request );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	if ( ( mode == LEGACY_EHSET ) && ( ! started ) )
	{
		fputs( "EHSET could not open the USB2 stack interface.\n", stderr );
	}
	else if ( ( mode != LEGACY_EHSET ) && ( ! result ) )
	{
		fputs( "USB2Legacy: no matching interface, invalid arguments, or transfer failed.\n", stderr );
	}

	return ( result ? RETURN_OK : RETURN_FAIL );
}

// --
