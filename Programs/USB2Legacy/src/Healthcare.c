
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

static S32
DataStatus( struct USB2_Register *reg, U16 number )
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

static S32
MetadataMode( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCInterface *interface, const char *mode )
{
	U16 number;
	U16 value;
	S32 status;
	S32 enable;

	enable = ! strcmp( mode, "on" );

	if ( ( ! enable ) && ( strcmp( mode, "off" ) ) )
	{
		return ( FALSE );
	}

	number = target->Interface.IFC_Num;

	status = DataStatus( reg, number );

	if ( status < 0 )
	{
		return ( FALSE );
	}

	if ( status & interface->StatusMask )
	{
		fputs( "PHDC: endpoint data pending. Drain it using the current mode before changing metadata mode.\n", stderr );

		return ( FALSE );
	}

	value = PHDC_METADATA_FEATURE | ( enable ? PHDC_QOS_VERSION << 8 : 0 );

	return ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		enable ? REQCODE_Set_Feature : REQCODE_Clear_Feature, value, number, NULL, 0 ) == 0 );
}

// --

S32
Legacy_Healthcare( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct PHDCInterface interface;
	const struct PHDCEndpoint *pipe;

	U32 address;
	U32 index;
	U32 limit;
	U8 alternate;
	S32 status;

	if ( ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface, REQCODE_Get_Interface,
		0, target->Interface.IFC_Num, &alternate, sizeof( alternate ) ) != sizeof( alternate ) ) ||
		( ! PHDC_LoadDescriptors( target, alternate, &interface ) ) )
	{
		return ( FALSE );
	}

	if ( ! argc )
	{
		status = DataStatus( reg, target->Interface.IFC_Num );

		if ( status < 0 )
		{
			return ( FALSE );
		}

		printf( "PHDC alternate %u, data format %02X, capabilities %02X, pending endpoint bits %04X\n",
			(unsigned) alternate, (unsigned) interface.Format, (unsigned) interface.Capabilities, (unsigned) status );

		for ( index = 0; index < interface.Count; index++ )
		{
			pipe = &interface.Endpoints[index];

			printf( "Endpoint 0x%02X  %s %s  QoS version %02X",
				(unsigned) pipe->Address, pipe->Type == EPATT_Type_Bulk ? "Bulk" : "Interrupt",
				pipe->Address & EPADR_Dir_In ? "IN" : "OUT", (unsigned) pipe->QoSVersion );

			if ( pipe->QoSVersion == PHDC_QOS_VERSION )
			{
				printf( "  bins 0x%02X", (unsigned) pipe->QoS );
			}

			putchar( '\n' );
		}

		return ( TRUE );
	}

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "alternate" ) ) )
	{
		if ( ! Legacy_Number( argv[1], 255, &address ) )
		{
			return ( FALSE );
		}

		if ( address == alternate )
		{
			return ( TRUE );
		}

		status = DataStatus( reg, target->Interface.IFC_Num );

		return ( ( status >= 0 ) && ( ! ( status & interface.StatusMask ) ) &&
			( PHDC_LoadDescriptors( target, address, &interface ) ) &&
			( USB2_Ifc_SetAlt( reg, &target->Interface, address ) ) );
	}

	if ( ! strcmp( argv[0], "exchange" ) )
	{
		// Keep the legacy pair numbering in descriptor order for this alternate.
		target->InputCount = 0;
		target->OutputCount = 0;

		for ( index = 0; index < interface.Count; index++ )
		{
			pipe = &interface.Endpoints[index];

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

	if ( ( argc == 2 ) && ( ! strcmp( argv[0], "metadata" ) ) && ( interface.Capabilities & PHDC_METADATA_CAPABILITY ) )
	{
		return ( MetadataMode( reg, target, &interface, argv[1] ) );
	}

	if ( ( argc < 3 ) || ( ! Legacy_Number( argv[1], 0x8f, &address ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < interface.Count; index++ )
	{
		pipe = &interface.Endpoints[index];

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

		if ( ! ( interface.Capabilities & PHDC_METADATA_CAPABILITY ) )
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
