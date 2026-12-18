
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <stdio.h>
#include "SDRWindow.h"
#include "../../../Drivers/SDR/src/FM.h"
#include "../../../Drivers/SDR/src/OutputFile.h"

// --

static S32
TrackSamples ( PTR context, const U8 * samples, U32 bytes )
{
	struct SDRCaptureJob * job;

	BOOL report;
	BOOL spectrum;
	U8	 levels[SPECTRUM_BINS];

	job = context;

	ObtainSemaphore ( &job->Lock );

	report = ( ! job->Bytes ) || ( job->Bytes / PROGRESS_INTERVAL != ( job->Bytes + bytes ) / PROGRESS_INTERVAL );
	job->Bytes += bytes;
	spectrum = ( bytes >= SPECTRUM_BINS * 2 ) && ( job->Bytes >= job->NextSpectrum );

	if ( spectrum )
	{
		// Two bytes per complex sample, about ten updates per second.
		job->NextSpectrum = job->Bytes + job->Tuning.SampleRate / 5;
	}

	ReleaseSemaphore ( &job->Lock );

	if ( spectrum )
	{
		SDR_AnalyzeSpectrum ( &job->Analyzer, samples, bytes, levels );

		ObtainSemaphore ( &job->Lock );

		CopyMem ( levels, job->SpectrumLevels, sizeof ( levels ) );

		job->SpectrumSerial++;

		ReleaseSemaphore ( &job->Lock );
	}

	if ( ( report ) || ( spectrum ) )
	{
		Signal ( job->Owner, job->ProgressSignal );
	}

	return ( TRUE );
}

// --

static S32
WriteSamples ( PTR context, const U8 * samples, U32 bytes )
{
	struct SDRCaptureJob * job;

	job = context;

	if ( ! job->File )
	{
		job->File = SDR_OpenOutput ( job->Path, &job->Failure );

		if ( ! job->File )
		{
			return ( FALSE );
		}
	}

	job->Failure = SDR_AppendOutput ( job->File, samples, bytes, job->Bytes );

	if ( job->Failure )
	{
		return ( FALSE );
	}

	return ( TrackSamples ( job, samples, bytes ) );
}

// --

static void
CaptureReceiver ( struct SDRCaptureJob * job )
{
	struct USB2_Register * reg;
	struct Message *	   message;
	struct SDRFMMonitor	   monitor;
	struct SDRIQStatus	   status;

	U8	endpoint;
	U8	tuner;
	U32 speed;
	S32 probe;

	reg = USB2_Reg_RegisterTags ( USB2Tag_Reg_InterfaceID, &job->InterfaceID, USB2Tag_Reg_Title, "USB2SDR", TAG_END );

	if ( ! reg )
	{
		job->Failure = "Could not claim the receiver. It may be busy or disconnected.";

		return;
	}

	if ( ( USB2_Attr_Get ( reg->FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof ( speed ) ) != sizeof ( speed ) )
		 || ( speed != USBSPEED_High ) )
	{
		job->Failure = "The SDR receiver requires a high-speed USB connection.";

		goto release;
	}

	endpoint = SDR_ReceiverEndpoint ( reg );

	if ( ! endpoint )
	{
		job->Failure = "The receiver has no usable bulk input.";
	}
	else
	{
		probe = SDR_ProbeTuner ( reg->Res_Control, &tuner );

		if ( probe != RETURN_OK )
		{
			job->Failure = "Could not identify the tuner.";
		}
		else if ( ( tuner != SDR_R820T_ADDRESS ) && ( tuner != SDR_R828D_ADDRESS ) )
		{
			job->Failure = "This tuner is available for probe only.";
		}
		else if ( ! CheckSignal ( SIGBREAKF_CTRL_C ) )
		{
			job->Tuning.TunerAddress = tuner;

			if ( job->Mode == SDR_MODE_LISTEN )
			{
				monitor.Samples = TrackSamples;
				monitor.Context = job;

				job->Result = SDR_ListenFM ( reg, endpoint, &job->Tuning, SDR_OUTPUT_AUTO, job->VolumeDB, &monitor );

				job->Failure = monitor.Failure;
			}
			else if ( ( job->Mode == SDR_MODE_SCAN ) || ( job->Mode == SDR_MODE_SEEK ) )
			{
				job->Result = SDR_ScanFM ( job, reg, endpoint );
			}
			else
			{
				job->Result = SDR_StreamIQStatus ( reg, endpoint, &job->Tuning, job->Target, WriteSamples, job, &status );

				if ( ( ! job->Failure ) && ( status.Wanted ) )
				{
					snprintf ( job->ErrorText, sizeof ( job->ErrorText ), "USB read error %ld (%lu of %lu bytes).",
							   (long)status.USBError, (unsigned long)status.Actual, (unsigned long)status.Wanted );
					job->Failure = job->ErrorText;
				}
				else if ( ( ! job->Failure ) && ( status.Failure ) )
				{
					job->Failure = status.Failure;
				}

				job->RepeatedBytes = status.RepeatedBytes;
			}
		}
	}

release:
	while ( ( message = GetMsg ( reg->Stack_MsgPort ) ) )
	{
		ReplyMsg ( message );
	}

	USB2_Reg_Unregister ( reg );
}

// --

static LONG
CaptureProcess ( void )
{
	struct SDRCaptureJob * job;
	struct Task *		   task;
	struct Process *	   process;

	BOOL cancelled;

	task				  = FindTask ( NULL );
	process				  = (struct Process *)task;
	process->pr_WindowPtr = (PTR)-1;
	job					  = task->tc_UserData;

	ObtainSemaphore ( &job->Lock );

	cancelled	= job->Cancelled;
	job->Worker = task;

	ReleaseSemaphore ( &job->Lock );

	if ( ! cancelled )
	{
		SDR_InitSpectrum ( &job->Analyzer );

		CaptureReceiver ( job );
	}

	if ( ( job->File ) && ( ! Close ( job->File ) ) )
	{
		if ( ! job->Failure )
		{
			job->Failure = "Could not close the capture file.";
		}

		job->Result = RETURN_FAIL;
	}

	ObtainSemaphore ( &job->Lock );

	job->Worker = NULL;

	ReleaseSemaphore ( &job->Lock );

	return ( RETURN_OK );
}

// --

BOOL
SDR_StartCapture ( struct SDRCaptureJob * job, struct MsgPort * reply )
{
	struct Process * process;
	BPTR			 output;

	job->Worker						  = NULL;
	job->Cancelled					  = FALSE;
	job->Bytes						  = 0;
	job->NextSpectrum				  = 0;
	job->SpectrumSerial				  = 0;
	job->ScanFrequency				  = 0;
	job->FoundFrequency				  = 0;
	job->RepeatedBytes				  = 0;
	job->File						  = 0;
	job->Failure					  = NULL;
	job->Result						  = RETURN_FAIL;
	job->Death.dm_Msg.mn_Node.ln_Type = NT_MESSAGE;
	job->Death.dm_Msg.mn_ReplyPort	  = reply;
	job->Death.dm_Msg.mn_Length		  = sizeof ( job->Death );

	output = Output ();

	process = CreateNewProcTags (			  //
		NP_Name, "USB2SDR receiver",		  //
		NP_Entry, CaptureProcess,			  //
		NP_UserData, job,					  //
		NP_Child, FALSE,					  //
		NP_Output, output,					  //
		NP_CloseOutput, FALSE,				  //
		NP_StackSize, 1024 * 32,			  //
		NP_NotifyOnDeathMessage, &job->Death, //
		TAG_END								  //
	);

	return ( process != NULL );
}

// --

void
SDR_StopCapture ( struct SDRCaptureJob * job )
{
	ObtainSemaphore ( &job->Lock );

	job->Cancelled = TRUE;

	if ( job->Worker )
	{
		Signal ( job->Worker, SIGBREAKF_CTRL_C );
	}

	ReleaseSemaphore ( &job->Lock );
}

// --
