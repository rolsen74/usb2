
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Healthcare.h"

// --

#define PHDC_METADATA_FEATURE 1

// --

S32
PHDC_DataStatus( struct USB2_Register *reg, U16 number )
{
	U8 status[2];

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, REQCODE_Get_Status,
		0, number, status, sizeof( status ) ) != sizeof( status ) )
	{
		return ( -1 );
	}

	return ( status[0] | ( (U16) status[1] << 8 ) );
}

// --

S32
PHDC_MetadataMode( struct USB2_Register *reg, U16 number, S32 enable )
{
	U16 value;
	S32 status;

	status = PHDC_DataStatus( reg, number );

	if ( status < 0 )
	{
		return ( FALSE );
	}

	if ( status & 0xfffe )
	{
		fputs( "PHDC: endpoint data pending. Drain it using the current mode before changing metadata mode.\n", stderr );

		return ( FALSE );
	}

	value = PHDC_METADATA_FEATURE | ( enable ? PHDC_QOS_VERSION << 8 : 0 );

	return ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		enable ? REQCODE_Set_Feature : REQCODE_Clear_Feature, value, number, NULL, 0 ) == 0 );
}

// --

static S32
Healthcare( struct USB2_Register *reg, struct LegacyTarget *target, struct PHDCInterface *interface,
	int argc, char **argv )
{
	const struct PHDCEndpoint *pipe;

	U32 address;
	U32 index;
	U32 byte;
	U16 number;
	U32 limit;
	U8 alternate;
	S32 status;

	number = target->Interface.IFC_Num;

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface, REQCODE_Get_Interface,
		0, number, &alternate, sizeof( alternate ) ) != sizeof( alternate ) )
	{
		return ( FALSE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "alternates" ) ) )
	{
		return ( PHDC_ListAlternates( target, alternate, interface ) );
	}

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "alternate" ) ) )
	{
		if ( ( ! Legacy_Number( argv[1], 255, &address ) ) ||
			( ! PHDC_LoadDescriptors( target, address, interface ) ) )
		{
			return ( FALSE );
		}

		if ( address == alternate )
		{
			return ( TRUE );
		}

		if ( ! PHDC_AlternateEmpty( target, alternate ) )
		{
			status = PHDC_DataStatus( reg, number );

			if ( ( status < 0 ) || ( status & 0xfffe ) )
			{
				fputs( "PHDC: could not establish that the current alternate is idle.\n", stderr );

				return ( FALSE );
			}
		}

		return ( USB2_Ifc_SetAlt( reg, &target->Interface, address | USB2_IFC_ALT_FORCE ) );
	}

	if ( ! PHDC_LoadDescriptors( target, alternate, interface ) )
	{
		fputs( "PHDC: active alternate is unusable. Use alternates to list the available settings.\n", stderr );

		return ( FALSE );
	}

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "session" ) ) )
	{
		return ( PHDC_Session( reg, target, interface, argv[1] ) );
	}

	if ( ! argc )
	{
		status = PHDC_DataStatus( reg, number );

		if ( status < 0 )
		{
			return ( FALSE );
		}

		printf( "PHDC alternate %u, data format %02X, capabilities %02X, pending endpoint bits %04X\n",
			(unsigned) alternate, (unsigned) interface->Format, (unsigned) interface->Capabilities, (unsigned) status );

		if ( ( interface->Format == 2 ) && ( ! interface->HasSpecializations ) )
		{
			puts( "PHDC: IEEE 11073 function extension missing." );
		}

		for ( index = 0; index < interface->SpecializationCount; index++ )
		{
			printf( "IEEE 11073 specialization 0x%04X\n", (unsigned) interface->Specializations[index] );
		}

		for ( index = 0; index < interface->Count; index++ )
		{
			pipe = &interface->Endpoints[index];

			printf( "Endpoint 0x%02X  %s %s  QoS version %02X",
				(unsigned) pipe->Address, pipe->Type == EPATT_Type_Bulk ? "Bulk" : "Interrupt",
				pipe->Address & EPADR_Dir_In ? "IN" : "OUT", (unsigned) pipe->QoSVersion );

			if ( pipe->QoSVersion == PHDC_QOS_VERSION )
			{
				printf( "  bins 0x%02X", (unsigned) pipe->QoS );
			}

			if ( pipe->HasStaticMetadata )
			{
				printf( "  static metadata (%u bytes)", (unsigned) pipe->StaticMetadataLength );

				for ( byte = 0; byte < pipe->StaticMetadataLength; byte++ )
				{
					printf( " %02X", (unsigned) pipe->StaticMetadata[byte] );
				}
			}

			putchar( '\n' );
		}

		return ( TRUE );
	}

	if ( ! strcmp( argv[0], "exchange" ) )
	{
		// Keep the legacy pair numbering in descriptor order for this alternate.
		target->InputCount = 0;
		target->OutputCount = 0;

		for ( index = 0; index < interface->Count; index++ )
		{
			pipe = &interface->Endpoints[index];

			if ( pipe->Type == EPATT_Type_Bulk )
			{
				if ( pipe->Address & EPADR_Dir_In )
				{
					target->Inputs[target->InputCount++] = pipe->Address;
				}
				else
				{
					target->Outputs[target->OutputCount++] = pipe->Address;
				}
			}
		}

		return ( Legacy_ExchangeFiles( reg, target, argc - 1, argv + 1, 0 ) );
	}

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "metadata" ) ) && ( interface->Capabilities & PHDC_METADATA_CAPABILITY ) )
	{
		if ( ( interface->MetadataUsable ) && ( ! strcmp( argv[1], "on" ) ) )
		{
			return ( PHDC_MetadataMode( reg, number, TRUE ) );
		}

		if ( ! strcmp( argv[1], "off" ) )
		{
			return ( PHDC_MetadataMode( reg, number, FALSE ) );
		}

		return ( FALSE );
	}

	if ( ( argc < 3 ) || ( ! Legacy_Number( argv[1], 0x8f, &address ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < interface->Count; index++ )
	{
		pipe = &interface->Endpoints[index];

		if ( pipe->Address != address )
		{
			continue;
		}

		if ( ( argc == 4 ) && ( pipe->Type == EPATT_Type_Interrupt ) && ( ! strcmp( argv[0], "interrupt" ) ) )
		{
			return ( ( Legacy_Number( argv[2], LEGACY_LIMIT, &limit ) ) && ( limit ) &&
				( PHDC_ReadInterrupt( reg, target, pipe, limit, argv[3] ) ) );
		}

		if ( pipe->Type != EPATT_Type_Bulk )
		{
			return ( FALSE );
		}

		if ( ( argc == 3 ) && ( ! ( pipe->Address & EPADR_Dir_In ) ) && ( ! strcmp( argv[0], "raw-send" ) ) )
		{
			return ( PHDC_RawBulk( reg, target, pipe, LEGACY_LIMIT, argv[2], FALSE ) );
		}

		if ( ( argc == 4 ) && ( pipe->Address & EPADR_Dir_In ) && ( ! strcmp( argv[0], "raw-receive" ) ) )
		{
			return ( ( Legacy_Number( argv[2], LEGACY_LIMIT, &limit ) ) && ( limit ) &&
				( PHDC_RawBulk( reg, target, pipe, limit, argv[3], TRUE ) ) );
		}

		if ( ! interface->MetadataUsable )
		{
			return ( FALSE );
		}

		if ( ( argc >= 4 ) && ( pipe->Address & EPADR_Dir_In ) && ( ! strcmp( argv[0], "receive" ) ) )
		{
			return ( ( Legacy_Number( argv[2], LEGACY_LIMIT, &limit ) ) && ( limit ) &&
				( PHDC_ReceiveGroup( reg, target, pipe, limit, argv[3], argc - 4, argv + 4 ) ) );
		}

		if ( ( argc >= 5 ) && ( ! ( pipe->Address & EPADR_Dir_In ) ) && ( ! strcmp( argv[0], "send" ) ) )
		{
			return ( PHDC_SendGroup( reg, target, pipe, argc - 2, argv + 2 ) );
		}

		break;
	}

	return ( FALSE );
}

// --

S32
Legacy_Healthcare( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct PHDCInterface *interface;

	S32 result;

	interface = malloc( sizeof( *interface ) );

	if ( ! interface )
	{
		return ( FALSE );
	}

	result = Healthcare( reg, target, interface, argc, argv );

	free( interface );

	return ( result );
}

// --
