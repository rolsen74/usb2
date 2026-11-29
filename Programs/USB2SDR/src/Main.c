
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <classes/window.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include "SDRWindow.h"

// --

struct USB2IFace *IUSB2;
struct IntuitionIFace *IIntuition;
struct GraphicsIFace *IGraphics;

static const char Version[] __attribute__((used)) = "$VER: USB2SDR 1.7 (28.11.2026)";

static const char * const Classes[CLASS_COUNT] =
{
	"window.class",
	"layout.gadget",
	"button.gadget",
	"chooser.gadget",
	"integer.gadget",
	"label.image",
	"string.gadget",
};

// --

static void
UpdateScan( struct SDRWindow *app, BOOL finished )
{
	struct SDRCaptureJob *job;

	U32 frequency;
	BOOL cancelled;
	char text[80];

	job = &app->Job;

	ObtainSemaphore( &job->Lock );

	frequency = job->ScanFrequency;
	cancelled = job->Cancelled;

	ReleaseSemaphore( &job->Lock );

	if ( ! finished )
	{
		if ( ! cancelled )
		{
			snprintf( text, sizeof( text ), "Searching FM from %lu.%01lu MHz...",
				(unsigned long) frequency / 1000000, (unsigned long) frequency % 1000000 / 100000 );

			SDR_Status( app, text );
		}

		return;
	}

	if ( cancelled )
	{
		SDR_Status( app, "FM search stopped." );
	}
	else if ( job->Failure )
	{
		SDR_Status( app, job->Failure );
	}
	else if ( job->Result != RETURN_OK )
	{
		SDR_Status( app, "FM search stopped after a receiver error." );
	}
	else if ( job->FoundFrequency )
	{
		SDR_SelectFM( app, job->FoundFrequency );
	}
	else
	{
		SDR_Status( app, "No strong FM signal found." );
	}
}

// --

void
SDR_UpdateCapture( struct SDRWindow *app, BOOL finished )
{
	struct SDRCaptureJob *job;

	U64 written;
	BOOL cancelled;
	const char *status;
	char text[160];

	job = &app->Job;

	if ( ( job->Mode == SDR_MODE_SCAN ) || ( job->Mode == SDR_MODE_SEEK ) )
	{
		UpdateScan( app, finished );

		return;
	}

	SDR_CollectSpectrum( app );

	ObtainSemaphore( &job->Lock );

	written = job->Bytes;
	cancelled = job->Cancelled;

	ReleaseSemaphore( &job->Lock );

	if ( job->Mode == SDR_MODE_LISTEN )
	{
		if ( ! finished )
		{
			if ( ! cancelled )
			{
				snprintf( text, sizeof( text ), "Listening to %lu.%03lu MHz",
					(unsigned long) job->Tuning.Frequency / 1000000, (unsigned long) job->Tuning.Frequency % 1000000 / 1000 );

				SDR_Status( app, text );
			}

			return;
		}

		status = job->Failure;

		if ( ! status )
		{
			if ( job->Result == RETURN_WARN )
			{
				status = "FM stopped with a receiver or audio warning.";
			}
			else if ( ( cancelled ) || ( job->Result == RETURN_OK ) )
			{
				status = "FM listening stopped.";
			}
			else
			{
				status = "FM listening failed.";
			}
		}

		SDR_Status( app, status );

		return;
	}

	if ( ! finished )
	{
		if ( ! cancelled )
		{
			snprintf( text, sizeof( text ), "Capturing %llu bytes", (unsigned long long) written );

			SDR_Status( app, text );
		}

		return;
	}

	if ( job->Failure )
	{
		snprintf( text, sizeof( text ), "%s Saved %llu bytes.", job->Failure, (unsigned long long) written );
	}
	else if ( job->RepeatedBytes )
	{
		snprintf( text, sizeof( text ), "Repeated I/Q (%lu-byte period). Saved %llu bytes.",
			(unsigned long) job->RepeatedBytes, (unsigned long long) written );
	}
	else if ( ( cancelled ) && ( ( ! job->Target ) || ( written < job->Target ) ) )
	{
		snprintf( text, sizeof( text ), "Stopped. Saved %llu bytes.", (unsigned long long) written );
	}
	else if ( job->Result == RETURN_FAIL )
	{
		snprintf( text, sizeof( text ), "Capture failed. Saved %llu bytes.", (unsigned long long) written );
	}
	else if ( job->Result == RETURN_WARN )
	{
		snprintf( text, sizeof( text ), "Saved %llu bytes. Receiver shutdown reported an error.", (unsigned long long) written );
	}
	else
	{
		snprintf( text, sizeof( text ), "Capture complete. Saved %llu bytes.", (unsigned long long) written );
	}

	SDR_Status( app, text );
}

// --

static void
RunWindow( struct SDRWindow *app )
{
	ULONG windowSignal;
	U32 replySignal;
	U32 signals;

	windowSignal = 0;
	replySignal = 1UL << app->Reply->mp_SigBit;

	GetAttr( WINDOW_SigMask, app->Main, &windowSignal );

	while( ( ! app->Closing ) || ( app->Active ) )
	{
		signals = Wait( windowSignal | replySignal | app->Job.ProgressSignal | SIGBREAKF_CTRL_C );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			if ( app->Active )
			{
				SDR_RequestStop( app );
			}
			else
			{
				app->Closing = TRUE;
			}
		}

		if ( ( ! app->Closing ) && ( signals & windowSignal ) )
		{
			SDR_HandleWindow( app );
		}

		if ( ( signals & replySignal ) && ( GetMsg( app->Reply ) ) )
		{
			app->Active = FALSE;

			SDR_UpdateControls( app );

			if ( ( app->Closing ) || ( app->StopRequested ) || ( app->Job.Failure ) ||
				( ( app->Job.Result != RETURN_OK ) &&
				  ( ( app->Job.Mode != SDR_MODE_LISTEN ) || ( app->Job.Result != RETURN_WARN ) ) ) ||
				( ! SDR_ContinueFM( app ) ) )
			{
				app->RetuneFrequency = 0;
				app->SeekPending = FALSE;

				SDR_UpdateCapture( app, TRUE );
			}
		}
		else if ( ( signals & app->Job.ProgressSignal ) && ( app->Active ) )
		{
			SDR_UpdateCapture( app, FALSE );
		}
	}
}

// --

int
main( void )
{
	struct SDRWindow *app;
	struct Library *intuition;
	struct Library *graphics;
	struct MsgPort *usbPort;
	struct IORequest *usbRequest;

	U32 index;
	S32 result;
	S32 progressBit;
	BOOL usbOpen;

	result = RETURN_FAIL;
	progressBit = -1;
	intuition = NULL;
	graphics = NULL;
	usbPort = NULL;
	usbRequest = NULL;
	usbOpen = FALSE;

	app = AllocVecTags( sizeof( *app ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! app )
	{
		return ( result );
	}

	intuition = OpenLibrary( "intuition.library", 50 );

	if ( ! intuition )
	{
		goto bailout;
	}

	IIntuition = (PTR) GetInterface( intuition, "main", 1, NULL );

	if ( ! IIntuition )
	{
		goto bailout;
	}

	graphics = OpenLibrary( "graphics.library", 50 );

	if ( ! graphics )
	{
		goto bailout;
	}

	IGraphics = (PTR) GetInterface( graphics, "main", 1, NULL );

	if ( ! IGraphics )
	{
		goto bailout;
	}

	for( index = 0; index < CLASS_COUNT; index++ )
	{
		app->Bases[index] = OpenClass( Classes[index], 50, &app->Classes[index] );

		if ( ! app->Bases[index] )
		{
			goto bailout;
		}
	}

	app->Reply = AllocSysObjectTags( ASOT_PORT, TAG_END );

	usbPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	progressBit = AllocSignal( -1 );

	if ( ( ! app->Reply ) || ( ! usbPort ) || ( progressBit < 0 ) )
	{
		goto bailout;
	}

	usbRequest = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *usbRequest ),
		ASOIOR_ReplyPort, usbPort, TAG_END );

	if ( ! usbRequest )
	{
		goto bailout;
	}

	if ( OpenDevice( "usb2.device", 0, usbRequest, 0 ) )
	{
		fprintf( stderr, "USB2SDR could not open usb2.device.\n" );

		goto bailout;
	}

	usbOpen = TRUE;

	IUSB2 = (PTR) GetInterface( (PTR) usbRequest->io_Device, "main", 1, NULL );

	if ( ! IUSB2 )
	{
		goto bailout;
	}

	InitSemaphore( &app->Job.Lock );

	app->Job.Owner = FindTask( NULL );

	app->Job.ProgressSignal = 1UL << progressBit;

	strcpy( app->Path, "RAM:usb2sdr.iq" );

	if ( ! SDR_OpenWindow( app ) )
	{
		goto bailout;
	}

	RunWindow( app );

	result = RETURN_OK;

bailout:
	if ( IUSB2 )
	{
		DropInterface( (PTR) IUSB2 );
	}

	if ( usbOpen )
	{
		CloseDevice( usbRequest );
	}

	if ( progressBit >= 0 )
	{
		FreeSignal( progressBit );
	}

	FreeSysObject( ASOT_IOREQUEST, usbRequest );

	FreeSysObject( ASOT_PORT, usbPort );

	FreeSysObject( ASOT_PORT, app->Reply );

	if ( IIntuition )
	{
		DisposeObject( app->Main );

		if ( app->SpectrumClass )
		{
			FreeClass( app->SpectrumClass );
		}

		for( index = CLASS_COUNT; index; index-- )
		{
			if ( app->Bases[index - 1] )
			{
				CloseClass( app->Bases[index - 1] );
			}
		}

		DropInterface( (PTR) IIntuition );
	}

	if ( intuition )
	{
		CloseLibrary( intuition );
	}

	if ( IGraphics )
	{
		DropInterface( (PTR) IGraphics );
	}

	if ( graphics )
	{
		CloseLibrary( graphics );
	}

	FreeVec( app );

	if ( result != RETURN_OK )
	{
		fprintf( stderr, "USB2SDR could not start.\n" );
	}

	return ( result );
}

// --
