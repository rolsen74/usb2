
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
#include <gadgets/slider.h>
#include <images/label.h>
#include <images/bevel.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
#include "MixTest.h"

// --

enum MixClass
{
	MIX_CLASS_WINDOW,
	MIX_CLASS_LAYOUT,
	MIX_CLASS_CHOOSER,
	MIX_CLASS_SLIDER,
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
	MIX_GADGET_LOSS,
	MIX_GADGET_PROGRAM,
	MIX_GADGET_ROUTE,
	MIX_GADGET_GAIN,
	MIX_GADGET_MUTE,
	MIX_GADGET_ACTUAL,
	MIX_GADGET_TEST,
	MIX_GADGET_RECONNECT,
	MIX_GADGET_SAVE,
	MIX_GADGET_COUNT
};

struct MixPrefs
{
	struct MixMessage *Message;
	struct MixStatus Status;
	struct TimeRequest Timer;
	struct MsgPort *Ticks;
	struct Window *Window;
	struct ClassLibrary *Libraries[MIX_CLASS_COUNT];
	Class *Classes[MIX_CLASS_COUNT];
	Object *Gadgets[MIX_GADGET_COUNT];

	char OutputLabels[MIX_OUTPUTS][AUDIO_ENDPOINT_NAME_SIZE + 28];
	char ProgramLabels[MIX_STREAMS][MIX_LABEL_SIZE + 12];
	char SystemLabel[AUDIO_ENDPOINT_NAME_SIZE + 32];
	char ActualLabel[AUDIO_ENDPOINT_NAME_SIZE + 32];
	const char *DefaultLabels[MIX_OUTPUTS + 2];
	const char *RouteLabels[MIX_OUTPUTS + 2];
	const char *Programs[MIX_STREAMS + 1];
	ULONG WindowMask;
	ULONG GadgetValues[MIX_GADGET_COUNT];
	ULONG GadgetDisabled[MIX_GADGET_COUNT];
	U32 ProgramSlots[MIX_STREAMS];
	U32 ProgramCount;
	U32 Selected;
	U32 Pending;
	U32 PendingValue;
	U32 PendingStream;
	U32 PendingTicks;
	U32 PendingRevision;
	U32 PendingEpoch;
	U32 PendingGuardEpoch;
	U32 PendingToken;
};

struct IntuitionIFace *IIntuition;

static const char *const MixClasses[MIX_CLASS_COUNT] = {
	"window.class", "gadgets/layout.gadget", "gadgets/chooser.gadget", "gadgets/slider.gadget",
	"gadgets/checkbox.gadget", "gadgets/button.gadget", "images/label.image"
};

static const struct TagItem FixedHeight[] = { { CHILD_WeightedHeight, 0 }, { TAG_END, 0 } };

// --

static Object *
Mix_AddChild( Object *layout, Object *child, const struct TagItem *tags )
{
	if ( ! child )
	{
		return ( NULL );
	}

	if ( ! IDoMethod( layout, LM_ADDCHILD, NULL, child, tags ) )
	{
		DisposeObject( child );

		return ( NULL );
	}

	return ( child );
}

// --

static BOOL
Mix_Field( struct MixPrefs *prefs, Object *layout, U32 id, Object *gadget, const char *caption )
{
	struct TagItem tags[3];
	Object *label;

	if ( ! gadget )
	{
		return ( FALSE );
	}

	label = NewObject( prefs->Classes[MIX_CLASS_LABEL], NULL, LABEL_Text, caption, TAG_END );

	if ( ! label )
	{
		DisposeObject( gadget );

		return ( FALSE );
	}

	tags[0] = (struct TagItem) { CHILD_Label, (Tag) label };
	tags[1] = (struct TagItem) { CHILD_WeightedHeight, 0 };
	tags[2] = (struct TagItem) { TAG_END, 0 };
	prefs->Gadgets[id] = Mix_AddChild( layout, gadget, tags );

	if ( ! prefs->Gadgets[id] )
	{
		DisposeObject( label );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static Object *
Mix_Chooser( struct MixPrefs *prefs, U32 id, const char **labels, U32 selected )
{
	return ( NewObject( prefs->Classes[MIX_CLASS_CHOOSER], NULL, GA_ID, id,
		GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
		CHOOSER_LabelArray, labels, CHOOSER_Selected, selected, TAG_END ) );
}

// --

static Object *
Mix_Slider( struct MixPrefs *prefs, U32 id, U32 value )
{
	return ( NewObject( prefs->Classes[MIX_CLASS_SLIDER], NULL, GA_ID, id,
		GA_RelVerify, TRUE, GA_TabCycle, TRUE, SLIDER_Orientation, SLIDER_HORIZONTAL,
		SLIDER_Min, 0, SLIDER_Max, 100, SLIDER_Level, value, SLIDER_Invert, FALSE,
		SLIDER_LevelFormat, "%ld%%", SLIDER_LevelMaxLen, 4, SLIDER_LevelPlace, PLACETEXT_RIGHT, TAG_END ) );
}

// --

static BOOL
Mix_BuildPrefs( struct MixPrefs *prefs, Object *layout )
{
	const struct MixStreamStatus *stream;
	Object *buttons;

	stream = & prefs->Status.Streams[prefs->ProgramCount ? prefs->Selected : 0];

	if ( ( ! Mix_Field( prefs, layout, MIX_GADGET_DEFAULT,
		Mix_Chooser( prefs, MIX_GADGET_DEFAULT, prefs->DefaultLabels, prefs->Status.Default ), "Default output" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_SYSTEM, NewObject( prefs->Classes[MIX_CLASS_BUTTON], NULL,
		GA_Text, prefs->SystemLabel, GA_ReadOnly, TRUE, BUTTON_Transparent, TRUE, BUTTON_BevelStyle, BVS_NONE, TAG_END ), "Current system output" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_MASTER,
		Mix_Slider( prefs, MIX_GADGET_MASTER, prefs->Status.Master ), "Master volume" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_LOSS, NewObject( prefs->Classes[MIX_CLASS_CHECKBOX], NULL,
		GA_ID, MIX_GADGET_LOSS, GA_Text, "Pause if automatic output disconnects", GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		CHECKBOX_Checked, prefs->Status.PauseOnLoss, TAG_END ), "" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_PROGRAM,
		Mix_Chooser( prefs, MIX_GADGET_PROGRAM, prefs->Programs, 0 ), "Program" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_ROUTE,
		Mix_Chooser( prefs, MIX_GADGET_ROUTE, prefs->RouteLabels, stream->Selected ), "Program output" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_GAIN,
		Mix_Slider( prefs, MIX_GADGET_GAIN, stream->Gain ), "Program volume" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_MUTE, NewObject( prefs->Classes[MIX_CLASS_CHECKBOX], NULL,
		GA_ID, MIX_GADGET_MUTE, GA_Text, "Mute program", GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		CHECKBOX_Checked, stream->Muted, TAG_END ), "" ) ) ||
		( ! Mix_Field( prefs, layout, MIX_GADGET_ACTUAL, NewObject( prefs->Classes[MIX_CLASS_BUTTON], NULL,
		GA_Text, prefs->ActualLabel, GA_ReadOnly, TRUE, BUTTON_Transparent, TRUE, BUTTON_BevelStyle, BVS_NONE, TAG_END ), "Current program output" ) ) )
	{
		return ( FALSE );
	}

	buttons = Mix_AddChild( layout, NewObject( prefs->Classes[MIX_CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_SpaceInner, TRUE, TAG_END ), FixedHeight );

	if ( ( ! buttons ) || ( ! Mix_AddChild( buttons, NewObject( prefs->Classes[MIX_CLASS_BUTTON], NULL,
		GA_ID, MIX_GADGET_TEST, GA_Text, "Test sound", GA_RelVerify, TRUE, TAG_END ), NULL ) ) )
	{
		return ( FALSE );
	}

	prefs->Gadgets[MIX_GADGET_RECONNECT] = Mix_AddChild( buttons, NewObject( prefs->Classes[MIX_CLASS_BUTTON], NULL,
		GA_ID, MIX_GADGET_RECONNECT, GA_Text, "Reconnect output", GA_RelVerify, TRUE, GA_Disabled, TRUE, TAG_END ), NULL );

	prefs->Gadgets[MIX_GADGET_SAVE] = Mix_AddChild( buttons, NewObject( prefs->Classes[MIX_CLASS_BUTTON], NULL,
		GA_ID, MIX_GADGET_SAVE, GA_Text, "Save settings", GA_RelVerify, TRUE, TAG_END ), NULL );

	return ( ( prefs->Gadgets[MIX_GADGET_RECONNECT] ) && ( prefs->Gadgets[MIX_GADGET_SAVE] ) );
}

// --

static const char *
Mix_OutputLabelState( const struct MixOutputStatus *output )
{
	switch( output->State )
	{
		case MIX_CLOSED: return ( output->Error == IOERR_UNITBUSY ? "in use" : "unavailable" );
		case MIX_OPENING:
		case MIX_STARTING: return ( "checking" );
		case MIX_RETIRING: return ( "stopping" );
		case MIX_CLOSING: return ( "releasing" );
		case MIX_OPEN_TIMED_OUT: return ( "open timed out" );
		default: return ( NULL );
	}
}

// --

static void
Mix_Choices( struct MixPrefs *prefs )
{
	const struct MixOutputStatus *output;
	const struct MixStreamStatus *stream;

	const char *state;
	char label[sizeof( prefs->OutputLabels[0] )];
	BOOL outputsChanged;
	BOOL programsChanged;
	U32 index;
	U32 count;
	U32 selection;

	outputsChanged = FALSE;
	programsChanged = FALSE;
	count = 0;
	selection = MIX_ANY_STREAM;
	prefs->DefaultLabels[0] = "Automatic";
	prefs->RouteLabels[0] = "System output";

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = Mix_StatusOutput( & prefs->Status, index );

		state = Mix_OutputLabelState( output );

		if ( ( output->Name[0] ) && ( state ) )
		{
			snprintf( label, sizeof( label ), "%c: %s (%s)", 'A' + index, output->Name, state );
		}
		else if ( output->Name[0] )
		{
			snprintf( label, sizeof( label ), "%c: %s", 'A' + index, output->Name );
		}
		else
		{
			if ( ! output->ID[0] )
			{
				state = "unset";
			}

			snprintf( label, sizeof( label ), "Output %c (%s)", 'A' + index, state ? state : "available" );
		}

		if ( strcmp( label, prefs->OutputLabels[index] ) )
		{
			strcpy( prefs->OutputLabels[index], label );

			outputsChanged = TRUE;
		}

		prefs->DefaultLabels[index + 1] = prefs->OutputLabels[index];
		prefs->RouteLabels[index + 1] = prefs->OutputLabels[index];
	}

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = & prefs->Status.Streams[index];

		if ( ! stream->Rate )
		{
			continue;
		}

		snprintf( label, sizeof( label ), "%lu: %s", (unsigned long) index + 1, stream->Name );

		if ( ( prefs->ProgramSlots[count] != index ) || ( strcmp( label, prefs->ProgramLabels[count] ) ) )
		{
			prefs->ProgramSlots[count] = index;

			strcpy( prefs->ProgramLabels[count], label );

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
		selection = ( selection == MIX_ANY_STREAM ) ? 0 : selection;
		prefs->Selected = prefs->ProgramSlots[selection];
		prefs->Programs[count] = NULL;
	}
	else
	{
		selection = 0;
		prefs->Selected = MIX_ANY_STREAM;
		prefs->Programs[0] = "No programs playing";
		prefs->Programs[1] = NULL;
	}

	if ( prefs->Window )
	{
		if ( outputsChanged )
		{
			RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[MIX_GADGET_DEFAULT], prefs->Window, NULL,
				CHOOSER_LabelArray, prefs->DefaultLabels, TAG_END );

			RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[MIX_GADGET_ROUTE], prefs->Window, NULL,
				CHOOSER_LabelArray, prefs->RouteLabels, TAG_END );
		}

		if ( programsChanged )
		{
			RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[MIX_GADGET_PROGRAM], prefs->Window, NULL,
				CHOOSER_LabelArray, prefs->Programs, CHOOSER_Selected, selection, TAG_END );
		}
	}
}

// --

static void
Mix_SetGadget( struct MixPrefs *prefs, U32 id, ULONG attr, ULONG value )
{
	ULONG *displayed;

	// A gadget may already reflect a user's gesture before it sends its event.
	displayed = ( attr == GA_Disabled ) ? & prefs->GadgetDisabled[id] : & prefs->GadgetValues[id];

	if ( *displayed != value )
	{
		RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[id], prefs->Window, NULL, attr, value, TAG_END );

		*displayed = value;
	}
}

// --

static U32
Mix_ReconnectRoute( const struct MixPrefs *prefs )
{
	const struct MixOutputStatus *output;

	U32 route;

	route = ( prefs->Selected < MIX_STREAMS ) ? prefs->Status.Streams[prefs->Selected].Selected : MIX_FOLLOW;

	if ( ! route )
	{
		route = prefs->Status.Default ? prefs->Status.Default : prefs->Status.PausedDefault;
	}

	if ( route )
	{
		output = Mix_StatusOutput( & prefs->Status, route - 1 );

		if ( ( output->ID[0] ) && ( output->State == MIX_CLOSED ) )
		{
			return ( route );
		}
	}

	return ( 0 );
}

// --

static void
Mix_Refresh( struct MixPrefs *prefs )
{
	const struct MixStreamStatus *stream;
	const char *label;

	Mix_Choices( prefs );

	stream = ( prefs->Selected < MIX_STREAMS ) ? & prefs->Status.Streams[prefs->Selected] : NULL;

	Mix_SetGadget( prefs, MIX_GADGET_MASTER, SLIDER_Level, prefs->Status.Master );

	Mix_SetGadget( prefs, MIX_GADGET_LOSS, CHECKBOX_Checked, prefs->Status.PauseOnLoss );

	Mix_SetGadget( prefs, MIX_GADGET_PROGRAM, GA_Disabled, ! stream );

	Mix_SetGadget( prefs, MIX_GADGET_ROUTE, GA_Disabled, ! stream );

	Mix_SetGadget( prefs, MIX_GADGET_GAIN, GA_Disabled, ! stream );

	Mix_SetGadget( prefs, MIX_GADGET_MUTE, GA_Disabled, ! stream );

	Mix_SetGadget( prefs, MIX_GADGET_GAIN, SLIDER_Level, stream ? stream->Gain : 100 );

	Mix_SetGadget( prefs, MIX_GADGET_MUTE, CHECKBOX_Checked, stream ? stream->Muted : FALSE );

	Mix_SetGadget( prefs, MIX_GADGET_RECONNECT, GA_Disabled, ! Mix_ReconnectRoute( prefs ) );

	Mix_SetGadget( prefs, MIX_GADGET_SAVE, GA_Disabled, prefs->Pending == MIX_DEFAULT );

	if ( prefs->Pending != MIX_DEFAULT )
	{
		Mix_SetGadget( prefs, MIX_GADGET_DEFAULT, CHOOSER_Selected, prefs->Status.Default );
	}

	if ( ( prefs->Pending != MIX_ROUTE ) || ( prefs->PendingStream != prefs->Selected ) )
	{
		Mix_SetGadget( prefs, MIX_GADGET_ROUTE, CHOOSER_Selected, stream ? stream->Selected : MIX_FOLLOW );
	}

	label = prefs->Status.ActiveDefault ? prefs->DefaultLabels[prefs->Status.ActiveDefault] : "Waiting for output";

	if ( strcmp( label, prefs->SystemLabel ) )
	{
		strcpy( prefs->SystemLabel, label );

		RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[MIX_GADGET_SYSTEM], prefs->Window, NULL,
			GA_Text, prefs->SystemLabel, TAG_END );
	}

	label = "Idle";

	if ( stream )
	{
		label = stream->Active ? prefs->RouteLabels[stream->Active] : "Waiting for output";
	}

	if ( strcmp( label, prefs->ActualLabel ) )
	{
		strcpy( prefs->ActualLabel, label );

		RefreshSetGadgetAttrs( (PTR) prefs->Gadgets[MIX_GADGET_ACTUAL], prefs->Window, NULL,
			GA_Text, prefs->ActualLabel, TAG_END );
	}
}

// --

static BOOL
Mix_QueryPrefs( struct MixPrefs *prefs )
{
	prefs->Message->Operation = MIX_STATUS_ALL;

	if ( ( ! Mix_Send( prefs->Message ) ) || ( prefs->Message->Result != MIX_OK ) )
	{
		return ( FALSE );
	}

	prefs->Status = prefs->Message->Data.Status;

	return ( TRUE );
}

// --

static void
Mix_ApplyPrefs( struct MixPrefs *prefs, U32 operation, U32 slot, U32 value )
{
	struct MixMessage *message;
	const char *title;

	BOOL tracks;

	tracks = ( operation == MIX_DEFAULT ) || ( operation == MIX_ROUTE ) || ( operation == MIX_TEST_SOUND );
	message = prefs->Message;
	message->Operation = operation;
	message->Stream = slot;
	message->Value = value;
	message->Revision = ( tracks && prefs->Pending ) ? prefs->PendingRevision : 0;
	message->Epoch = ( tracks && prefs->Pending ) ? prefs->PendingEpoch : 0;
	message->GuardEpoch = 0;
	message->Token = 0;
	title = "USB2Audio Sound";

	if ( ( operation == MIX_ROUTE ) || ( operation == MIX_GAIN ) || ( operation == MIX_MUTE ) )
	{
		if ( slot >= MIX_STREAMS )
		{
			return;
		}

		if ( ( operation == MIX_ROUTE ) && ( prefs->Pending ) )
		{
			message->GuardEpoch = prefs->PendingGuardEpoch;
			message->Token = prefs->PendingToken;
		}
		else
		{
			message->GuardEpoch = prefs->Status.Epoch;
			message->Token = prefs->Status.Streams[slot].Token;
		}
	}

	if ( ! Mix_Send( message ) )
	{
		title = "USB2Audio Sound - Server stopped";
		prefs->Pending = 0;
	}
	else if ( ( tracks ) && ( message->Result == MIX_RETRY ) && ( prefs->PendingTicks < 10 ) )
	{
		title = "USB2Audio Sound - Checking output";
		prefs->Pending = operation;
		prefs->PendingStream = slot;
		prefs->PendingValue = value;
		prefs->PendingRevision = message->Revision;
		prefs->PendingEpoch = message->Epoch;
		prefs->PendingGuardEpoch = message->GuardEpoch;
		prefs->PendingToken = message->Token;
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
			title = ( message->Result == MIX_RETRY ) ? "Output did not become ready" : Mix_ErrorText( message->Result );
		}
		else if ( prefs->Pending )
		{
			title = "USB2Audio Sound - Checking output";
		}
	}

	SetWindowTitles( prefs->Window, title, (CONST_STRPTR) -1 );
}

// --

static void
Mix_PrefsEvent( struct MixPrefs *prefs, U32 choice )
{
	ULONG value;
	ULONG attr;
	U32 operation;

	operation = 0;
	attr = 0;
	value = 0;

	switch( choice )
	{
		case MIX_GADGET_DEFAULT: operation = MIX_DEFAULT; attr = CHOOSER_Selected; break;
		case MIX_GADGET_MASTER: operation = MIX_MASTER; attr = SLIDER_Level; break;
		case MIX_GADGET_LOSS: operation = MIX_LOSS_POLICY; attr = CHECKBOX_Checked; break;
		case MIX_GADGET_ROUTE: operation = MIX_ROUTE; attr = CHOOSER_Selected; break;
		case MIX_GADGET_GAIN: operation = MIX_GAIN; attr = SLIDER_Level; break;
		case MIX_GADGET_MUTE: operation = MIX_MUTE; attr = CHECKBOX_Checked; break;
		case MIX_GADGET_TEST: operation = MIX_TEST_SOUND; break;
		case MIX_GADGET_RECONNECT:
		{
			value = Mix_ReconnectRoute( prefs );

			if ( value )
			{
				operation = MIX_REOPEN;
			}

			break;
		}

		case MIX_GADGET_PROGRAM:
		{
			if ( ( GetAttr( CHOOSER_Selected, prefs->Gadgets[choice], & value ) ) && ( value < prefs->ProgramCount ) )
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

			if ( ( Mix_QueryPrefs( prefs ) ) && ( Mix_SaveConfig( & prefs->Status ) ) )
			{
				SetWindowTitles( prefs->Window, "USB2Audio Sound - Settings saved", (CONST_STRPTR) -1 );
			}
			else
			{
				SetWindowTitles( prefs->Window, "USB2Audio Sound - Could not save settings", (CONST_STRPTR) -1 );
			}

			break;
		}
	}

	if ( ( operation ) && ( ( ! attr ) || ( GetAttr( attr, prefs->Gadgets[choice], & value ) ) ) )
	{
		prefs->GadgetValues[choice] = ~0UL;

		if ( ( operation == MIX_DEFAULT ) || ( operation == MIX_ROUTE ) || ( operation == MIX_TEST_SOUND ) )
		{
			prefs->Pending = 0;
			prefs->PendingTicks = 0;
		}

		Mix_ApplyPrefs( prefs, operation, prefs->Selected, value );
	}

	if ( Mix_QueryPrefs( prefs ) )
	{
		Mix_Refresh( prefs );
	}
}

// --

static void
Mix_ArmPrefsTimer( struct MixPrefs *prefs )
{
	prefs->Timer.Request.io_Command = TR_ADDREQUEST;
	prefs->Timer.Time.Seconds = 0;
	prefs->Timer.Time.Microseconds = 500000;

	SendIO( & prefs->Timer.Request );
}

// --

static void
Mix_RunPrefs( struct MixPrefs *prefs, Object *window )
{
	ULONG event;
	ULONG mask;
	ULONG signals;
	UWORD code;
	BOOL closing;

	closing = FALSE;
	mask = prefs->WindowMask | ( 1UL << prefs->Ticks->mp_SigBit ) | SIGBREAKF_CTRL_C;

	Mix_ArmPrefsTimer( prefs );

	while ( ! closing )
	{
		signals = Wait( mask );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			break;
		}

		while (( event = IDoMethod( window, WM_HANDLEINPUT, & code ) ) != WMHI_LASTMSG )
		{
			if ( ( event & WMHI_CLASSMASK ) == WMHI_CLOSEWINDOW )
			{
				closing = TRUE;
				break;
			}

			if ( ( event & WMHI_CLASSMASK ) == WMHI_GADGETUP )
			{
				Mix_PrefsEvent( prefs, event & WMHI_GADGETMASK );
			}
		}

		if ( ( ! closing ) && ( CheckIO( & prefs->Timer.Request ) ) )
		{
			WaitIO( & prefs->Timer.Request );

			if ( prefs->Timer.Request.io_Error )
			{
				return;
			}

			if ( prefs->Pending )
			{
				Mix_ApplyPrefs( prefs, prefs->Pending, prefs->PendingStream, prefs->PendingValue );
			}

			if ( ! Mix_QueryPrefs( prefs ) )
			{
				return;
			}

			Mix_Refresh( prefs );

			Mix_ArmPrefsTimer( prefs );
		}
	}

	if ( ! CheckIO( & prefs->Timer.Request ) )
	{
		AbortIO( & prefs->Timer.Request );
	}

	WaitIO( & prefs->Timer.Request );
}

// --

S32
Mix_Preferences( struct MixMessage *message )
{
	struct MixPrefs *prefs;
	struct Library *intuition;
	Object *layout;
	Object *window;

	U32 index;
	S32 result;

	prefs = AllocVecTags( sizeof( *prefs ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! prefs )
	{
		return ( RETURN_FAIL );
	}

	prefs->Message = message;
	prefs->Selected = MIX_ANY_STREAM;
	layout = NULL;
	window = NULL;
	result = RETURN_FAIL;

	memset( prefs->GadgetValues, 0xff, sizeof( prefs->GadgetValues ) );

	memset( prefs->GadgetDisabled, 0xff, sizeof( prefs->GadgetDisabled ) );

	if ( ! Mix_QueryPrefs( prefs ) )
	{
		FreeVec( prefs );

		return ( result );
	}

	intuition = OpenLibrary( "intuition.library", 50 );

	if ( ! intuition )
	{
		FreeVec( prefs );

		return ( result );
	}

	IIntuition = (PTR) GetInterface( intuition, "main", 1, NULL );

	if ( ! IIntuition )
	{
		goto bailout;
	}

	for( index = 0; index < MIX_CLASS_COUNT; index++ )
	{
		prefs->Libraries[index] = OpenClass( MixClasses[index], 50, & prefs->Classes[index] );

		if ( ! prefs->Libraries[index] )
		{
			Printf( "Could not open %s.\n", MixClasses[index] );
			goto bailout;
		}
	}

	prefs->Ticks = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! prefs->Ticks )
	{
		goto bailout;
	}

	prefs->Timer.Request.io_Message.mn_Length = sizeof( prefs->Timer );
	prefs->Timer.Request.io_Message.mn_ReplyPort = prefs->Ticks;

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & prefs->Timer.Request, 0 ) )
	{
		goto bailout;
	}

	strcpy( prefs->ActualLabel, "Idle" );

	Mix_Choices( prefs );

	layout = NewObject( prefs->Classes[MIX_CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ( layout ) && ( Mix_BuildPrefs( prefs, layout ) ) )
	{
		window = NewObject( prefs->Classes[MIX_CLASS_WINDOW], NULL, WA_Title, "USB2Audio Sound",
			WA_Width, 540, WA_AutoAdjust, TRUE, WA_Activate, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE,
			WA_CloseGadget, TRUE, WINDOW_Position, WPOS_CENTERSCREEN, WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP, TAG_END );

		if ( window )
		{
			SetAttrs( window, WINDOW_Layout, layout, TAG_END );

			layout = NULL;
			prefs->Window = (PTR) IDoMethod( window, WM_OPEN, NULL );

			if ( ( prefs->Window ) && ( GetAttr( WINDOW_SigMask, window, & prefs->WindowMask ) ) && ( prefs->WindowMask ) )
			{
				Mix_Refresh( prefs );

				Mix_RunPrefs( prefs, window );

				result = RETURN_OK;
			}
		}
	}

	CloseDevice( & prefs->Timer.Request );

bailout:
	if ( window )
	{
		DisposeObject( window );
	}

	if ( layout )
	{
		DisposeObject( layout );
	}

	if ( prefs->Ticks )
	{
		FreeSysObject( ASOT_PORT, prefs->Ticks );
	}

	for( index = MIX_CLASS_COUNT; index; index-- )
	{
		if ( prefs->Libraries[index - 1] )
		{
			CloseClass( prefs->Libraries[index - 1] );
		}
	}

	if ( IIntuition )
	{
		DropInterface( (PTR) IIntuition );

		IIntuition = NULL;
	}

	CloseLibrary( intuition );

	FreeVec( prefs );

	if ( result != RETURN_OK )
	{
		Printf( "Could not open mixer sound preferences.\n" );
	}

	return ( result );
}
