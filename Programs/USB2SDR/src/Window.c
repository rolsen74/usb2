
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <classes/window.h>
#include <gadgets/button.h>
#include <gadgets/chooser.h>
#include <gadgets/integer.h>
#include <gadgets/layout.h>
#include <gadgets/string.h>
#include <images/label.h>
#include <stdio.h>
#include <string.h>
#include "SDRWindow.h"
#include "../../../Drivers/SDR/src/FM.h"

// --

static const U32 Bandwidths[] = { 0, 6000000, 7000000, 8000000 };
static STRPTR BandwidthLabels[] = { "Default (6 MHz)", "6 MHz", "7 MHz", "8 MHz", NULL };

// --

static BOOL
AddLayoutGadget( struct SDRWindow *app, Object *layout, enum SDRGadget id, Object *gadget, const char *text )
{
	struct TagItem tags[2];
	Object *label;

	label = NULL;

	if ( text )
	{
		label = NewObject( app->Classes[CLASS_LABEL], NULL, LABEL_Text, text, TAG_END );
	}

	tags[0].ti_Tag = label ? CHILD_Label : TAG_IGNORE;
	tags[0].ti_Data = (Tag) label;
	tags[1].ti_Tag = TAG_END;
	tags[1].ti_Data = 0;

	if ( ( gadget ) && ( ( ! text ) || ( label ) ) && ( IDoMethod( layout, LM_ADDCHILD, NULL, gadget, tags ) ) )
	{
		app->Gadgets[id] = gadget;

		return ( TRUE );
	}

	DisposeObject( gadget );

	DisposeObject( label );

	return ( FALSE );
}

// --

static BOOL
AddNumber( struct SDRWindow *app, Object *layout, enum SDRGadget id, const char *label, S32 value, S32 low, S32 high )
{
	Object *gadget;

	gadget = NewObject( app->Classes[CLASS_INTEGER], NULL,
		GA_ID, id, GA_TabCycle, TRUE, INTEGER_Number, value, INTEGER_Minimum, low, INTEGER_Maximum, high,
		INTEGER_Arrows, FALSE, INTEGER_MinVisible, 10, TAG_END );

	return ( AddLayoutGadget( app, layout, id, gadget, label ) );
}

// --

static BOOL
AddButton( struct SDRWindow *app, Object *layout, enum SDRGadget id, const char *text )
{
	Object *gadget;

	gadget = NewObject( app->Classes[CLASS_BUTTON], NULL, GA_ID, id, GA_RelVerify, TRUE, GA_Text, text, TAG_END );

	return ( AddLayoutGadget( app, layout, id, gadget, NULL ) );
}

// --

static BOOL
AddFields( struct SDRWindow *app, Object *layout )
{
	Object *receiver;
	Object *bandwidth;
	Object *path;
	Object *presets;
	Object *row;

	receiver = NewObject( app->Classes[CLASS_CHOOSER], NULL, GA_ID, GADGET_RECEIVER, GA_TabCycle, TRUE,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, app->ReceiverLabels, CHOOSER_MaxLabels, RECEIVER_LIMIT, TAG_END );

	if ( ! AddLayoutGadget( app, layout, GADGET_RECEIVER, receiver, "Receiver" ) )
	{
		return ( FALSE );
	}

	if ( ( ! AddNumber( app, layout, GADGET_FREQUENCY, "Center frequency (Hz)", 99500000, SDR_MIN_HZ, SDR_MAX_HZ ) ) ||
		( ! AddNumber( app, layout, GADGET_RATE, "Sample rate (S/s)", SDR_SAMPLE_RATE, SDR_MIN_SAMPLE_RATE, SDR_MAX_SAMPLE_RATE ) ) ||
		( ! AddNumber( app, layout, GADGET_GAIN, "Gain (0.1 dB, -1 auto)", -1, -1, 496 ) ) ||
		( ! AddNumber( app, layout, GADGET_PPM, "Clock correction (ppm)", 0, -200, 200 ) ) ||
		( ! AddNumber( app, layout, GADGET_VOLUME, "FM playback level (dB)",
			SDR_FM_DEFAULT_DB, SDR_FM_MIN_DB, SDR_FM_MAX_DB ) ) ||
		( ! AddNumber( app, layout, GADGET_DURATION, "Seconds (0 continuous)", 10, 0, MAX_SECONDS ) ) )
	{
		return ( FALSE );
	}

	bandwidth = NewObject( app->Classes[CLASS_CHOOSER], NULL, GA_ID, GADGET_BANDWIDTH, GA_TabCycle, TRUE,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, BandwidthLabels, CHOOSER_Selected, 0, TAG_END );

	if ( ! AddLayoutGadget( app, layout, GADGET_BANDWIDTH, bandwidth, "Tuner bandwidth" ) )
	{
		return ( FALSE );
	}

	path = NewObject( app->Classes[CLASS_STRING], NULL, GA_ID, GADGET_PATH, GA_TabCycle, TRUE,
		STRINGA_TextVal, app->Path, STRINGA_MaxChars, PATH_SIZE - 1, TAG_END );

	if ( ! AddLayoutGadget( app, layout, GADGET_PATH, path, "Raw I/Q file" ) )
	{
		return ( FALSE );
	}

	row = NewObject( app->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
		LAYOUT_SpaceInner, TRUE, TAG_END );

	if ( ( ! row ) || ( ! IDoMethod( layout, LM_ADDCHILD, NULL, row, NULL ) ) )
	{
		DisposeObject( row );

		return ( FALSE );
	}

	presets = NewObject( app->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_PRESETS, GA_TabCycle, TRUE, GA_RelVerify, TRUE,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, app->PresetLabels, CHOOSER_MaxLabels, PRESET_LIMIT + 1,
		TAG_END );

	return ( ( AddLayoutGadget( app, row, GADGET_PRESETS, presets, "FM presets" ) ) &&
		( AddButton( app, row, GADGET_SAVE_PRESET, "Save station" ) ) );
}

// --

void
SDR_Status( struct SDRWindow *app, const char *text )
{
	app->StatusIndex ^= 1;

	snprintf( app->Status[app->StatusIndex], sizeof( app->Status[0] ), "%s", text );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_STATUS], app->Window, NULL,
		GA_Text, app->Status[app->StatusIndex], TAG_END );
}

// --

static BOOL
CanSelectFM( const struct SDRWindow *app )
{
	return ( ( ! app->Active ) || ( ( app->Job.Mode == SDR_MODE_LISTEN ) &&
		( ! app->StopRequested ) && ( ! app->SeekPending ) && ( ! app->RetuneFrequency ) ) );
}

// --

void
SDR_UpdateControls( struct SDRWindow *app )
{
	U32 index;
	BOOL selectFM;

	selectFM = CanSelectFM( app );

	for( index = GADGET_RECEIVER; index <= GADGET_PATH; index++ )
	{
		RefreshSetGadgetAttrs( (PTR) app->Gadgets[index], app->Window, NULL,
			GA_Disabled, app->Active || ( ( index == GADGET_RECEIVER ) && ( ! app->ReceiverCount ) ), TAG_END );
	}

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_REFRESH], app->Window, NULL, GA_Disabled, app->Active, TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_START], app->Window, NULL,
		GA_Disabled, app->Active || ( ! app->ReceiverCount ), TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_LISTEN], app->Window, NULL,
		GA_Disabled, app->Active || ( ! app->ReceiverCount ), TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_SCAN], app->Window, NULL,
		GA_Disabled, app->Active || ( ! app->ReceiverCount ), TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_NEXT], app->Window, NULL,
		GA_Disabled, ( ! app->Active ) || ( ! selectFM ), TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_PRESETS], app->Window, NULL,
		GA_Disabled, ( ! selectFM ) || ( ! app->PresetCount ), TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_SAVE_PRESET], app->Window, NULL,
		GA_Disabled, ! selectFM, TAG_END );

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_STOP], app->Window, NULL, GA_Disabled, ! app->Active, TAG_END );
}

// --

static void
RefreshReceivers( struct SDRWindow *app )
{
	struct USB2_Interface interface;
	struct USB2_Device_Desc descriptor;

	USB2_ID previous;
	ULONG selected;
	U32 index;
	U32 choice;

	selected = 0;
	choice = 0;

	GetAttr( CHOOSER_Selected, app->Gadgets[GADGET_RECEIVER], &selected );

	previous = ( selected < app->ReceiverCount ) ? app->Receivers[selected] : 0;

	for( index = 0; index < RECEIVER_LIMIT; index++ )
	{
		if ( ! SDR_FindReceiver( index, &interface, &descriptor ) )
		{
			break;
		}

		app->Receivers[index] = interface.IFC_ID;
		app->ReceiverLabels[index] = app->ReceiverText[index];

		snprintf( app->ReceiverText[index], sizeof( app->ReceiverText[index] ), "%lu. RTL2832U %04lX:%04lX",
			(unsigned long) index + 1, (unsigned long) LE_SWAP16( descriptor.VendorID ),
			(unsigned long) LE_SWAP16( descriptor.DeviceID ) );

		if ( interface.IFC_ID == previous )
		{
			choice = index;
		}
	}

	app->ReceiverCount = index;

	if ( ! index )
	{
		app->ReceiverLabels[index++] = "No receivers found";
	}

	app->ReceiverLabels[index] = NULL;

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_RECEIVER], app->Window, NULL,
		CHOOSER_LabelArray, app->ReceiverLabels, CHOOSER_Selected, choice, TAG_END );

	SDR_UpdateControls( app );

	SDR_Status( app, app->ReceiverCount ? "Ready." : "Connect an RTL2832U receiver, then refresh." );
}

// --

BOOL
SDR_OpenWindow( struct SDRWindow *app )
{
	Object *layout;
	Object *buttons;
	Object *status;
	Object *spectrum;

	layout = NewObject( app->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceOuter, TRUE, LAYOUT_SpaceInner, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( FALSE );
	}

	app->ReceiverLabels[0] = "No receivers found";

	SDR_LoadPresets( app );

	SDR_ResetSpectrum( app, 99500000, SDR_SAMPLE_RATE );

	spectrum = SDR_NewSpectrumGadget( app );

	if ( ! AddLayoutGadget( app, layout, GADGET_SPECTRUM, spectrum, NULL ) )
	{
		goto failed;
	}

	if ( ! AddFields( app, layout ) )
	{
		goto failed;
	}

	buttons = NewObject( app->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
		LAYOUT_SpaceInner, TRUE, TAG_END );

	if ( ( ! buttons ) || ( ! IDoMethod( layout, LM_ADDCHILD, NULL, buttons, NULL ) ) )
	{
		DisposeObject( buttons );

		goto failed;
	}

	if ( ( ! AddButton( app, buttons, GADGET_REFRESH, "Refresh receivers" ) ) ||
		( ! AddButton( app, buttons, GADGET_START, "Start capture" ) ) ||
		( ! AddButton( app, buttons, GADGET_LISTEN, "Listen FM" ) ) ||
		( ! AddButton( app, buttons, GADGET_SCAN, "Find FM" ) ) ||
		( ! AddButton( app, buttons, GADGET_NEXT, "Next FM" ) ) ||
		( ! AddButton( app, buttons, GADGET_STOP, "Stop" ) ) )
	{
		goto failed;
	}

	status = NewObject( app->Classes[CLASS_BUTTON], NULL, GA_ID, GADGET_STATUS, GA_ReadOnly, TRUE,
		GA_Text, "Ready", BUTTON_Transparent, TRUE, TAG_END );

	if ( ! AddLayoutGadget( app, layout, GADGET_STATUS, status, NULL ) )
	{
		goto failed;
	}

	app->Main = NewObject( app->Classes[CLASS_WINDOW], NULL,
		WA_Title, "USB2SDR", WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE,
		WA_Activate, TRUE, WA_InnerWidth, 590, WA_AutoAdjust, TRUE, WA_SizeGadget, TRUE, WA_SmartRefresh, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP, WINDOW_Position, WPOS_CENTERSCREEN,
		WINDOW_ParentGroup, layout, TAG_END );

	if ( ! app->Main )
	{
		goto failed;
	}

	app->Window = (PTR) IDoMethod( app->Main, WM_OPEN );

	if ( ! app->Window )
	{
		return ( FALSE );
	}

	RefreshReceivers( app );

	return ( TRUE );

failed:
	DisposeObject( layout );

	return ( FALSE );
}

// --

static S32
ReadNumber( struct SDRWindow *app, enum SDRGadget id )
{
	ULONG value;

	value = 0;

	GetAttr( INTEGER_Number, app->Gadgets[id], &value );

	return ( (S32) value );
}

// --

static void
StartFromWindow( struct SDRWindow *app, enum SDRMode mode )
{
	struct SDRCaptureJob *job;

	ULONG selected;
	ULONG bandwidth;
	STRPTR path;
	U32 seconds;
	U32 length;

	job = &app->Job;
	selected = 0;
	bandwidth = 0;
	path = NULL;

	GetAttr( CHOOSER_Selected, app->Gadgets[GADGET_RECEIVER], &selected );

	GetAttr( CHOOSER_Selected, app->Gadgets[GADGET_BANDWIDTH], &bandwidth );

	if ( selected >= app->ReceiverCount )
	{
		SDR_Status( app, "Select an available receiver." );

		return;
	}

	job->Tuning.Frequency = ReadNumber( app, GADGET_FREQUENCY );

	job->Tuning.SampleRate = ReadNumber( app, GADGET_RATE );

	job->Tuning.Gain = ReadNumber( app, GADGET_GAIN );

	job->Tuning.PPM = ReadNumber( app, GADGET_PPM );

	job->Tuning.Bandwidth = Bandwidths[bandwidth < sizeof( Bandwidths ) / sizeof( Bandwidths[0] ) ? bandwidth : 0];
	job->Tuning.TunerAddress = 0;

	if ( ! SDR_ValidTuning( &job->Tuning ) )
	{
		SDR_Status( app, "Check tuner settings. The sample rate must be divisible by four." );

		return;
	}

	job->Mode = mode;
	job->Target = 0;

	if ( ( mode == SDR_MODE_LISTEN ) || ( mode == SDR_MODE_SEEK ) )
	{
		if ( ( job->Tuning.Frequency < SDR_FM_MIN_HZ ) || ( job->Tuning.Frequency > SDR_FM_MAX_HZ ) )
		{
			SDR_Status( app, "Enter an FM station frequency from 87.5 to 108 MHz in Hz." );

			return;
		}

		job->VolumeDB = ReadNumber( app, GADGET_VOLUME );
	}
	else if ( mode == SDR_MODE_CAPTURE )
	{
		GetAttr( STRINGA_TextVal, app->Gadgets[GADGET_PATH], (ULONG *) &path );

		if ( ( ! path ) || ( ! *path ) )
		{
			SDR_Status( app, "Enter an output file path." );

			return;
		}

		length = strlen( path );

		if ( length >= sizeof( app->Path ) )
		{
			SDR_Status( app, "The output path is too long." );

			return;
		}

		seconds = ReadNumber( app, GADGET_DURATION );

		memmove( app->Path, path, length + 1 );

		job->Target = (U64) seconds * job->Tuning.SampleRate * 2;
	}

	job->InterfaceID = app->Receivers[selected];
	job->Path = app->Path;

	if ( ! SDR_StartCapture( job, app->Reply ) )
	{
		SDR_Status( app, "Could not start the receiver process." );

		return;
	}

	app->Active = TRUE;
	app->StopRequested = FALSE;

	if ( ( mode == SDR_MODE_CAPTURE ) || ( mode == SDR_MODE_LISTEN ) )
	{
		SDR_ResetSpectrum( app, job->Tuning.Frequency, job->Tuning.SampleRate );
	}

	SDR_UpdateControls( app );

	SDR_Status( app, ( mode == SDR_MODE_SCAN ) ? "Starting FM search..." :
		( mode == SDR_MODE_SEEK ) ? "Seeking the next FM station..." : "Opening and tuning the receiver..." );
}

// --

void
SDR_SelectFM( struct SDRWindow *app, U32 frequency )
{
	char status[96];

	RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_FREQUENCY], app->Window, NULL,
		INTEGER_Number, frequency, TAG_END );

	snprintf( status, sizeof( status ), "Selected %lu.%01lu MHz. Choose Listen FM.",
		(unsigned long) frequency / 1000000, (unsigned long) frequency % 1000000 / 100000 );

	SDR_Status( app, status );
}

// --

BOOL
SDR_ContinueFM( struct SDRWindow *app )
{
	U32 frequency;
	BOOL resume;

	if ( app->SeekPending )
	{
		app->SeekPending = FALSE;

		StartFromWindow( app, SDR_MODE_SEEK );

		return ( TRUE );
	}

	frequency = app->RetuneFrequency;
	app->RetuneFrequency = 0;
	resume = FALSE;

	if ( app->Job.Mode == SDR_MODE_SEEK )
	{
		resume = ! app->Job.FoundFrequency;
		frequency = resume ? app->Job.Tuning.Frequency : app->Job.FoundFrequency;
	}

	if ( ! frequency )
	{
		return ( FALSE );
	}

	SDR_SelectFM( app, frequency );

	StartFromWindow( app, SDR_MODE_LISTEN );

	if ( ( resume ) && ( app->Active ) )
	{
		SDR_Status( app, "No other FM station found. Resuming playback." );
	}

	return ( TRUE );
}

// --

void
SDR_RequestStop( struct SDRWindow *app )
{
	app->StopRequested = TRUE;
	app->RetuneFrequency = 0;
	app->SeekPending = FALSE;

	SDR_StopCapture( &app->Job );

	SDR_UpdateControls( app );

	SDR_Status( app, "Stopping..." );
}

// --

static void
SelectFrequency( struct SDRWindow *app, U32 frequency )
{
	if ( ! CanSelectFM( app ) )
	{
		return;
	}

	if ( ! app->Active )
	{
		SDR_SelectFM( app, frequency );
	}
	else if ( frequency != app->Job.Tuning.Frequency )
	{
		app->RetuneFrequency = frequency;

		SDR_StopCapture( &app->Job );

		SDR_UpdateControls( app );

		SDR_Status( app, "Retuning FM..." );
	}
}

// --

static void
SelectWaterfall( struct SDRWindow *app, U16 bin )
{
	struct SDRSpectrumView *view;

	U32 frequency;

	view = &app->Spectrum;

	if ( ( ! view->Count ) || ( bin >= SPECTRUM_BINS ) )
	{
		return;
	}

	frequency = SDR_SpectrumFrequency( view->Frequency, view->SampleRate, bin );

	frequency = SDR_FMChannel( frequency );

	if ( ( frequency < SDR_FM_MIN_HZ ) || ( frequency > SDR_FM_MAX_HZ ) )
	{
		return;
	}

	SelectFrequency( app, frequency );
}

// --

static void
SelectPreset( struct SDRWindow *app )
{
	ULONG selected;

	selected = 0;

	GetAttr( CHOOSER_Selected, app->Gadgets[GADGET_PRESETS], &selected );

	if ( ( selected ) && ( selected <= app->PresetCount ) )
	{
		RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_PRESETS], app->Window, NULL, CHOOSER_Selected, 0, TAG_END );

		SelectFrequency( app, app->Presets[selected - 1] );
	}
}

// --

static void
SavePreset( struct SDRWindow *app )
{
	const char *error;
	U32 frequency;

	if ( ! CanSelectFM( app ) )
	{
		return;
	}

	frequency = app->Active ? app->Job.Tuning.Frequency : (U32) ReadNumber( app, GADGET_FREQUENCY );

	error = SDR_SavePreset( app, frequency );

	if ( ! error )
	{
		RefreshSetGadgetAttrs( (PTR) app->Gadgets[GADGET_PRESETS], app->Window, NULL,
			CHOOSER_LabelArray, app->PresetLabels, CHOOSER_Selected, 0, TAG_END );

		SDR_UpdateControls( app );
	}

	SDR_Status( app, error ? error : "Station saved to FM presets." );
}

// --

void
SDR_HandleWindow( struct SDRWindow *app )
{
	U32 event;
	U16 code;

	while( ( event = IDoMethod( app->Main, WM_HANDLEINPUT, &code ) ) != WMHI_LASTMSG )
	{
		switch( event & WMHI_CLASSMASK )
		{
			case WMHI_CLOSEWINDOW:
			{
				app->Closing = TRUE;

				if ( app->Active )
				{
					SDR_RequestStop( app );
				}

				return;
			}

			case WMHI_GADGETUP:
			{
				switch( event & WMHI_GADGETMASK )
				{
					case GADGET_REFRESH:
						if ( ! app->Active )
						{
							RefreshReceivers( app );
						}
						break;
					case GADGET_START:
						if ( ! app->Active )
						{
							StartFromWindow( app, SDR_MODE_CAPTURE );
						}
						break;
					case GADGET_LISTEN:
						if ( ! app->Active )
						{
							StartFromWindow( app, SDR_MODE_LISTEN );
						}
						break;
					case GADGET_SCAN:
						if ( ! app->Active )
						{
							StartFromWindow( app, SDR_MODE_SCAN );
						}
						break;
					case GADGET_NEXT:
						if ( ( app->Active ) && ( CanSelectFM( app ) ) )
						{
							app->SeekPending = TRUE;

							SDR_StopCapture( &app->Job );

							SDR_UpdateControls( app );

							SDR_Status( app, "Seeking the next FM station..." );
						}
						break;
					case GADGET_PRESETS:
						SelectPreset( app );
						break;
					case GADGET_SAVE_PRESET:
						SavePreset( app );
						break;
					case GADGET_SPECTRUM:
						SelectWaterfall( app, code );
						break;
					case GADGET_STOP:
						if ( app->Active )
						{
							SDR_RequestStop( app );
						}
						break;
				}
				break;
			}
		}
	}
}

// --
