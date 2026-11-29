
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <devices/usb2audio.h>
#include <string.h>
#include "SDRTest.h"

// --

struct USB2IFace * IUSB2;

// --

static S32
ProbeReceiver ( S32 receiver, struct SDRTuning * tuning, U8 * samples, U64 bytes, S32 listen, U32 output, const char * record )
{
	struct USB2_Device_Desc descriptor;
	struct USB2_Interface ifc;
	struct USB2_Register * reg;

	U8 endpoint;
	U8 tunerAddress;
	U32 index;
	U32 speed;
	S32 probe;
	S32 selected;
	S32 result;

	index = ( receiver < 0 ) ? 0 : receiver;
	result = RETURN_FAIL;

	for ( ;; index++ )
	{
		// Count busy interfaces too so a successful claim by another task keeps their indices.
		if ( ! SDR_FindReceiver ( index, &ifc, &descriptor ) )
		{
			if ( ( receiver >= 0 ) || ( ! index ) )
			{
				Printf ( "No supported RTL2832U receiver at index %lu.\n", index );
			}
			else if ( tuning->Frequency )
			{
				Printf ( "No available high-speed receiver with a supported R82xx tuner.\n" );
			}

			break;
		}

		reg = USB2_Reg_RegisterTags ( USB2Tag_Reg_InterfaceID, &ifc.IFC_ID, USB2Tag_Reg_Title, "USB2SDRTest", TAG_END );

		if ( reg )
		{
			endpoint = SDR_ReceiverEndpoint ( reg );
			selected = FALSE;

			if ( endpoint )
			{
				Printf ( "Receiver %lu, RTL2832U %04lx:%04lx, interface 0, Bulk IN $%02lx\n", index,
						 (U32)LE_SWAP16 ( descriptor.VendorID ), (U32)LE_SWAP16 ( descriptor.DeviceID ), (U32)endpoint );

				probe = SDR_ProbeTuner ( reg->Res_Control, &tunerAddress );

				if ( ! tuning->Frequency )
				{
					selected = ( probe == RETURN_OK );

					if ( probe != RETURN_FAIL )
					{
						result = probe;
					}
				}
				else if ( ( probe == RETURN_OK ) && ( ( tunerAddress == SDR_R820T_ADDRESS ) || ( tunerAddress == SDR_R828D_ADDRESS ) ) )
				{
					if ( ( USB2_Attr_Get ( reg->FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof ( speed ) ) == sizeof ( speed ) )
						 && ( speed == USBSPEED_High ) )
					{
						selected = TRUE;
						tuning->TunerAddress = tunerAddress;

						if ( listen )
						{
							result = SDR_ListenFM ( reg, endpoint, tuning, output, SDR_FM_DEFAULT_DB, NULL );
						}
						else if ( record )
						{
							result = SDR_RecordIQ ( reg, endpoint, tuning, record, bytes );
						}
						else
						{
							result = SDR_CaptureIQ ( reg, endpoint, tuning, samples, bytes );
						}
					}
					else
					{
						Printf ( "I/Q capture requires a high-speed USB connection.\n" );
					}
				}
				else if ( probe == RETURN_OK )
				{
					Printf ( "I/Q capture requires an R820T-family or R828D tuner.\n" );
				}
			}

			SDR_ReceiverDetached ( reg );

			USB2_Reg_Unregister ( reg );

			if ( selected )
			{
				break;
			}
		}
		else
		{
			Printf ( "Could not claim RTL2832U receiver %lu. It may already be in use.\n", index );
		}

		if ( receiver >= 0 )
		{
			break;
		}
	}

	return ( result );
}

// --

int
main ( int argc, char ** argv )
{
	struct SDRTuning   tuning;
	struct RDArgs *	   args;
	struct MsgPort *   port;
	struct IORequest * request;

	const char * path;
	U8 *		 samples;
	LONG		 options[13];
	U32			 seconds;
	U64			 bytes;
	U32			 output;
	S32			 receiver;
	S32			 listen;
	S32			 saveWav;
	S32			 stream;
	S32			 result;
	S32			 error;

	(void)argv;
	args	   = NULL;
	request	   = NULL;
	port	   = NULL;
	memset ( options, 0, sizeof ( options ) );

	tuning = (struct SDRTuning) { .SampleRate = SDR_SAMPLE_RATE, .Gain = -1 };
	seconds	   = 1;
	bytes	   = 0;
	samples	   = NULL;
	output	   = SDR_OUTPUT_AUTO;
	receiver   = -1;
	listen	   = FALSE;
	saveWav	   = FALSE;
	stream	   = FALSE;
	path	   = "RAM:usb2sdr.iq";
	result	   = RETURN_FAIL;

	if ( argc )
	{
		args = ReadArgs ( "CAPTURE/K/N,FILE/K,DECODE/K,WAV/K,SECONDS/K/N,LISTEN/K/N,OUTPUT/K/N,RECEIVER/K/N,RATE/K/N,GAIN/K/N,BANDWIDTH/K/N,PPM/K/N,STREAM/S", options, NULL );

		if ( ! args )
		{
			PrintFault ( IoErr (), "USB2SDRTest" );

			goto bailout;
		}
	}

	if ( options[8] )
	{
		tuning.SampleRate = *(LONG *)options[8];

		if ( ( tuning.SampleRate < SDR_MIN_SAMPLE_RATE ) || ( tuning.SampleRate > SDR_MAX_SAMPLE_RATE ) ||
			 ( tuning.SampleRate % SDR_FM_DECIMATION ) )
		{
			Printf ( "RATE expects 1024000 to 2400000 samples/s, divisible by four.\n" );

			goto bailout;
		}
	}

	if ( options[2] )
	{
		if ( ( options[0] ) || ( options[1] ) || ( options[4] ) || ( options[5] ) || ( options[6] ) || ( options[7] ) ||
			 ( options[9] ) || ( options[10] ) || ( options[11] ) || ( options[12] ) )
		{
			Printf ( "Use DECODE with the input file and optional WAV and RATE settings.\n" );

			goto bailout;
		}

		path = options[3] ? (const char *)options[3] : "RAM:usb2sdr.wav";

		result = SDR_DecodeFM ( (const char *)options[2], path, tuning.SampleRate );

		goto bailout;
	}

	if ( options[5] )
	{
		if ( ( options[0] ) || ( options[1] ) || ( options[3] ) || ( options[4] ) || ( options[12] ) )
		{
			Printf ( "Use LISTEN with a frequency in Hz and an optional OUTPUT unit.\n" );

			goto bailout;
		}

		listen = TRUE;
	}

	if ( options[6] )
	{
		output = *(LONG *)options[6];

		if ( ( ! listen ) || ( output < AUDIO_PLAYBACK_UNIT_BASE ) || ( ( output >= AUDIO_MAX_UNITS ) && ( output < AUDIO_NATIVE_OUTPUT_BASE ) ) ||
			 ( output >= AUDIO_NATIVE_MAX_UNITS ) )
		{
			Printf ( "OUTPUT selects a USB audio playback unit for LISTEN.\n" );

			goto bailout;
		}
	}

	if ( options[7] )
	{
		receiver = *(LONG *)options[7];

		if ( receiver < 0 )
		{
			Printf ( "RECEIVER expects a zero-based receiver index.\n" );

			goto bailout;
		}
	}

	if ( ( ! options[0] ) && ( ( options[1] ) || ( options[3] ) || ( options[4] ) ) )
	{
		Printf ( "Use CAPTURE with a frequency in Hz before specifying FILE, WAV or SECONDS.\n" );

		goto bailout;
	}

	if ( ( options[1] ) && ( options[3] ) )
	{
		Printf ( "Choose FILE for raw I/Q or WAV for FM audio.\n" );

		goto bailout;
	}

	if ( options[12] )
	{
		if ( ( ! options[0] ) || ( options[3] ) || ( ! options[1] ) )
		{
			Printf ( "STREAM requires CAPTURE and an explicit FILE path.\n" );

			goto bailout;
		}

		stream = TRUE;
		seconds = 0;
	}

	if ( ( options[0] ) || ( listen ) )
	{
		tuning.Frequency = *(LONG *)( listen ? options[5] : options[0] );
		tuning.Gain = options[9] ? *(LONG *)options[9] : -1;
		tuning.Bandwidth = options[10] ? *(LONG *)options[10] : 0;
		tuning.PPM = options[11] ? *(LONG *)options[11] : 0;

		if ( ! SDR_ValidTuning ( &tuning ) )
		{
			Printf ( "Use 25000000 to 1700000000 Hz, GAIN -1 to 496, BANDWIDTH 0, 6000000, 7000000 or 8000000 Hz, and PPM -200 to 200.\n" );

			goto bailout;
		}

		if ( ( ( listen ) || ( options[3] ) ) &&
			 ( ( tuning.Frequency < SDR_FM_MIN_HZ ) || ( tuning.Frequency > SDR_FM_MAX_HZ ) ) )
		{
			Printf ( "FM audio requires a frequency from 87500000 to 108000000 Hz.\n" );

			goto bailout;
		}
	}
	else if ( ( options[8] ) || ( options[9] ) || ( options[10] ) || ( options[11] ) )
	{
		Printf ( "Use tuner settings with CAPTURE or LISTEN.\n" );

		goto bailout;
	}

	if ( options[4] )
	{
		seconds = *(LONG *)options[4];

		if ( ( ! seconds ) || ( seconds > ( stream ? 0x7fffffffU : SDR_MAX_CAPTURE_SECONDS ) ) )
		{
			Printf ( "SECONDS must be between 1 and %lu.\n", stream ? 0x7fffffffU : SDR_MAX_CAPTURE_SECONDS );

			goto bailout;
		}
	}

	if ( options[1] )
	{
		path = (const char *)options[1];
	}
	else if ( options[3] )
	{
		path	= (const char *)options[3];
		saveWav = TRUE;
	}

	if ( options[0] )
	{
		bytes = (U64)seconds * tuning.SampleRate * 2;
	}

	if ( ( options[0] ) && ( ! stream ) )
	{
		samples = AllocVecTags ( (U32)bytes, TAG_END );

		if ( ! samples )
		{
			Printf ( "Could not allocate the I/Q capture buffer.\n" );

			goto bailout;
		}
	}

	port = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	request = AllocSysObjectTags ( ASOT_IOREQUEST, ASOIOR_Size, sizeof ( *request ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		goto bailout;
	}

	error = OpenDevice ( "usb2.device", 0, request, 0 );

	if ( error )
	{
		Printf ( "Could not open usb2.device (error %ld).\n", error );

		goto bailout;
	}

	IUSB2 = (PTR)GetInterface ( (PTR)request->io_Device, "main", 1, NULL );

	if ( IUSB2 )
	{
		result = ProbeReceiver ( receiver, &tuning, samples, bytes, listen, output, stream ? path : NULL );

		DropInterface ( (PTR)IUSB2 );
	}
	else
	{
		Printf ( "Could not open the usb2.device main interface.\n" );
	}

	CloseDevice ( request );

	if ( ( samples ) && ( ( result == RETURN_OK ) || ( result == RETURN_WARN ) ) )
	{
		if ( saveWav )
		{
			Printf ( "Decoding captured I/Q to mono FM audio...\n" );

			error = ! SDR_WriteFM ( path, samples, 0, bytes, tuning.SampleRate );
		}
		else
		{
			error = ! SDR_SaveIQ ( path, samples, (U32)bytes );
		}

		if ( error )
		{
			result = RETURN_FAIL;
		}
	}

bailout:
	FreeVec ( samples );

	FreeSysObject ( ASOT_IOREQUEST, request );

	FreeSysObject ( ASOT_PORT, port );

	if ( args )
	{
		FreeArgs ( args );
	}

	return ( result );
}

// --
