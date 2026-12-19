
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <classes/window.h>
#include <gadgets/button.h>
#include <gadgets/checkbox.h>
#include <gadgets/chooser.h>
#include <gadgets/layout.h>
#include <graphics/layers.h>
#include <graphics/rpattr.h>
#include <images/label.h>
#include <images/bevel.h>
#include <interfaces/usb2media.h>
#include <intuition/screens.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
#include <utility/hooks.h>
#include "MixTest.h"
#include "MixFader.h"
#include "EndpointList.h"

// --

enum MixClass
{
	MIX_CLASS_WINDOW,
	MIX_CLASS_LAYOUT,
	MIX_CLASS_CHOOSER,
	MIX_CLASS_CHECKBOX,
	MIX_CLASS_BUTTON,
	MIX_CLASS_LABEL,
	MIX_CLASS_COUNT
};

enum MixGadget
{
	MIX_GADGET_DEFAULT = 1,
	MIX_GADGET_SYSTEM,
	MIX_GADGET_MASTER,
	MIX_GADGET_MASTER_MUTE,
	MIX_GADGET_MIC,
	MIX_GADGET_MIC_MUTE,
	MIX_GADGET_OUTPUT,
	MIX_GADGET_OUTPUT_GAIN,
	MIX_GADGET_OUTPUT_MUTE,
	MIX_GADGET_LOSS,
	MIX_GADGET_PROGRAM,
	MIX_GADGET_ROUTE,
	MIX_GADGET_GAIN,
	MIX_GADGET_MUTE,
	MIX_GADGET_ACTUAL,
	MIX_GADGET_TEST,
	MIX_GADGET_RECONNECT,
	MIX_GADGET_SAVE,
	MIX_GADGET_VIEW,
	MIX_GADGET_COUNT
};

#define MIX_DEVICE_COUNT	   ( MIX_OUTPUTS + AUDIO_NATIVE_MAX_UNITS )
#define MIX_PLAYBACK_METER	   0
#define MIX_CAPTURE_METER	   1
#define MIX_DEVICE_METER	   2
#define MIX_METER_COUNT		   3
#define MIX_PREFS_INTERVAL_US  100000U
#define MIX_METER_INTERVAL_US  ( MIX_PREFS_INTERVAL_US / 2 )
#define MIX_VOLUME_BACKGROUND  0xff343638
#define MIX_FADER_WIDTH		   72
#define MIX_FADER_GAP		   2
#define MIX_VOLUME_SIDE_SPACE  2

struct MixPrefs
{
	struct MixMessage *	  Message;
	struct USB2MediaIFace *AudioControl;
	struct Library *	  Graphics;
	Class *				  Fader;
	struct IOStdReq		  AudioRequest;
	struct MixStatus	  Status;
	struct TimeRequest	  Timer;
	struct MsgPort *	  Ticks;
	struct Window *		  Window;
	struct ClassLibrary * Libraries[MIX_CLASS_COUNT];
	Class *				  Classes[MIX_CLASS_COUNT];
	Object *			  Gadgets[MIX_GADGET_COUNT];

	char					   OutputLabels[MIX_OUTPUTS][AUDIO_ENDPOINT_NAME_SIZE + 28];
	char					   ProgramLabels[MIX_STREAMS][MIX_LABEL_SIZE + 12];
	char					   DeviceLabels[AUDIO_NATIVE_MAX_UNITS][AUDIO_ENDPOINT_NAME_SIZE + 20];
	struct AudioEndpointLevel  DeviceLevels[AUDIO_NATIVE_MAX_UNITS];
	struct AudioEndpointLevel  MeterEndpoint;
	struct AudioEndpoint	   EndpointScan[AUDIO_ENDPOINT_CAPACITY];
	char					   SystemLabel[AUDIO_ENDPOINT_NAME_SIZE + 32];
	char					   ActualLabel[AUDIO_ENDPOINT_NAME_SIZE + 32];
	const char *			   DefaultLabels[MIX_OUTPUTS + 2];
	const char *			   RouteLabels[MIX_OUTPUTS + 2];
	const char *			   Programs[MIX_STREAMS + 1];
	const char *			   Devices[MIX_DEVICE_COUNT + 1];
	ULONG					   WindowMask;
	ULONG					   GadgetValues[MIX_GADGET_COUNT];
	ULONG					   GadgetDisabled[MIX_GADGET_COUNT];
	U32						   FaderPeaks[MIX_GADGET_COUNT];
	U32						   FaderMutes[MIX_GADGET_COUNT];
	U32						   MeterStamp[MIX_METER_COUNT];
	U32						   MeterPeak[MIX_METER_COUNT];
	U8						   MeterIdle[MIX_METER_COUNT];
	U32						   ProgramSlots[MIX_STREAMS];
	U32						   ProgramCount;
	U32						   Selected;
	U32						   Device;
	U32						   USBDeviceCount;
	U32						   Speaker;
	U32						   Mic;
	BOOL					   Online;
	BOOL					   Compact;
	BOOL					   SpeakerAvailable;
	BOOL					   MicAvailable;
	BOOL					   DevicesChanged;
	BOOL					   DeviceSelected;
	U32						   Pending;
	U32						   PendingValue;
	U32						   PendingStream;
	U32						   PendingTicks;
	U32						   PendingRevision;
	U32						   PendingEpoch;
	U32						   PendingGuardEpoch;
	U32						   PendingToken;
	U32						   StartTicks;
	U32						   RetryTick;
	U32						   DeviceScanTick;
};

struct IntuitionIFace * IIntuition;
struct GraphicsIFace *	IGraphics;

static const char * const MixClasses[MIX_CLASS_COUNT]
	= { "window.class",			 "gadgets/layout.gadget", "gadgets/chooser.gadget", "gadgets/checkbox.gadget",
		"gadgets/button.gadget", "images/label.image" };

static const struct TagItem FixedHeight[]	  = { { CHILD_WeightedHeight, 0 }, { TAG_END, 0 } };
static const struct TagItem FaderStripSize[] = { { CHILD_MinWidth, MIX_FADER_WIDTH },
												  { CHILD_MaxWidth, MIX_FADER_WIDTH },
												  { CHILD_WeightedWidth, 0 },
												  { TAG_END, 0 } };

// --

static Object *
Mix_AddChild ( Object * layout, Object * child, const struct TagItem * tags )
{
	if ( ! child )
	{
		return ( NULL );
	}

	if ( ! IDoMethod ( layout, LM_ADDCHILD, NULL, child, tags ) )
	{
		DisposeObject ( child );

		return ( NULL );
	}

	return ( child );
}

// --

static BOOL
Mix_Field ( struct MixPrefs * prefs, Object * layout, U32 id, Object * gadget, const char * caption )
{
	struct TagItem tags[3];
	Object *	   label;

	if ( ! gadget )
	{
		return ( FALSE );
	}

	label = NewObject ( prefs->Classes[MIX_CLASS_LABEL], NULL, LABEL_Text, caption, TAG_END );

	if ( ! label )
	{
		DisposeObject ( gadget );

		return ( FALSE );
	}

	tags[0]			   = (struct TagItem){ CHILD_Label, (Tag)label };
	tags[1]			   = (struct TagItem){ CHILD_WeightedHeight, 0 };
	tags[2]			   = (struct TagItem){ TAG_END, 0 };
	prefs->Gadgets[id] = Mix_AddChild ( layout, gadget, tags );

	if ( ! prefs->Gadgets[id] )
	{
		DisposeObject ( label );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static Object *
Mix_Chooser ( struct MixPrefs * prefs, U32 id, const char ** labels, U32 selected )
{
	return ( NewObject ( prefs->Classes[MIX_CLASS_CHOOSER], NULL, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
						 CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, labels, CHOOSER_Selected, selected, TAG_END ) );
}

// --

static Object *
Mix_FaderRow ( struct MixPrefs * prefs, Object * layout, LONG background )
{
	return ( Mix_AddChild ( layout,
							NewObject ( prefs->Classes[MIX_CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
										LAYOUT_EvenSize, TRUE, LAYOUT_ShrinkWrap, TRUE, LAYOUT_InnerSpacing, MIX_FADER_GAP,
										LAYOUT_HorizAlignment, LAYOUT_ALIGN_CENTER,
										background >= 0 ? LAYOUT_FillPen : TAG_IGNORE, background, TAG_END ),
							FixedHeight ) );
}

// --

static BOOL
Mix_Fader ( struct MixPrefs * prefs, Object * layout, U32 id, const char * title, LONG text )
{
	prefs->Gadgets[id] = Mix_AddChild (
		layout, NewObject ( prefs->Fader, NULL, GA_ID, id, GA_RelVerify, TRUE, MIXF_Title, title, MIXF_TitlePen, text, TAG_END ),
		FaderStripSize );

	return ( prefs->Gadgets[id] != NULL );
}

// --

static BOOL
Mix_BuildVolume ( struct MixPrefs * prefs, Object * layout, LONG background, LONG text )
{
	Object * channels;

	channels = Mix_FaderRow ( prefs, layout, background );

	return ( ( channels ) && ( Mix_Fader ( prefs, channels, MIX_GADGET_MASTER, "Speaker", text ) )
			 && ( Mix_Fader ( prefs, channels, MIX_GADGET_MIC, "Mic", text ) )
			 && ( Mix_AddChild ( layout,
								 NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_ID, MIX_GADGET_VIEW, GA_Text, "Mixer...",
											 GA_RelVerify, TRUE, GA_TabCycle, TRUE, TAG_END ),
								 FixedHeight ) ) );
}

// --

static BOOL
Mix_BuildPrefs ( struct MixPrefs * prefs, Object * layout, LONG text )
{
	const struct MixStreamStatus * stream;
	Object *					   buttons;
	Object *					   channels;

	stream = &prefs->Status.Streams[prefs->ProgramCount ? prefs->Selected : 0];

	if ( ( ! Mix_Field ( prefs, layout, MIX_GADGET_DEFAULT,
						 Mix_Chooser ( prefs, MIX_GADGET_DEFAULT, prefs->DefaultLabels, prefs->Status.Default ),
						 "Default output" ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_SYSTEM,
							NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_Text, prefs->SystemLabel, GA_ReadOnly, TRUE,
										BUTTON_Transparent, TRUE, BUTTON_BevelStyle, BVS_NONE, TAG_END ),
							"Current system output" ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_LOSS,
							NewObject ( prefs->Classes[MIX_CLASS_CHECKBOX], NULL, GA_ID, MIX_GADGET_LOSS, GA_Text,
										"Pause if automatic output disconnects", GA_RelVerify, TRUE, GA_TabCycle, TRUE,
										CHECKBOX_Checked, prefs->Status.PauseOnLoss, TAG_END ),
							"" ) ) )
	{
		return ( FALSE );
	}

	channels = Mix_FaderRow ( prefs, layout, -1 );

	if ( ( ! channels ) || ( ! Mix_Fader ( prefs, channels, MIX_GADGET_MASTER, "Speaker", text ) )
		 || ( ! Mix_Fader ( prefs, channels, MIX_GADGET_MIC, "Mic", text ) )
		 || ( ! Mix_Fader ( prefs, channels, MIX_GADGET_OUTPUT_GAIN, "Device", text ) )
		 || ( ! Mix_Fader ( prefs, channels, MIX_GADGET_GAIN, "Program", text ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_OUTPUT,
							Mix_Chooser ( prefs, MIX_GADGET_OUTPUT, prefs->Devices, prefs->Device ), "Device fader" ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_PROGRAM, Mix_Chooser ( prefs, MIX_GADGET_PROGRAM, prefs->Programs, 0 ),
							"Program fader" ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_ROUTE,
							Mix_Chooser ( prefs, MIX_GADGET_ROUTE, prefs->RouteLabels, stream->Selected ), "Program output" ) )
		 || ( ! Mix_Field ( prefs, layout, MIX_GADGET_ACTUAL,
							NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_Text, prefs->ActualLabel, GA_ReadOnly, TRUE,
										BUTTON_Transparent, TRUE, BUTTON_BevelStyle, BVS_NONE, TAG_END ),
							"Current program output" ) ) )
	{
		return ( FALSE );
	}

	buttons = Mix_AddChild ( layout,
							 NewObject ( prefs->Classes[MIX_CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
										 LAYOUT_SpaceInner, TRUE, TAG_END ),
							 FixedHeight );

	if ( ( ! buttons )
		 || ( ! Mix_AddChild ( buttons,
							   NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_ID, MIX_GADGET_TEST, GA_Text, "Test sound",
										   GA_RelVerify, TRUE, TAG_END ),
							   NULL ) ) )
	{
		return ( FALSE );
	}

	prefs->Gadgets[MIX_GADGET_RECONNECT]
		= Mix_AddChild ( buttons,
						 NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_ID, MIX_GADGET_RECONNECT, GA_Text,
									 "Reconnect output", GA_RelVerify, TRUE, GA_Disabled, TRUE, TAG_END ),
						 NULL );

	prefs->Gadgets[MIX_GADGET_SAVE] = Mix_AddChild ( buttons,
													 NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_ID, MIX_GADGET_SAVE,
																 GA_Text, "Save settings", GA_RelVerify, TRUE, TAG_END ),
													 NULL );

	return ( ( prefs->Gadgets[MIX_GADGET_RECONNECT] )
			 && ( prefs->Gadgets[MIX_GADGET_SAVE] )
			 && ( Mix_AddChild ( buttons,
								 NewObject ( prefs->Classes[MIX_CLASS_BUTTON], NULL, GA_ID, MIX_GADGET_VIEW, GA_Text,
											 "Volume...", GA_RelVerify, TRUE, GA_TabCycle, TRUE, TAG_END ),
								 NULL ) ) );
}

// --

static const char *
Mix_OutputLabelState ( const struct MixOutputStatus * output )
{
	switch ( output->State )
	{
		case MIX_CLOSED:
			return ( output->Error == IOERR_UNITBUSY ? "in use" : "unavailable" );
		case MIX_OPENING:
		case MIX_STARTING:
			return ( "checking" );
		case MIX_RETIRING:
			return ( "stopping" );
		case MIX_CLOSING:
			return ( "releasing" );
		case MIX_OPEN_TIMED_OUT:
			return ( "open timed out" );
		default:
			return ( NULL );
	}
}

// --

static void
Mix_ScanDevices ( struct MixPrefs *prefs )
{
	struct AudioEndpointLevel selected;
	struct AudioEndpointLevel *control;
	struct AudioEndpoint *endpoint;

	char label[sizeof( prefs->DeviceLabels[0] )];
	U32 count;
	U32 index;
	U32 found;
	U32 previous;
	U32 firstOutput;
	BOOL complete;

	if ( ! prefs->AudioRequest.io_Device )
	{
		return;
	}

	if ( ( Audio_TestQueryEndpoints( &prefs->AudioRequest, prefs->EndpointScan, AUDIO_ENDPOINT_CAPACITY, &count, &complete ) ) ||
		( ! complete ) )
	{
		return;
	}

	previous = prefs->Device;
	selected = (struct AudioEndpointLevel) { 0 };

	if ( ( previous >= MIX_OUTPUTS ) && ( previous < MIX_OUTPUTS + prefs->USBDeviceCount ) )
	{
		selected = prefs->DeviceLevels[previous - MIX_OUTPUTS];
	}

	found = 0;
	firstOutput = AUDIO_NATIVE_MAX_UNITS;

	for ( index = 0; index < count; index++ )
	{
		endpoint = &prefs->EndpointScan[index];

		if ( ( endpoint->Transport != AUDIO_TRANSPORT_USB ) || ( ! endpoint->ID[0] ) ||
			( ! ( endpoint->Flags & AUDIO_ENDPOINT_INTEGER_PCM ) ) )
		{
			continue;
		}

		control = &prefs->DeviceLevels[found];

		if ( ( firstOutput == AUDIO_NATIVE_MAX_UNITS ) && ( endpoint->Direction == AUDIO_ENDPOINT_OUTPUT ) )
		{
			firstOutput = found;
		}

		snprintf( label, sizeof( label ), "USB %lu %s: %.40s", (unsigned long) endpoint->LegacyUnit,
			( endpoint->Direction == AUDIO_ENDPOINT_INPUT ) ? "Mic" : "Speaker", endpoint->Name );

		if ( ( strcmp( label, prefs->DeviceLabels[found] ) ) || ( strcmp( control->ID, endpoint->ID ) ) ||
			( control->Direction != endpoint->Direction ) )
		{
			strcpy( prefs->DeviceLabels[found], label );

			memcpy( control->ID, endpoint->ID, sizeof( control->ID ) );

			control->Direction = endpoint->Direction;
			prefs->DevicesChanged = TRUE;
		}

		if ( ( selected.Direction == control->Direction ) && ( ! strcmp( selected.ID, control->ID ) ) )
		{
			prefs->Device = MIX_OUTPUTS + found;
			selected.Direction = 0;
		}

		prefs->Devices[MIX_OUTPUTS + found] = prefs->DeviceLabels[found];
		found++;
	}

	prefs->DevicesChanged |= found != prefs->USBDeviceCount;

	if ( ( selected.Direction ) || ( ( ! prefs->USBDeviceCount ) && ( ! prefs->DeviceSelected ) && ( found ) ) )
	{
		prefs->Device = found ? MIX_OUTPUTS + ( firstOutput < found ? firstOutput : 0 ) : 0;
	}

	if ( prefs->Device >= MIX_OUTPUTS + found )
	{
		prefs->Device = 0;
	}

	prefs->USBDeviceCount = found;
	prefs->Devices[MIX_OUTPUTS + found] = NULL;
}

// --

static BOOL
Mix_DeviceLevel ( struct MixPrefs *prefs, struct AudioEndpointLevel *control, U32 command )
{
	struct IOStdReq *io;

	io = &prefs->AudioRequest;
	io->io_Command = command;
	io->io_Data = control;
	io->io_Length = sizeof( *control );
	io->io_Offset = 0;

	return ( ( ! DoIO( (PTR) io ) ) && ( io->io_Actual == sizeof( *control ) ) );
}

// --

static void
Mix_Choices ( struct MixPrefs * prefs )
{
	const struct MixOutputStatus * output;
	const struct MixStreamStatus * stream;

	const char * state;
	char		 label[sizeof ( prefs->OutputLabels[0] )];
	BOOL		 outputsChanged;
	BOOL		 programsChanged;
	U32			 index;
	U32			 count;
	U32			 selection;

	outputsChanged			= FALSE;
	programsChanged			= FALSE;
	count					= 0;
	selection				= MIX_ANY_STREAM;
	prefs->DefaultLabels[0] = "Automatic";
	prefs->RouteLabels[0]	= "System output";

	for ( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = Mix_StatusOutput ( &prefs->Status, index );

		state = Mix_OutputLabelState ( output );

		if ( ( output->Name[0] ) && ( state ) )
		{
			snprintf ( label, sizeof ( label ), "%c: %s (%s)", 'A' + index, output->Name, state );
		}
		else if ( output->Name[0] )
		{
			snprintf ( label, sizeof ( label ), "%c: %s", 'A' + index, output->Name );
		}
		else
		{
			if ( ! output->ID[0] )
			{
				state = "unset";
			}

			snprintf ( label, sizeof ( label ), "Output %c (%s)", 'A' + index, state ? state : "available" );
		}

		if ( strcmp ( label, prefs->OutputLabels[index] ) )
		{
			strcpy ( prefs->OutputLabels[index], label );

			outputsChanged = TRUE;
		}

		prefs->DefaultLabels[index + 1] = prefs->OutputLabels[index];
		prefs->RouteLabels[index + 1]	= prefs->OutputLabels[index];
		prefs->Devices[index]			= prefs->OutputLabels[index];
	}

	for ( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = &prefs->Status.Streams[index];

		if ( ! stream->Rate )
		{
			continue;
		}

		snprintf ( label, sizeof ( label ), "%lu: %s", (unsigned long)index + 1, stream->Name );

		if ( ( prefs->ProgramSlots[count] != index ) || ( strcmp ( label, prefs->ProgramLabels[count] ) ) )
		{
			prefs->ProgramSlots[count] = index;

			strcpy ( prefs->ProgramLabels[count], label );

			programsChanged = TRUE;
		}

		if ( prefs->Selected == index )
		{
			selection = count;
		}

		prefs->Programs[count] = prefs->ProgramLabels[count];
		count++;
	}

	programsChanged |= count != prefs->ProgramCount;
	prefs->ProgramCount = count;

	if ( count )
	{
		selection			   = ( selection == MIX_ANY_STREAM ) ? 0 : selection;
		prefs->Selected		   = prefs->ProgramSlots[selection];
		prefs->Programs[count] = NULL;
	}
	else
	{
		selection		   = 0;
		prefs->Selected	   = MIX_ANY_STREAM;
		prefs->Programs[0] = "No programs playing";
		prefs->Programs[1] = NULL;
	}

	if ( prefs->Window )
	{
		if ( outputsChanged )
		{
			RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_DEFAULT], prefs->Window, NULL, CHOOSER_LabelArray,
									prefs->DefaultLabels, TAG_END );

			RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_ROUTE], prefs->Window, NULL, CHOOSER_LabelArray,
									prefs->RouteLabels, TAG_END );

		}

		if ( ( outputsChanged ) || ( prefs->DevicesChanged ) )
		{
			RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_OUTPUT], prefs->Window, NULL, CHOOSER_LabelArray,
									prefs->Devices, CHOOSER_Selected, prefs->Device, TAG_END );

			prefs->DevicesChanged = FALSE;
		}

		if ( programsChanged )
		{
			RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_PROGRAM], prefs->Window, NULL, CHOOSER_LabelArray,
									prefs->Programs, CHOOSER_Selected, selection, TAG_END );
		}
	}
}

// --

static void
Mix_SetGadget ( struct MixPrefs * prefs, U32 id, ULONG attr, ULONG value )
{
	ULONG * displayed;

	// A gadget may already reflect a user's gesture before it sends its event.
	displayed = ( attr == GA_Disabled ) ? &prefs->GadgetDisabled[id] : &prefs->GadgetValues[id];

	if ( *displayed != value )
	{
		RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[id], prefs->Window, NULL, attr, value, TAG_END );

		*displayed = value;
	}
}

// --

static U32
Mix_ReconnectRoute ( const struct MixPrefs * prefs )
{
	const struct MixOutputStatus * output;

	U32 route;

	route = ( prefs->Selected < MIX_STREAMS ) ? prefs->Status.Streams[prefs->Selected].Selected : MIX_FOLLOW;

	if ( ! route )
	{
		route = prefs->Status.Default ? prefs->Status.Default : prefs->Status.PausedDefault;
	}

	if ( route )
	{
		output = Mix_StatusOutput ( &prefs->Status, route - 1 );

		if ( ( output->ID[0] ) && ( output->State == MIX_CLOSED ) )
		{
			return ( route );
		}
	}

	return ( 0 );
}

// --

static void
Mix_SetFader ( struct MixPrefs * prefs, U32 id, U32 level, BOOL disabled, U32 peak )
{
	U32 mute;

	mute = ! ! ( level & USB2_AHI_PLAYBACK_MUTED );
	level &= ~USB2_AHI_PLAYBACK_MUTED;

	if ( ( prefs->GadgetValues[id] != level ) || ( prefs->GadgetDisabled[id] != (ULONG)disabled )
		 || ( prefs->FaderMutes[id] != mute ) || ( prefs->FaderPeaks[id] != peak ) )
	{
		prefs->GadgetValues[id]	  = level;
		prefs->GadgetDisabled[id] = disabled;
		prefs->FaderMutes[id]	  = mute;
		prefs->FaderPeaks[id]	  = peak;

		SetGadgetAttrs ( (PTR)prefs->Gadgets[id], prefs->Window, NULL, MIXF_Level, level, MIXF_Muted, mute, MIXF_Peak, peak,
						 GA_Disabled, disabled, TAG_END );

		RefreshGList ( (PTR)prefs->Gadgets[id], prefs->Window, NULL, 1 );
	}
}

// --

static void
Mix_SetFaderPeak ( struct MixPrefs *prefs, U32 gadget, U32 peak )
{
	if ( prefs->FaderPeaks[gadget] != peak )
	{
		prefs->FaderPeaks[gadget] = peak;

		SetGadgetAttrs( (PTR) prefs->Gadgets[gadget], prefs->Window, NULL, MIXF_Peak, peak, TAG_END );

		RefreshGList( (PTR) prefs->Gadgets[gadget], prefs->Window, NULL, 1 );
	}
}

// --

static void
Mix_MeterSample ( struct MixPrefs *prefs, U32 slot, U32 sample )
{
	if ( ( sample >> 16 ) != ( prefs->MeterStamp[slot] >> 16 ) )
	{
		prefs->MeterStamp[slot] = sample;
		prefs->MeterPeak[slot] = sample & 0xffffU;
		prefs->MeterIdle[slot] = ( slot == MIX_CAPTURE_METER ) ? 3 : 6;
	}
	else if ( prefs->MeterIdle[slot] )
	{
		prefs->MeterIdle[slot]--;
	}
	else
	{
		prefs->MeterPeak[slot] = 0;
	}
}

// --

static U32
Mix_ReadMeter ( struct MixPrefs *prefs, U32 slot )
{
	struct USB2_AudioPeakWindow window;

	U32 sample;
	U32 tag;

	if ( ( slot == MIX_PLAYBACK_METER ) && ( prefs->AudioControl ) )
	{
		window.Previous = prefs->MeterStamp[slot];
		window.Peak = 0;

		if ( prefs->AudioControl->GetAudioAttr( 0, USB2Tag_Attr_AudioPlaybackPeakWindow, &window, sizeof( window ) ) == sizeof( window ) )
		{
			Mix_MeterSample( prefs, slot, window.Peak );

			return ( prefs->MeterPeak[slot] );
		}
	}

	tag = ( slot == MIX_PLAYBACK_METER ) ? USB2Tag_Attr_AudioPlaybackPeak : USB2Tag_Attr_AudioCapturePeak;

	if ( ( prefs->AudioControl ) &&
		( prefs->AudioControl->GetAudioAttr( 0, tag, &sample, sizeof( sample ) ) == sizeof( sample ) ) )
	{
		Mix_MeterSample( prefs, slot, sample );

		return ( prefs->MeterPeak[slot] );
	}

	return ( MIXF_PEAK_UNAVAILABLE );
}

// --

static void
Mix_RefreshDevice ( struct MixPrefs *prefs, BOOL meterOnly )
{
	const struct MixOutputStatus *output;
	const struct AudioEndpointLevel *control;
	struct AudioEndpointLevel *meter;

	const char *endpoint;
	U32 direction;
	U32 gadget;
	U32 level;
	U32 peak;
	BOOL device;
	BOOL query;

	gadget = MIX_GADGET_OUTPUT_GAIN;
	meter = &prefs->MeterEndpoint;
	peak = MIXF_PEAK_UNAVAILABLE;

	if ( prefs->Device < MIX_OUTPUTS )
	{
		output = Mix_StatusOutput( &prefs->Status, prefs->Device );

		device = ( prefs->Online ) && ( prefs->Status.ControlsVersion == 1 ) && ( output->ID[0] );
		level = device ? ( 100U - ( prefs->Status.OutputLevel[prefs->Device] & ~USB2_AHI_PLAYBACK_MUTED ) )
			| ( prefs->Status.OutputLevel[prefs->Device] & USB2_AHI_PLAYBACK_MUTED ) : 100;
		query = ( output->Transport == AUDIO_TRANSPORT_USB ) && ( output->ID[0] );
		endpoint = output->ID;
		direction = AUDIO_ENDPOINT_OUTPUT;

		if ( prefs->Status.MeterVersion == 1 )
		{
			peak = prefs->Status.OutputPeak[prefs->Device];
		}
	}
	else
	{
		control = &prefs->DeviceLevels[prefs->Device - MIX_OUTPUTS];
		endpoint = control->ID;
		direction = control->Direction;
		device = FALSE;
		level = AUDIO_ENDPOINT_LEVEL_FULL;
		query = TRUE;
	}

	if ( ( meter->Direction != direction ) || ( strcmp( meter->ID, endpoint ) ) )
	{
		memcpy( meter->ID, endpoint, sizeof( meter->ID ) );

		meter->Direction = direction;
		prefs->MeterStamp[MIX_DEVICE_METER] = 0;
		prefs->MeterIdle[MIX_DEVICE_METER] = 0;
	}

	if ( ( query ) && ( prefs->AudioRequest.io_Device ) )
	{
		meter->Change = AUDIO_ENDPOINT_LEVEL_READ_WINDOW;
		meter->Peak = prefs->MeterStamp[MIX_DEVICE_METER];

		if ( Mix_DeviceLevel( prefs, meter, AUDIO_CMD_GET_ENDPOINT_LEVEL ) )
		{
			Mix_MeterSample( prefs, MIX_DEVICE_METER, meter->Peak );

			peak = prefs->MeterPeak[MIX_DEVICE_METER];

			if ( prefs->Device >= MIX_OUTPUTS )
			{
				level = meter->Level;
				device = TRUE;
			}
		}
	}

	if ( ! meterOnly )
	{
		Mix_SetFader( prefs, gadget, level, ! device, peak );
	}
	else
	{
		Mix_SetFaderPeak( prefs, gadget, peak );
	}
}

// --

static BOOL
Mix_FaderActive ( struct MixPrefs * prefs )
{
	static const U32 ids[] = { MIX_GADGET_MASTER, MIX_GADGET_MIC, MIX_GADGET_OUTPUT_GAIN, MIX_GADGET_GAIN };

	ULONG active;
	U32	  index;

	for ( index = 0; index < sizeof ( ids ) / sizeof ( ids[0] ); index++ )
	{
		if ( ( prefs->Gadgets[ids[index]] ) && ( GetAttr ( MIXF_Active, prefs->Gadgets[ids[index]], &active ) ) && ( active ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
Mix_Refresh ( struct MixPrefs * prefs )
{
	const struct MixStreamStatus * stream;
	const char *				   label;

	U32	 level;
	U32	 peak;
	BOOL speaker;

	prefs->SpeakerAvailable
		= ( prefs->AudioControl )
		  && ( prefs->AudioControl->GetAudioAttr ( 0, USB2Tag_Attr_AHIUnitControl, &prefs->Speaker, sizeof ( U32 ) ) == sizeof ( U32 ) );
	prefs->MicAvailable
		= ( prefs->AudioControl )
		  && ( prefs->AudioControl->GetAudioAttr ( 1, USB2Tag_Attr_AHIUnitControl, &prefs->Mic, sizeof ( U32 ) ) == sizeof ( U32 ) );
	speaker = ( prefs->SpeakerAvailable ) || ( prefs->Online );
	level	= prefs->SpeakerAvailable ? prefs->Speaker
									  : prefs->Status.Master | ( prefs->Status.MasterMuted ? USB2_AHI_PLAYBACK_MUTED : 0 );

	peak = Mix_ReadMeter( prefs, MIX_PLAYBACK_METER );

	Mix_SetFader( prefs, MIX_GADGET_MASTER, level, ! speaker, peak );

	peak = Mix_ReadMeter( prefs, MIX_CAPTURE_METER );

	Mix_SetFader( prefs, MIX_GADGET_MIC, prefs->Mic, ! prefs->MicAvailable, peak );

	if ( prefs->Compact )
	{
		return;
	}

	Mix_Choices ( prefs );

	stream = ( prefs->Selected < MIX_STREAMS ) ? &prefs->Status.Streams[prefs->Selected] : NULL;

	Mix_RefreshDevice( prefs, FALSE );

	Mix_SetGadget ( prefs, MIX_GADGET_OUTPUT, GA_Disabled, ( ! prefs->Online ) && ( ! prefs->USBDeviceCount ) );

	Mix_SetGadget ( prefs, MIX_GADGET_DEFAULT, GA_Disabled, ! prefs->Online );
	Mix_SetGadget ( prefs, MIX_GADGET_LOSS, GA_Disabled, ! prefs->Online );
	Mix_SetGadget ( prefs, MIX_GADGET_TEST, GA_Disabled, ! prefs->Online );

	Mix_SetGadget ( prefs, MIX_GADGET_LOSS, CHECKBOX_Checked, prefs->Status.PauseOnLoss );

	Mix_SetGadget ( prefs, MIX_GADGET_PROGRAM, GA_Disabled, ! stream );

	Mix_SetGadget ( prefs, MIX_GADGET_ROUTE, GA_Disabled, ! stream );

	level = stream ? stream->Gain | ( stream->Muted ? USB2_AHI_PLAYBACK_MUTED : 0 ) : 100;
	peak  = ( ( stream ) && ( prefs->Status.MeterVersion == 1 ) ) ? prefs->Status.ProgramPeak[prefs->Selected]
																  : MIXF_PEAK_UNAVAILABLE;

	Mix_SetFader ( prefs, MIX_GADGET_GAIN, level, ! stream, peak );

	Mix_SetGadget ( prefs, MIX_GADGET_RECONNECT, GA_Disabled, ! Mix_ReconnectRoute ( prefs ) );

	Mix_SetGadget ( prefs, MIX_GADGET_SAVE, GA_Disabled, ( ! speaker ) && ( ! prefs->MicAvailable ) );

	if ( prefs->Pending != MIX_DEFAULT )
	{
		Mix_SetGadget ( prefs, MIX_GADGET_DEFAULT, CHOOSER_Selected, prefs->Status.Default );
	}

	if ( ( prefs->Pending != MIX_ROUTE ) || ( prefs->PendingStream != prefs->Selected ) )
	{
		Mix_SetGadget ( prefs, MIX_GADGET_ROUTE, CHOOSER_Selected, stream ? stream->Selected : MIX_FOLLOW );
	}

	label = ( ! prefs->Online )			  ? ( prefs->StartTicks ? "Starting mixer" : "Mixer is stopped" )
			: prefs->Status.ActiveDefault ? prefs->DefaultLabels[prefs->Status.ActiveDefault]
										  : "Waiting for output";

	if ( strcmp ( label, prefs->SystemLabel ) )
	{
		strcpy ( prefs->SystemLabel, label );

		RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_SYSTEM], prefs->Window, NULL, GA_Text, prefs->SystemLabel,
								TAG_END );
	}

	label = "Idle";

	if ( stream )
	{
		label = stream->Active ? prefs->RouteLabels[stream->Active] : "Waiting for output";
	}

	if ( strcmp ( label, prefs->ActualLabel ) )
	{
		strcpy ( prefs->ActualLabel, label );

		RefreshSetGadgetAttrs ( (PTR)prefs->Gadgets[MIX_GADGET_ACTUAL], prefs->Window, NULL, GA_Text, prefs->ActualLabel,
								TAG_END );
	}
}

// --

static BOOL
Mix_QueryPrefs ( struct MixPrefs * prefs )
{
	prefs->Message->Operation = MIX_STATUS_ALL;

	if ( ( ! Mix_StatusExchange ( prefs->Message ) ) || ( prefs->Message->Result != MIX_OK ) )
	{
		prefs->Online  = FALSE;
		prefs->Pending = 0;

		memset ( &prefs->Status, 0, sizeof ( prefs->Status ) );

		return ( FALSE );
	}

	prefs->Online	  = TRUE;
	prefs->StartTicks = 0;
	prefs->Status	  = prefs->Message->Data.Status;

	return ( TRUE );
}

// --

static void
Mix_ApplyPrefs ( struct MixPrefs * prefs, U32 operation, U32 slot, U32 value )
{
	struct MixMessage * message;
	const char *		title;

	BOOL tracks;

	tracks				= ( operation == MIX_DEFAULT ) || ( operation == MIX_ROUTE ) || ( operation == MIX_TEST_SOUND );
	message				= prefs->Message;
	message->Operation	= operation;
	message->Stream		= slot;
	message->Value		= value;
	message->Revision	= ( tracks && prefs->Pending ) ? prefs->PendingRevision : 0;
	message->Epoch		= ( tracks && prefs->Pending ) ? prefs->PendingEpoch : 0;
	message->GuardEpoch = 0;
	message->Token		= 0;
	title				= "USB2Mixer";

	if ( ( operation == MIX_ROUTE ) || ( operation == MIX_GAIN ) || ( operation == MIX_MUTE ) )
	{
		if ( slot >= MIX_STREAMS )
		{
			return;
		}

		if ( ( operation == MIX_ROUTE ) && ( prefs->Pending ) )
		{
			message->GuardEpoch = prefs->PendingGuardEpoch;
			message->Token		= prefs->PendingToken;
		}
		else
		{
			message->GuardEpoch = prefs->Status.Epoch;
			message->Token		= prefs->Status.Streams[slot].Token;
		}
	}

	if ( ( operation == MIX_OUTPUT_GAIN ) || ( operation == MIX_OUTPUT_MUTE ) )
	{
		message->Stream		= prefs->Device;
		message->GuardEpoch = prefs->Status.Epoch;

		memcpy ( message->Data.ID, Mix_StatusOutput ( &prefs->Status, prefs->Device )->ID, sizeof ( message->Data.ID ) );
	}

	if ( ! Mix_Send ( message ) )
	{
		title		   = "USB2Mixer - Server stopped";
		prefs->Pending = 0;
	}
	else if ( ( tracks ) && ( message->Result == MIX_RETRY ) && ( prefs->PendingTicks < 10 ) )
	{
		title					 = "USB2Mixer - Checking output";
		prefs->Pending			 = operation;
		prefs->PendingStream	 = slot;
		prefs->PendingValue		 = value;
		prefs->PendingRevision	 = message->Revision;
		prefs->PendingEpoch		 = message->Epoch;
		prefs->PendingGuardEpoch = message->GuardEpoch;
		prefs->PendingToken		 = message->Token;
		prefs->PendingTicks++;
	}
	else
	{
		if ( tracks )
		{
			prefs->Pending = 0;
		}

		if ( message->Result != MIX_OK )
		{
			title = ( message->Result == MIX_RETRY ) ? "Output did not become ready" : Mix_ErrorText ( message->Result );
		}
		else if ( prefs->Pending )
		{
			title = "USB2Mixer - Checking output";
		}
	}

	SetWindowTitles ( prefs->Window, title, (CONST_STRPTR)-1 );
}

// --

static BOOL
Mix_SetAHILevel ( struct MixPrefs * prefs, U32 unit, U32 gadget, U32 value, BOOL save )
{
	struct USB2_AHIPlaybackControl control;

	U32 current;

	if ( ( ! prefs->AudioControl )
		 || ( prefs->AudioControl->GetAudioAttr ( unit, USB2Tag_Attr_AHIUnitControl, &current, sizeof ( current ) )
			  != sizeof ( current ) ) )
	{
		return ( FALSE );
	}

	control.Expected = current;
	control.Level	 = current;
	control.Save	 = save;

	switch ( gadget )
	{
		case MIX_GADGET_MASTER:
		case MIX_GADGET_MIC:
		case MIX_GADGET_OUTPUT_GAIN:
			control.Level = ( current & USB2_AHI_PLAYBACK_MUTED ) | value;
			break;

		case MIX_GADGET_MASTER_MUTE:
		case MIX_GADGET_MIC_MUTE:
		case MIX_GADGET_OUTPUT_MUTE:
			control.Level = ( current & ~USB2_AHI_PLAYBACK_MUTED ) | ( value ? USB2_AHI_PLAYBACK_MUTED : 0 );
			break;
	}

	return ( prefs->AudioControl->SetAudioAttr ( unit, USB2Tag_Attr_AHIUnitControl, &control, sizeof ( control ) )
			 == sizeof ( control ) );
}

// --

static void
Mix_PrefsEvent ( struct MixPrefs * prefs, U32 choice, U16 code )
{
	struct AudioEndpointLevel *control;

	ULONG value;
	ULONG attr;
	U32	  operation;
	U32	  source;
	U32	  unit;
	BOOL  saved;

	operation = 0;
	attr	  = 0;
	value	  = 0;

	source = choice;

	if ( code == MIXF_MUTE_CHANGED )
	{
		switch ( choice )
		{
			case MIX_GADGET_MASTER:
				choice = MIX_GADGET_MASTER_MUTE;
				break;
			case MIX_GADGET_MIC:
				choice = MIX_GADGET_MIC_MUTE;
				break;
			case MIX_GADGET_OUTPUT_GAIN:
				choice = MIX_GADGET_OUTPUT_MUTE;
				break;
			case MIX_GADGET_GAIN:
				choice = MIX_GADGET_MUTE;
				break;
		}
	}

	switch ( choice )
	{
		case MIX_GADGET_DEFAULT:
			operation = MIX_DEFAULT;
			attr	  = CHOOSER_Selected;
			break;
		case MIX_GADGET_MASTER:
			operation = MIX_MASTER;
			attr	  = MIXF_Level;
			break;
		case MIX_GADGET_MASTER_MUTE:
			operation = MIX_MASTER_MUTE;
			attr	  = MIXF_Muted;
			break;
		case MIX_GADGET_MIC:
			attr = MIXF_Level;
			break;
		case MIX_GADGET_MIC_MUTE:
			attr = MIXF_Muted;
			break;
		case MIX_GADGET_OUTPUT_GAIN:
			operation = MIX_OUTPUT_GAIN;
			attr	  = MIXF_Level;
			break;
		case MIX_GADGET_OUTPUT_MUTE:
			operation = MIX_OUTPUT_MUTE;
			attr	  = MIXF_Muted;
			break;
		case MIX_GADGET_OUTPUT:
		{
			if ( ( GetAttr ( CHOOSER_Selected, prefs->Gadgets[source], &value ) ) && ( value < MIX_OUTPUTS + prefs->USBDeviceCount ) )
			{
				prefs->Device = value;
				prefs->DeviceSelected = TRUE;
				prefs->MeterStamp[MIX_DEVICE_METER] = 0;
				prefs->MeterPeak[MIX_DEVICE_METER] = 0;
				prefs->MeterIdle[MIX_DEVICE_METER] = 0;
			}

			break;
		}
		case MIX_GADGET_LOSS:
			operation = MIX_LOSS_POLICY;
			attr	  = CHECKBOX_Checked;
			break;
		case MIX_GADGET_ROUTE:
			operation = MIX_ROUTE;
			attr	  = CHOOSER_Selected;
			break;
		case MIX_GADGET_GAIN:
			operation = MIX_GAIN;
			attr	  = MIXF_Level;
			break;
		case MIX_GADGET_MUTE:
			operation = MIX_MUTE;
			attr	  = MIXF_Muted;
			break;
		case MIX_GADGET_TEST:
			operation = MIX_TEST_SOUND;
			break;
		case MIX_GADGET_RECONNECT:
		{
			value = Mix_ReconnectRoute ( prefs );

			if ( value )
			{
				operation = MIX_REOPEN;
			}

			break;
		}

		case MIX_GADGET_PROGRAM:
		{
			if ( ( GetAttr ( CHOOSER_Selected, prefs->Gadgets[source], &value ) ) && ( value < prefs->ProgramCount ) )
			{
				prefs->Selected = prefs->ProgramSlots[value];
			}

			break;
		}

		case MIX_GADGET_SAVE:
		{
			if ( prefs->Pending == MIX_DEFAULT )
			{
				break;
			}

			saved = TRUE;

			if ( prefs->SpeakerAvailable )
			{
				saved = Mix_SetAHILevel ( prefs, 0, choice, 0, TRUE );
			}

			if ( prefs->MicAvailable )
			{
				saved = Mix_SetAHILevel ( prefs, 1, choice, 0, TRUE ) && saved;
			}

			if ( Mix_QueryPrefs ( prefs ) )
			{
				saved = Mix_SaveConfig ( &prefs->Status ) && saved;
			}

			if ( saved )
			{
				SetWindowTitles ( prefs->Window, "USB2Mixer - Settings saved", (CONST_STRPTR)-1 );
			}
			else
			{
				SetWindowTitles ( prefs->Window, "USB2Mixer - Could not save settings", (CONST_STRPTR)-1 );
			}

			break;
		}
	}

	unit = USB2_AHI_UNIT_COUNT;

	if ( ( prefs->SpeakerAvailable ) && ( ( choice == MIX_GADGET_MASTER ) || ( choice == MIX_GADGET_MASTER_MUTE ) ) )
	{
		unit = 0;
	}
	else if ( ( choice == MIX_GADGET_MIC ) || ( choice == MIX_GADGET_MIC_MUTE ) )
	{
		unit = 1;
	}

	if ( unit < USB2_AHI_UNIT_COUNT )
	{
		if ( GetAttr ( attr, prefs->Gadgets[source], &value ) )
		{
			prefs->GadgetValues[source] = ~0UL;

			if ( ! Mix_SetAHILevel ( prefs, unit, choice, value, FALSE ) )
			{
				DisplayBeep ( prefs->Window->WScreen );
			}
		}
	}
	else if ( ( prefs->Device >= MIX_OUTPUTS ) &&
		( ( choice == MIX_GADGET_OUTPUT_GAIN ) || ( choice == MIX_GADGET_OUTPUT_MUTE ) ) )
	{
		if ( GetAttr( attr, prefs->Gadgets[source], &value ) )
		{
			control = &prefs->DeviceLevels[prefs->Device - MIX_OUTPUTS];
			control->Change = ( choice == MIX_GADGET_OUTPUT_GAIN ) ?
				AUDIO_ENDPOINT_LEVEL_CHANGE_VOLUME : AUDIO_ENDPOINT_LEVEL_CHANGE_MUTE;
			control->Level = ( choice == MIX_GADGET_OUTPUT_GAIN ) ?
				value : ( value ? AUDIO_ENDPOINT_LEVEL_MUTED : 0 );
			prefs->GadgetValues[source] = ~0UL;

			if ( ! Mix_DeviceLevel( prefs, control, AUDIO_CMD_SET_ENDPOINT_LEVEL ) )
			{
				DisplayBeep( prefs->Window->WScreen );
			}
		}
	}
	else if ( ( operation ) && ( ( ! attr ) || ( GetAttr ( attr, prefs->Gadgets[source], &value ) ) ) )
	{
		prefs->GadgetValues[source] = ~0UL;

		if ( ( operation == MIX_DEFAULT ) || ( operation == MIX_ROUTE ) || ( operation == MIX_TEST_SOUND ) )
		{
			prefs->Pending		= 0;
			prefs->PendingTicks = 0;
		}

		Mix_ApplyPrefs ( prefs, operation, prefs->Selected, value );
	}

	Mix_QueryPrefs ( prefs );

	Mix_Refresh ( prefs );
}

// --

static void
Mix_ArmPrefsTimer ( struct MixPrefs * prefs )
{
	prefs->Timer.Request.io_Command = TR_ADDREQUEST;
	prefs->Timer.Time.Seconds		= 0;
	prefs->Timer.Time.Microseconds	= MIX_METER_INTERVAL_US;

	SendIO ( &prefs->Timer.Request );
}

// --

static BOOL
Mix_RunPrefs ( struct MixPrefs * prefs, Object * window )
{
	ULONG event;
	ULONG mask;
	ULONG signals;
	U32	  peak;
	UWORD code;
	BOOL  closing;
	BOOL  changeView;
	BOOL  meterTick;

	closing	   = FALSE;
	changeView = FALSE;
	meterTick  = FALSE;
	mask	   = prefs->WindowMask | ( 1UL << prefs->Ticks->mp_SigBit ) | SIGBREAKF_CTRL_C;

	Mix_ArmPrefsTimer ( prefs );

	while ( ! closing )
	{
		signals = Wait ( mask );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			break;
		}

		while ( ( event = IDoMethod ( window, WM_HANDLEINPUT, &code ) ) != WMHI_LASTMSG )
		{
			if ( ( ( event & WMHI_CLASSMASK ) == WMHI_CLOSEWINDOW )
				 || ( ( ( event & WMHI_CLASSMASK ) == WMHI_INACTIVE ) && ( prefs->Compact ) )
				 || ( ( ( event & WMHI_CLASSMASK ) == WMHI_RAWKEY ) && ( code == 0x45 ) ) )
			{
				closing = TRUE;
				break;
			}

			if ( ( event & WMHI_CLASSMASK ) == WMHI_GADGETUP )
			{
				if ( ( event & WMHI_GADGETMASK ) == MIX_GADGET_VIEW )
				{
					changeView = TRUE;
					closing	   = TRUE;

					break;
				}

				Mix_PrefsEvent ( prefs, event & WMHI_GADGETMASK, code );
			}
		}

		if ( ( ! closing ) && ( CheckIO ( &prefs->Timer.Request ) ) )
		{
			WaitIO ( &prefs->Timer.Request );

			if ( prefs->Timer.Request.io_Error )
			{
				return ( FALSE );
			}

			meterTick = ! meterTick;

			if ( ( meterTick ) || ( Mix_FaderActive ( prefs ) ) )
			{
				peak = Mix_ReadMeter( prefs, MIX_PLAYBACK_METER );

				Mix_SetFaderPeak( prefs, MIX_GADGET_MASTER, peak );

				if ( ! prefs->Compact )
				{
					Mix_RefreshDevice( prefs, TRUE );
				}

				Mix_ArmPrefsTimer ( prefs );

				continue;
			}

			if ( prefs->Pending && ( ++prefs->RetryTick % 5 == 0 ) )
			{
				Mix_ApplyPrefs ( prefs, prefs->Pending, prefs->PendingStream, prefs->PendingValue );
			}

			if ( prefs->StartTicks )
			{
				prefs->StartTicks--;
			}

			if ( ( ! prefs->Compact ) && ( ++prefs->DeviceScanTick % 10 == 0 ) )
			{
				Mix_ScanDevices( prefs );
			}

			Mix_QueryPrefs ( prefs );

			Mix_Refresh ( prefs );

			Mix_ArmPrefsTimer ( prefs );
		}
	}

	if ( ! CheckIO ( &prefs->Timer.Request ) )
	{
		AbortIO ( &prefs->Timer.Request );
	}

	WaitIO ( &prefs->Timer.Request );

	return ( changeView );
}

// --

static ULONG
Mix_VolumeBackfill ( struct Hook * hook, struct RastPort * port, struct BackFillMessage * message )
{
	struct RastPort fill;

	LONG pen;

	fill	   = *port;
	fill.Layer = NULL;
	pen		   = *(const LONG *)hook->h_Data;

	SetDrMd ( &fill, JAM1 );

	if ( GetBitMapAttr ( fill.BitMap, BMA_DEPTH ) > 8 )
	{
		SetRPAttrs ( &fill, RPTAG_APenColor, MIX_VOLUME_BACKGROUND, TAG_END );
	}
	else if ( pen >= 0 )
	{
		SetAPen ( &fill, pen );
	}
	else
	{
		return ( 0 );
	}

	RectFill ( &fill, message->Bounds.MinX, message->Bounds.MinY, message->Bounds.MaxX, message->Bounds.MaxY );

	return ( 0 );
}

// --

static BOOL
Mix_ShowView ( struct MixPrefs * prefs, BOOL * changeView, struct Screen * screen, LONG background, LONG text, BOOL trueColor )
{
	struct Hook backfill;
	Object *	layout;
	Object *	window;

	BOOL built;
	BOOL opened;
	BOOL customBackfill;
	LONG fillPen;

	*changeView	   = FALSE;
	customBackfill = ( trueColor ) || ( background >= 0 );
	fillPen		   = trueColor ? -1 : background;

	memset ( &backfill, 0, sizeof ( backfill ) );

	backfill.h_Entry = (HOOKFUNC)Mix_VolumeBackfill;
	backfill.h_Data	 = &background;

	memset ( prefs->Gadgets, 0, sizeof ( prefs->Gadgets ) );

	memset ( prefs->GadgetValues, 0xff, sizeof ( prefs->GadgetValues ) );

	memset ( prefs->GadgetDisabled, 0xff, sizeof ( prefs->GadgetDisabled ) );

	layout = NewObject ( prefs->Classes[MIX_CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE,
						 LAYOUT_SpaceOuter, ! prefs->Compact, prefs->Compact ? LAYOUT_LeftSpacing : TAG_IGNORE,
						 MIX_VOLUME_SIDE_SPACE, prefs->Compact ? LAYOUT_RightSpacing : TAG_IGNORE, MIX_VOLUME_SIDE_SPACE,
						 fillPen >= 0 ? LAYOUT_FillPen : TAG_IGNORE, fillPen, TAG_END );

	if ( ! layout )
	{
		return ( FALSE );
	}

	if ( prefs->Compact )
	{
		built = Mix_BuildVolume ( prefs, layout, fillPen, text );
	}
	else
	{
		if ( ( ! prefs->Online ) && ( ! prefs->StartTicks ) && ( ! Mix_RequestService( NULL ) ) )
		{
			prefs->StartTicks = 100;
		}

		Mix_ScanDevices( prefs );

		Mix_Choices ( prefs );

		built = Mix_BuildPrefs ( prefs, layout, text );
	}

	if ( ! built )
	{
		DisposeObject ( layout );

		return ( FALSE );
	}

	if ( customBackfill )
	{
		SetAttrs ( layout, LAYOUT_BackFill, &backfill, LAYOUT_LayoutBackFill, &backfill, TAG_END );
	}

	if ( prefs->Compact )
	{
		window = NewObject (																			  //
			prefs->Classes[MIX_CLASS_WINDOW],															  //
			NULL,																						  //
			WA_InnerWidth, 2 * MIX_FADER_WIDTH + MIX_FADER_GAP + 2 * MIX_VOLUME_SIDE_SPACE,				  //
			WA_AutoAdjust, TRUE,																		  //
			WA_Activate, TRUE,																			  //
			WA_DragBar, FALSE,																			  //
			WINDOW_Position, WPOS_CENTERMOUSE,															  //
			WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW,			  //
			screen ? WA_PubScreen : TAG_IGNORE, screen,													  //
			customBackfill ? WA_BackFill : TAG_IGNORE, &backfill,										  //
			TAG_END																						  //
		);
	}
	else
	{
		window = NewObject (																	//
			prefs->Classes[MIX_CLASS_WINDOW],													//
			NULL,																				//
			WA_Title, "USB2Mixer",																//
			WA_Width, 540,																		//
			WA_AutoAdjust, TRUE,																//
			WA_Activate, TRUE,																	//
			WA_DragBar, TRUE,																	//
			WA_DepthGadget, TRUE,																//
			WA_CloseGadget, TRUE,																//
			WINDOW_Position, WPOS_CENTERSCREEN,													//
			WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW, //
			screen ? WA_PubScreen : TAG_IGNORE, screen,											//
			customBackfill ? WA_BackFill : TAG_IGNORE, &backfill,								//
			TAG_END																				//
		);
	}

	if ( ! window )
	{
		DisposeObject ( layout );

		return ( FALSE );
	}

	SetAttrs ( window, WINDOW_Layout, layout, TAG_END );

	prefs->Window = (PTR)IDoMethod ( window, WM_OPEN, NULL );

	opened = ( prefs->Window ) && ( GetAttr ( WINDOW_SigMask, window, &prefs->WindowMask ) ) && ( prefs->WindowMask );

	if ( opened )
	{
		Mix_Refresh ( prefs );

		*changeView = Mix_RunPrefs ( prefs, window );
	}

	DisposeObject ( window );

	prefs->Window = NULL;

	return ( opened );
}

// --

static BOOL
Mix_OpenView ( struct MixPrefs * prefs, BOOL * changeView )
{
	struct Screen *	  screen;
	struct ColorMap * colors;

	LONG background;
	LONG text;
	BOOL opened;
	BOOL themed;
	BOOL trueColor;

	screen = LockPubScreen ( NULL );

	if ( ! screen )
	{
		return ( Mix_ShowView ( prefs, changeView, NULL, -1, -1, FALSE ) );
	}

	colors = screen->ViewPort.ColorMap;

	trueColor = ( prefs->Compact ) && ( GetBitMapAttr ( screen->RastPort.BitMap, BMA_DEPTH ) > 8 );

	background = prefs->Compact ?
		ObtainBestPen ( colors, 0x34343434, 0x36363636, 0x38383838, OBP_Precision, PRECISION_EXACT, TAG_END ) : -1;

	text = ObtainBestPen ( colors, ~0UL, ~0UL, ~0UL, OBP_Precision, PRECISION_EXACT, TAG_END );

	themed = ( background >= 0 ) && ( text >= 0 ) && ( background != text );

	opened = Mix_ShowView ( prefs, changeView, screen, ( trueColor || themed ) ? background : -1,
							( ! prefs->Compact || trueColor || themed ) ? text : -1, trueColor );

	if ( text >= 0 )
	{
		ReleasePen ( colors, text );
	}

	if ( background >= 0 )
	{
		ReleasePen ( colors, background );
	}

	UnlockPubScreen ( NULL, screen );

	return ( opened );
}

// --

S32
Mix_Preferences ( struct MixMessage * message, BOOL compact )
{
	struct MixPrefs * prefs;
	struct Library *  intuition;

	U32	 index;
	S32	 result;
	BOOL changeView;

	prefs = AllocVecTags ( sizeof ( *prefs ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! prefs )
	{
		return ( RETURN_FAIL );
	}

	prefs->Message	= message;
	prefs->Selected = MIX_ANY_STREAM;
	prefs->Compact	= compact;
	result			= RETURN_FAIL;

	Mix_QueryPrefs ( prefs );

	intuition = OpenLibrary ( "intuition.library", 50 );

	if ( ! intuition )
	{
		FreeVec ( prefs );

		return ( result );
	}

	IIntuition = (PTR)GetInterface ( intuition, "main", 1, NULL );

	if ( ! IIntuition )
	{
		goto bailout;
	}

	prefs->Graphics = OpenLibrary ( "graphics.library", 50 );

	if ( ! prefs->Graphics )
	{
		goto bailout;
	}

	IGraphics = (PTR)GetInterface ( prefs->Graphics, "main", 1, NULL );

	if ( ! IGraphics )
	{
		goto bailout;
	}

	prefs->Fader = Mix_MakeFaderClass ();

	if ( ! prefs->Fader )
	{
		goto bailout;
	}

	for ( index = 0; index < MIX_CLASS_COUNT; index++ )
	{
		prefs->Libraries[index] = OpenClass ( MixClasses[index], 50, &prefs->Classes[index] );

		if ( ! prefs->Libraries[index] )
		{
			Printf ( "Could not open %s.\n", MixClasses[index] );
			goto bailout;
		}
	}

	prefs->Ticks = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! prefs->Ticks )
	{
		goto bailout;
	}

	prefs->AudioRequest.io_Message.mn_Length	  = sizeof ( prefs->AudioRequest );
	prefs->AudioRequest.io_Message.mn_ReplyPort = prefs->Ticks;

	if ( ! OpenDevice ( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, (PTR) &prefs->AudioRequest, 0 ) )
	{
		prefs->AudioControl = (PTR)GetInterface ( (PTR)prefs->AudioRequest.io_Device, USB2_MEDIA_INTERFACE, USB2_MEDIA_INTERFACE_VERSION, NULL );

		if ( ( prefs->AudioControl ) && ( prefs->AudioControl->Data.PositiveSize < sizeof ( *prefs->AudioControl ) ) )
		{
			DropInterface( (PTR) prefs->AudioControl );

			prefs->AudioControl = NULL;
		}
	}
	else
	{
		prefs->AudioRequest.io_Device = NULL;
	}

	prefs->Timer.Request.io_Message.mn_Length	 = sizeof ( prefs->Timer );
	prefs->Timer.Request.io_Message.mn_ReplyPort = prefs->Ticks;

	if ( OpenDevice ( TIMERNAME, UNIT_MICROHZ, &prefs->Timer.Request, 0 ) )
	{
		goto bailout;
	}

	strcpy ( prefs->ActualLabel, "Idle" );

	do
	{
		result = Mix_OpenView ( prefs, &changeView ) ? RETURN_OK : RETURN_FAIL;

		if ( changeView )
		{
			prefs->Compact = ! prefs->Compact;
		}
	} while ( changeView );

	CloseDevice ( &prefs->Timer.Request );

bailout:
	if ( prefs->AudioControl )
	{
		DropInterface ( (PTR)prefs->AudioControl );
	}

	if ( prefs->AudioRequest.io_Device )
	{
		CloseDevice ( (PTR) &prefs->AudioRequest );
	}

	if ( prefs->Ticks )
	{
		FreeSysObject ( ASOT_PORT, prefs->Ticks );
	}

	for ( index = MIX_CLASS_COUNT; index; index-- )
	{
		if ( prefs->Libraries[index - 1] )
		{
			CloseClass ( prefs->Libraries[index - 1] );
		}
	}

	if ( prefs->Fader )
	{
		FreeClass ( prefs->Fader );
	}

	if ( IGraphics )
	{
		DropInterface ( (PTR)IGraphics );

		IGraphics = NULL;
	}

	if ( prefs->Graphics )
	{
		CloseLibrary ( prefs->Graphics );
	}

	if ( IIntuition )
	{
		DropInterface ( (PTR)IIntuition );

		IIntuition = NULL;
	}

	CloseLibrary ( intuition );

	FreeVec ( prefs );

	if ( result != RETURN_OK )
	{
		Printf ( "Could not open mixer sound preferences.\n" );
	}

	return ( result );
}
