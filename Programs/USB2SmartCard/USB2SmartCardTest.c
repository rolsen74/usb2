
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2smartcard.h>
#include <dos/dos.h>
#include <stdio.h>

// --

static int
Probe( struct USB2SmartCardIFace *card, ULONG unit, ULONG slot, BOOL atr, UBYTE voltage, BOOL power_off )
{
	struct USB2SmartCardReply reply;
	struct USB2SmartCardInfo info;

	LONG result;
	ULONG index;
	ULONG instance;
	UBYTE bytes[USB2SMARTCARD_ATR_MAX];
	static const char * const states[] = { "active", "present, inactive", "no card", "unknown" };

	result = card->GetInstance( unit, &info, &instance );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu is unavailable (%ld).\n", unit, result );

		return ( RETURN_WARN );
	}

	result = card->CommandInstance( unit, instance, slot, USB2SCC_Status, NULL, 0, NULL, 0, & reply );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu slot %lu status failed (%ld, reader error $%02X).\n",
			unit, slot, result, (unsigned) reply.ReaderError );

		return ( RETURN_WARN );
	}

	printf( "Unit %lu slot %lu: %s.\n", unit, slot, states[reply.State] );

	if ( power_off )
	{
		result = card->CommandInstance( unit, instance, slot, USB2SCC_PowerOff, NULL, 0, NULL, 0, &reply );

		if ( result != USB2SC_Okay )
		{
			printf( "Power-off failed (%ld, reader error $%02X).\n", result, (unsigned) reply.ReaderError );

			return ( RETURN_WARN );
		}

		return ( RETURN_OK );
	}

	if ( ( ! atr ) || ( reply.State == USB2SC_NoCard ) )
	{
		return ( RETURN_OK );
	}

	result = card->CommandInstance( unit, instance, slot, USB2SCC_PowerOn, voltage ? &voltage : NULL, voltage ? 1 : 0, bytes, sizeof( bytes ), & reply );

	if ( result != USB2SC_Okay )
	{
		printf( "Power-on failed (%ld, reader error $%02X).\n", result, (unsigned) reply.ReaderError );

		return ( RETURN_WARN );
	}

	printf( "ATR:" );

	for( index = 0; index < reply.Length; index++ )
	{
		printf( " %02X", (unsigned) bytes[index] );
	}

	puts( "" );

	return ( RETURN_OK );
}

// --

static int
ExchangeFile( struct USB2SmartCardIFace *card, ULONG unit, ULONG slot, const char *path, BOOL extended )
{
	struct USB2SmartCardReply reply;
	struct USB2SmartCardInfo info;
	FILE *file;

	UBYTE *input;
	UBYTE *output;
	ULONG instance;
	ULONG length;
	ULONG index;
	ULONG input_limit;
	ULONG output_limit;
	LONG status;
	int result;
	int io_error;

	status = card->GetInstance( unit, &info, &instance );

	if ( status != USB2SC_Okay )
	{
		printf( "Unit %lu is unavailable (%ld).\n", unit, status );

		return ( RETURN_WARN );
	}

	if ( ( extended ) && ( ! ( info.Features & USB2SMARTCARD_EXTENDED_APDU ) ) )
	{
		puts( "The reader does not advertise extended APDU exchange." );

		return ( RETURN_WARN );
	}

	input_limit = extended ? USB2SMARTCARD_EXTENDED_COMMAND_MAX : USB2SMARTCARD_APDU_MAX;
	output_limit = extended ? USB2SMARTCARD_EXTENDED_RESPONSE_MAX : USB2SMARTCARD_APDU_RESPONSE_MAX;

	input = IExec->AllocVecTags( input_limit + 1, TAG_END );

	if ( ! input )
	{
		return ( RETURN_FAIL );
	}

	output = IExec->AllocVecTags( output_limit, TAG_END );

	if ( ! output )
	{
		IExec->FreeVec( input );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		printf( "Could not open APDU file %s.\n", path );

		goto cleanup;
	}

	length = fread( input, 1, input_limit + 1, file );

	io_error = ferror( file );

	if ( ( fclose( file ) ) || ( io_error ) || ( length < ( extended ? 7U : 4U ) ) || ( length > input_limit ) )
	{
		puts( "The file must contain one APDU of the selected format." );

		goto cleanup;
	}

	status = card->CommandInstance( unit, instance, slot, extended ? USB2SCC_ExchangeExtended : USB2SCC_Exchange, input, length,
		output, output_limit, &reply );

	if ( status != USB2SC_Okay )
	{
		printf( "APDU failed (%ld, reader error $%02X).\n", status, (unsigned) reply.ReaderError );

		goto cleanup;
	}

	if ( ( reply.Length < 2 ) || ( reply.Length > output_limit ) )
	{
		puts( "The driver returned an invalid response length." );

		goto cleanup;
	}

	for ( index = 0; index < reply.Length - 2; index++ )
	{
		printf( "%02X%s", (unsigned) output[index],
			( ( index % 16 == 15 ) || ( index == reply.Length - 3 ) ) ? "\n" : " " );
	}

	printf( "SW1=%02X SW2=%02X\n", (unsigned) output[reply.Length - 2], (unsigned) output[reply.Length - 1] );

	result = RETURN_OK;

cleanup:
	IExec->FreeVec( output );

	IExec->FreeVec( input );

	return ( result );
}

// --

static BOOL
PrintValues( struct USB2SmartCardCapabilitiesIFace *caps, ULONG unit, ULONG instance,
	enum USB2SmartCardValueList list, const char *label, const char *units )
{
	ULONG values[USB2SMARTCARD_VALUES_MAX];
	ULONG count;
	ULONG index;
	LONG result;

	result = caps->GetValues( unit, instance, list, values, USB2SMARTCARD_VALUES_MAX, &count );

	if ( result != USB2SC_Okay )
	{
		printf( "%s unavailable (%ld).\n", label, result );

		return ( FALSE );
	}

	if ( ! count )
	{
		printf( "%s: see descriptor limits above.\n", label );

		return ( TRUE );
	}

	printf( "%s (%s):", label, units );

	for ( index = 0; index < count; index++ )
	{
		printf( " %lu", values[index] );
	}

	puts( "" );

	return ( TRUE );
}

// --

static int
Capabilities( struct Library *driver, struct USB2SmartCardIFace *card, ULONG unit )
{
	struct USB2SmartCardInfo info;
	struct USB2SmartCardCapabilities capabilities;
	struct USB2SmartCardCapabilitiesIFace *caps;

	ULONG instance;
	LONG result;
	BOOL clocks;
	BOOL rates;
	int status;

	result = card->GetInstance( unit, &info, &instance );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu is unavailable (%ld).\n", unit, result );

		return ( RETURN_WARN );
	}

	caps = (APTR) IExec->GetInterface( driver, USB2SMARTCARD_CAPABILITIES_INTERFACE,
		USB2SMARTCARD_CAPABILITIES_VERSION, NULL );

	if ( ! caps )
	{
		puts( "The active CCID driver does not expose reader capabilities." );

		return ( RETURN_WARN );
	}

	result = caps->GetCapabilities( unit, instance, &capabilities );

	if ( result == USB2SC_Okay )
	{
		printf( "Unit %lu clock: default %lu kHz, maximum %lu kHz.\n",
			unit, capabilities.DefaultClockKHz, capabilities.MaximumClockKHz );

		printf( "Unit %lu data rate: default %lu bps, maximum %lu bps.\n",
			unit, capabilities.DefaultRateBps, capabilities.MaximumRateBps );

		clocks = PrintValues( caps, unit, instance, USB2SC_ClockFrequencies, "Selectable clocks", "kHz" );

		rates = PrintValues( caps, unit, instance, USB2SC_DataRates, "Selectable data rates", "bps" );

		status = ( clocks && rates ) ? RETURN_OK : RETURN_WARN;
	}
	else
	{
		printf( "Unit %lu capabilities unavailable (%ld).\n", unit, result );
		status = RETURN_WARN;
	}

	IExec->DropInterface( (APTR) caps );

	return ( status );
}

// --

static int
Parameters( struct Library *driver, struct USB2SmartCardIFace *card, ULONG unit, ULONG slot )
{
	struct USB2SmartCardParametersIFace *parameters;
	struct USB2SmartCardParameters data;
	struct USB2SmartCardReply reply;
	struct USB2SmartCardInfo info;

	ULONG instance;
	LONG result;

	result = card->GetInstance( unit, &info, &instance );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu is unavailable (%ld).\n", unit, result );

		return ( RETURN_WARN );
	}

	parameters = (APTR) IExec->GetInterface( driver, USB2SMARTCARD_PARAMETERS_INTERFACE,
		USB2SMARTCARD_PARAMETERS_VERSION, NULL );

	if ( ! parameters )
	{
		puts( "The active CCID driver does not expose slot parameters." );

		return ( RETURN_WARN );
	}

	result = parameters->GetParameters( unit, instance, slot, &data, &reply );

	IExec->DropInterface( (APTR) parameters );

	if ( result != USB2SC_Okay )
	{
		if ( ( result == USB2SC_ReaderError ) && ( reply.State == USB2SC_NoCard ) && ( reply.ReaderError == 0xfe ) )
		{
			printf( "Unit %lu slot %lu: no card.\n", unit, slot );
		}
		else
		{
			printf( "Unit %lu slot %lu parameters unavailable (%ld, reader error $%02X).\n",
				unit, slot, result, (unsigned) reply.ReaderError );
		}

		return ( RETURN_WARN );
	}

	printf( "Unit %lu slot %lu T=%u (%s), FI index %u, DI index %u, %s convention, guard time %u, clock stop %u.\n",
		unit, slot, (unsigned) data.Protocol, reply.State == USB2SC_Active ? "active" : "inactive",
		(unsigned) ( data.Data[0] >> 4 ), (unsigned) ( data.Data[0] & 15 ),
		( data.Data[1] & 2 ) ? "inverse" : "direct", (unsigned) data.Data[2], (unsigned) data.Data[4] );

	if ( data.Protocol )
	{
		printf( "%s checksum, BWI %u, CWI %u, IFSC %u, NAD $%02X.\n",
			( data.Data[1] & 1 ) ? "CRC" : "LRC", (unsigned) ( data.Data[3] >> 4 ),
			(unsigned) ( data.Data[3] & 15 ), (unsigned) data.Data[5], (unsigned) data.Data[6] );
	}
	else
	{
		printf( "Waiting-time integer %u.\n", (unsigned) data.Data[3] );
	}

	return ( RETURN_OK );
}

// --

static int
Watch( struct Library *driver, struct USB2SmartCardIFace *card, ULONG unit )
{
	struct USB2SmartCardEventIFace *events;
	struct USB2SmartCardEvent event;
	struct USB2SmartCardInfo info;

	uint64_t cursor;
	LONG result;
	ULONG instance;
	ULONG slot;
	UBYTE bits;

	result = card->GetInstance( unit, &info, &instance );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu is unavailable (%ld).\n", unit, result );

		return ( RETURN_WARN );
	}

	events = (APTR) IExec->GetInterface( driver, USB2SMARTCARD_EVENTS_INTERFACE, USB2SMARTCARD_EVENTS_VERSION, NULL );

	if ( ! events )
	{
		puts( "The active CCID driver does not provide slot-change events." );

		return ( RETURN_WARN );
	}

	result = events->GetCursor( unit, instance, &cursor );

	if ( result == USB2SC_Okay )
	{
		printf( "Watching Unit %lu for slot changes. Press Ctrl+C to stop.\n", unit );

		while ( ! ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) )
		{
			result = events->ReadEvent( unit, instance, &cursor, &event );

			if ( result == USB2SC_NoEvent )
			{
				IDOS->Delay( 5 );
			}
			else if ( result == USB2SC_EventOverflow )
			{
				puts( "Slot changes were lost. Resuming at the oldest available event." );
			}
			else if ( result == USB2SC_Okay )
			{
				if ( event.Slots > 4 * sizeof( event.SlotBits ) )
				{
					result = USB2SC_ProtocolError;
					break;
				}

				for ( slot = 0; slot < event.Slots; slot++ )
				{
					bits = ( event.SlotBits[slot / 4] >> ( ( slot % 4 ) * 2 ) ) & 3;

					if ( bits & 2 )
					{
						printf( "Unit %lu slot %lu: card %s.\n", unit, slot, ( bits & 1 ) ? "inserted" : "removed" );
					}
				}
			}
			else
			{
				break;
			}

			result = USB2SC_Okay;
		}
	}

	IExec->DropInterface( (APTR) events );

	if ( result != USB2SC_Okay )
	{
		printf( "Unit %lu slot-change watch stopped (%ld).\n", unit, result );

		return ( RETURN_WARN );
	}

	return ( RETURN_OK );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct Library *driver;
	struct USB2SmartCardIFace *card;
	struct USB2SmartCardInfo info;

	LONG values[10] = { 0 };
	LONG unit;
	LONG slot;
	LONG voltage;
	ULONG operations;
	ULONG index;
	ULONG found;
	int result;
	int status;

	found = 0;
	result = RETURN_OK;

	args = IDOS->ReadArgs( "UNIT/N,SLOT/N,ATR/S,WATCH/S,CAPABILITIES/S,PARAMETERS/S,APDUFILE/K,SHORTFILE/K,POWEROFF/S,VOLTAGE/N", values, NULL );

	if ( ! args )
	{
		IDOS->PrintFault( IDOS->IoErr(), "USB2SmartCardTest" );

		return ( RETURN_ERROR );
	}

	unit = values[0] ? *(LONG *) values[0] : -1;
	slot = values[1] ? *(LONG *) values[1] : 0;

	voltage = values[9] ? *(LONG *) values[9] : 0;
	operations = 0;

	for ( index = 2; index < 9; index++ )
	{
		operations += values[index] != 0;
	}

	if ( ( ( values[0] ) && ( ( unit < 0 ) || ( unit >= USB2SMARTCARD_UNITS ) ) ) ||
		( ( values[1] ) && ( ( slot < 0 ) || ( slot > 255 ) ) ) ||
		( ( unit < 0 ) && ( ( operations ) || ( values[1] ) ) ) || ( operations > 1 ) ||
		( ( values[1] ) && ( ( values[3] ) || ( values[4] ) ) ) ||
		( ( values[9] ) && ( ( ! values[2] ) || ( voltage < 1 ) || ( voltage > 3 ) ) ) )
	{
		puts( "Select UNIT (0-31) and at most one operation. Use VOLTAGE (1-3) with ATR." );
		result = RETURN_ERROR;
		goto done;
	}

	driver = IExec->OpenLibrary( USB2SMARTCARD_DRIVER, 1 );

	if ( ! driver )
	{
		puts( "No USB CCID driver is active. With cls_SmartCard.Class and cls_SmartCard.Driver installed, reconnect the reader." );
		result = RETURN_WARN;
		goto done;
	}

	card = (APTR) IExec->GetInterface( driver, USB2SMARTCARD_INSTANCE_INTERFACE, USB2SMARTCARD_INSTANCE_VERSION, NULL );

	if ( card )
	{
		if ( values[3] )
		{
			result = Watch( driver, card, unit );
		}
		else if ( values[4] )
		{
			result = Capabilities( driver, card, unit );
		}
		else if ( values[5] )
		{
			result = Parameters( driver, card, unit, slot );
		}
		else if ( ( values[6] ) || ( values[7] ) )
		{
			if ( ( values[7] ) || ( LIB_IS_AT_LEAST( driver, 1, USB2SMARTCARD_EXTENDED_REVISION ) ) )
			{
				result = ExchangeFile( card, unit, slot, (const char *) ( values[6] ? values[6] : values[7] ), values[6] != 0 );
			}
			else
			{
				puts( "Extended APDUs require cls_SmartCard.Driver 1.6." );

				result = RETURN_WARN;
			}
		}
		else if ( unit >= 0 )
		{
			if ( ( voltage ) && ( ! LIB_IS_AT_LEAST( driver, 1, USB2SMARTCARD_CONTROL_REVISION ) ) )
			{
				puts( "Explicit voltage requires cls_SmartCard.Driver 1.7." );
				result = RETURN_WARN;
			}
			else
			{
				result = Probe( card, unit, slot, values[2] != 0, voltage, values[8] != 0 );
			}
		}
		else
		{
			for( unit = 0; unit < USB2SMARTCARD_UNITS; unit++ )
			{
				status = card->GetInfo( unit, & info );

				if ( status == USB2SC_Okay )
				{
					printf( "Unit %ld USB %04X:%04X, %u slot(s), features $%08lX.\n", unit,
						(unsigned) info.Vendor, (unsigned) info.Product, (unsigned) info.Slots, info.Features );
					found++;
				}
			}

			if ( ! found )
			{
				puts( "No USB CCID readers found." );
				result = RETURN_WARN;
			}
		}

		IExec->DropInterface( (APTR) card );
	}
	else
	{
		puts( "cls_SmartCard.Driver does not expose the CCID version 2 interface." );
		result = RETURN_ERROR;
	}

	IExec->CloseLibrary( driver );

done:
	IDOS->FreeArgs( args );

	return ( result );
}

// --
