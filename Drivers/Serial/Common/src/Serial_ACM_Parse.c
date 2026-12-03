
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define ACM_NO_INTERFACE	 256U
#define ACM_CS_INTERFACE	 0x24
#define ACM_CALL_MANAGEMENT	 0x01
#define ACM_ABSTRACT_CONTROL 0x02
#define ACM_COUNTRY_SELECTION 0x07
#define ACM_UNION			 0x06

static U32
FindDataAlt ( struct SerialUnit * unit, const U8 * config, const U8 * end, U32 data_nr )
{
	const U8 *desc;
	U32 alt;
	U32 best;
	U32 in;
	U32 out;
	U32 count;
	U32 address;

	alt = ACM_NO_INTERFACE;
	best = ACM_NO_INTERFACE;
	in = 0;
	out = 0;
	count = 0;

	for ( desc = config; desc < end; desc += desc[0] )
	{
		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( ( alt < best ) && ( count == 2 ) && ( in ) && ( out ) )
			{
				best = alt;
				unit->ACMBulkIn = in;
				unit->ACMBulkOut = out;
			}

			alt = ACM_NO_INTERFACE;
			in = 0;
			out = 0;
			count = 0;

			if ( ( desc[0] >= 9 ) && ( desc[2] == data_nr ) && ( desc[4] == 2 ) &&
				( desc[5] == USBCLASS_CDC_Data ) && ( ! desc[6] ) && ( ! desc[7] ) )
			{
				alt = desc[3];
			}
		}
		else if ( ( alt < best ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			count++;

			if ( ( desc[0] >= 7 ) && ( EPADR_Dir_Number( desc[2] ) ) && ( ! ( desc[2] & 0x70 ) ) &&
				( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) && ( desc[4] | ( desc[5] & 7 ) ) )
			{
				address = desc[2];

				if ( desc[2] & EPADR_Dir_Mask )
				{
					in = address;
				}
				else
				{
					out = address;
				}
			}
		}
	}

	if ( ( alt < best ) && ( count == 2 ) && ( in ) && ( out ) )
	{
		best = alt;
		unit->ACMBulkIn = in;
		unit->ACMBulkOut = out;
	}

	return ( best );
}

// --

SEC_CODE S32
Serial_ACM_Parse ( struct SerialUnit * unit, U32 * interface, U32 * alt )
{
	struct USB2_DriverMessage * msg;
	const U8 *					config;
	const U8 *					end;
	const U8 *					desc;

	U32 size;
	U32 control;
	U32 data_nr;
	U32 call_nr;
	U32 iad_nr;
	U32 data_alt;
	U32 first;
	U32 limit;
	S32 control_in_iad;
	S32 data_in_iad;
	S32 in_control;

	msg		= unit->StartMsg;
	config	= (PTR)msg->ConfigDescriptors;
	control = msg->InterfaceDescriptor->InterfaceNumber;

	if ( ( ! config ) || ( ! msg->Function )
		 || ( USB2_Attr_Get ( msg->Function->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof ( size ) ) != sizeof ( size ) )
		 || ( size < 9 ) || ( config[0] < 9 ) || ( config[1] != DSCTYPE_Configuration )
		 || ( size != ( (U32)config[2] | ( (U32)config[3] << 8 ) ) ) )
	{
		return ( FALSE );
	}

	end		   = config + size;
	data_nr	   = ACM_NO_INTERFACE;
	call_nr	   = ACM_NO_INTERFACE;
	iad_nr	   = ACM_NO_INTERFACE;
	in_control = FALSE;

	for ( desc = config; desc < end; desc += desc[0] )
	{
		if ( ( desc[0] < 2 ) || ( desc[0] > end - desc ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			in_control = ( desc[0] >= 9 ) && ( desc[2] == control ) && ( desc[3] == msg->InterfaceDescriptor->AlternateSetting )
						 && ( desc[5] == USBCLASS_CDC_Control ) && ( desc[6] == SERIAL_ACM_SUBCLASS );
		}
		else if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( desc[0] >= 8 ) && ( desc[2] == control ) && ( desc[3] == 2 )
				  && ( desc[4] == USBCLASS_CDC_Control ) && ( desc[5] == SERIAL_ACM_SUBCLASS ) )
		{
			if ( iad_nr != ACM_NO_INTERFACE )
			{
				return ( FALSE );
			}

			iad_nr = control + 1;
		}
		else if ( ( in_control ) && ( desc[1] == ACM_CS_INTERFACE ) && ( desc[0] >= 4 ) )
		{
			switch ( desc[2] )
			{
				case ACM_ABSTRACT_CONTROL:
					unit->ACMCapabilities = desc[3];
					break;

				case ACM_COUNTRY_SELECTION:
					if ( ( desc[0] >= 6 ) && ( ! ( desc[0] & 1 ) ) )
					{
						unit->ACMCountry = desc;
					}

					break;

				case ACM_UNION:
					if ( ( desc[0] != 5 ) || ( desc[3] != control ) || ( data_nr != ACM_NO_INTERFACE ) )
					{
						return ( FALSE );
					}

					data_nr = desc[4];
					break;

				case ACM_CALL_MANAGEMENT:
					if ( ( desc[0] >= 5 ) && ( ( desc[3] & 3 ) == 3 ) )
					{
						if ( call_nr != ACM_NO_INTERFACE )
						{
							return ( FALSE );
						}

						call_nr = desc[4];
					}

					break;
			}
		}
	}

	if ( ( ( iad_nr != ACM_NO_INTERFACE ) && ( data_nr != ACM_NO_INTERFACE ) && ( iad_nr != data_nr ) ) ||
		( ( call_nr != ACM_NO_INTERFACE ) &&
		  ( ( ( data_nr != ACM_NO_INTERFACE ) && ( call_nr != data_nr ) ) ||
		    ( ( iad_nr != ACM_NO_INTERFACE ) && ( call_nr != iad_nr ) ) ) ) )
	{
		return ( FALSE );
	}

	if ( data_nr == ACM_NO_INTERFACE )
	{
		data_nr = ( iad_nr != ACM_NO_INTERFACE ) ? iad_nr : call_nr;
	}

	if ( ( data_nr == ACM_NO_INTERFACE ) || ( data_nr == control ) )
	{
		return ( FALSE );
	}

	for ( desc = config; desc < end; desc += desc[0] )
	{
		if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( desc[0] >= 8 ) )
		{
			first = desc[2];
			limit = first + desc[3];
			control_in_iad = ( control >= first ) && ( control < limit );
			data_in_iad = ( data_nr >= first ) && ( data_nr < limit );

			if ( control_in_iad != data_in_iad )
			{
				return ( FALSE );
			}
		}
	}

	data_alt = FindDataAlt ( unit, config, end, data_nr );

	if ( data_alt == ACM_NO_INTERFACE )
	{
		return ( FALSE );
	}

	*interface = data_nr;
	*alt	   = data_alt;

	return ( TRUE );
}

// --
