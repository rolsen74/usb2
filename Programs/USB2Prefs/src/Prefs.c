
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <classes/window.h>
#include <devices/timer.h>
#include <devices/usb2defaults.h>
#include <devices/usb2pcm.h>
#include <usb2wifi.h>
#include <gadgets/button.h>
#include <gadgets/chooser.h>
#include <gadgets/layout.h>
#include <gadgets/listbrowser.h>
#include <images/bevel.h>
#include <images/label.h>
#include <interfaces/bluetooth2.h>
#include <interfaces/layout.h>
#include <interfaces/listbrowser.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2media.h>
#include <interfaces/usb2eth.h>
#include <interfaces/usb2port.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>

// --

enum
{
	PAGE_AUDIO,
	PAGE_BLUETOOTH,
	PAGE_ETHERNET,
	PAGE_KEYBOARD,
	PAGE_PARALLEL,
	PAGE_PRINTER,
	PAGE_SERIAL,
	PAGE_VIDEO,
	PAGE_COUNT
};

enum
{
	MODE_AUTO,
	MODE_FIRST,
	MODE_CUSTOM,
	MODE_COUNT
};

enum
{
	CLASS_WINDOW,
	CLASS_LAYOUT,
	CLASS_LIST,
	CLASS_BUTTON,
	CLASS_CHOOSER,
	CLASS_LABEL,
	CLASS_COUNT
};

enum
{
	GADGET_SECTIONS = 1,
	GADGET_DEFAULT,
	GADGET_CUSTOM,
	GADGET_PICK,
	GADGET_PICK_CANCEL,
	GADGET_SAVE,
	GADGET_USE,
	GADGET_CANCEL,
	GADGET_NUMLOCK,
	GADGET_CAPSLOCK,
	GADGET_WIFI_PANEL = 1000
};

struct PrefsPage
{
	Object *UnitChooser;
	Object *Custom;
	U32 Mode;
	char Value[USB2_PREF_SELECTOR_SIZE];
	char ButtonText[48];
};

struct PickerItem
{
	struct Node *Node;
	char Value[USB2_PREF_SELECTOR_SIZE];
};

struct Manager
{
	struct ClassLibrary *Bases[CLASS_COUNT];
	struct IClass *Classes[CLASS_COUNT];
	struct ListBrowserIFace *ListBrowser;
	struct IClass *PageClass;
	struct MsgPort *Port;
	struct IOStdReq *IO;
	struct IORequest *KeyboardIO;
	struct USB2IFace *KeyboardStack;
	struct MsgPort *LockTimerPort;
	struct TimeRequest *LockTimer;
	struct Window *Window;
	struct Library *WiFiBase;
	struct USB2WiFiIFace *WiFi;
	struct USB2WiFiPanel *WiFiPanel;
	S32 WiFiVisited;
	struct PrefsPage Pages[PAGE_COUNT];
	struct List SectionRows;
	Object *Object;
	Object *Sections;
	Object *PageGroup;
	Object *NumLockChooser;
	Object *CapsLockChooser;
	Object *LockStatus;
	U32 ActivePage;
	U32 NumLock;
	U32 CapsLock;
	U32 KeyboardLocks;
};

struct IntuitionIFace *IIntuition;

static const char Version[] __attribute__((used)) = "\0$VER: USB2Prefs 1.10 (29.11.2026)";
static const char *const ClassNames[] =
{
	"window.class",
	"gadgets/layout.gadget",
	"gadgets/listbrowser.gadget",
	"gadgets/button.gadget",
	"gadgets/chooser.gadget",
	"images/label.image"
};

static const char *const SectionNames[PAGE_COUNT] =
{
	[PAGE_AUDIO] = "Audio",
	[PAGE_BLUETOOTH] = "Bluetooth",
	[PAGE_ETHERNET] = "Ethernet",
	[PAGE_KEYBOARD] = "Keyboard",
	[PAGE_PARALLEL] = "Parallel",
	[PAGE_PRINTER] = "Printer",
	[PAGE_SERIAL] = "Serial",
	[PAGE_VIDEO] = "Video"
};
static const char *const DefaultGroupTitles[PAGE_COUNT] =
{
	[PAGE_AUDIO] = "Default Audio",
	[PAGE_BLUETOOTH] = "Default Bluetooth",
	[PAGE_ETHERNET] = "Default Ethernet",
	[PAGE_PARALLEL] = "Default Parallel",
	[PAGE_PRINTER] = "Default Printer",
	[PAGE_SERIAL] = "Default Serial",
	[PAGE_VIDEO] = "Default Video"
};
static const char *const Modes[] = { "Automatic", "First Device", "Custom Device", NULL };
static const char *const NumLockModes[] = {
	[USB2_NUMLOCK_TOGGLE] = "Toggle with key",
	[USB2_NUMLOCK_ON] = "Always on (numbers)",
	[USB2_NUMLOCK_OFF] = "Always off (navigation)",
	[USB2_NUMLOCK_COUNT] = NULL
};
static const char *const CapsLockModes[] = {
	[USB2_CAPSLOCK_TOGGLE] = "Toggle with key",
	[USB2_CAPSLOCK_IGNORE] = "Ignore key",
	[USB2_CAPSLOCK_DOUBLE_TAP] = "Double-tap to toggle",
	[USB2_CAPSLOCK_COUNT] = NULL
};
static const char *const LockStates[] = {
	[0] = " Num Lock off    Caps Lock off",
	[USB2_KEYLOCK_NUM] = " Num Lock on    Caps Lock off",
	[USB2_KEYLOCK_CAPS] = " Num Lock off    Caps Lock on",
	[USB2_KEYLOCK_NUM | USB2_KEYLOCK_CAPS] = " Num Lock on    Caps Lock on"
};
static const char *const DeviceNames[PAGE_COUNT] =
{
	[PAGE_AUDIO] = AUDIO_DEVICE_NAME,
	[PAGE_BLUETOOTH] = BLUETOOTH2_NAME,
	[PAGE_ETHERNET] = USB2_ETH_DEVICE,
	[PAGE_PARALLEL] = USB2_PARALLEL_DEVICE,
	[PAGE_PRINTER] = USB2_PRINTER_DEVICE,
	[PAGE_SERIAL] = USB2_SERIAL_DEVICE,
	[PAGE_VIDEO] = "usb2video.device"
};

static const U32 UnitPages[] =
{
	[USB2_DEFAULT_SERIAL] = PAGE_SERIAL,
	[USB2_DEFAULT_PARALLEL] = PAGE_PARALLEL,
	[USB2_DEFAULT_VIDEO] = PAGE_VIDEO,
	[USB2_DEFAULT_PRINTER] = PAGE_PRINTER,
	[USB2_DEFAULT_BLUETOOTH] = PAGE_BLUETOOTH
};

static const struct TagItem FixedHeight[] = { { CHILD_WeightedHeight, 0 }, { TAG_END, 0 } };

// --

static void
ShowError( struct Manager *manager, const char *message )
{
	struct EasyStruct request;

	request.es_StructSize = sizeof( request );
	request.es_Flags = 0;
	request.es_Title = "USB2Prefs";
	request.es_TextFormat = message;
	request.es_GadgetFormat = "OK";

	EasyRequestArgs( manager->Window, & request, NULL, NULL );
}

// --

static void
LoadDefaults( struct Manager *manager )
{
	struct USB2Prefs prefs;
	struct PrefsPage *page;

	char legacy[AUDIO_ENDPOINT_ID_SIZE + 1];
	const char *values[2];
	S32 length;
	S32 unit;
	U32 index;

	manager->NumLock = USB2_ReadNumLock( IDOS );

	manager->CapsLock = USB2_ReadCapsLock( IDOS );

	if ( ! USB2_ReadPrefs( IDOS, & prefs ) )
	{
		length = GetVar( AUDIO_DEFAULT_VAR, legacy, sizeof( legacy ), GVF_GLOBAL_ONLY );

		if ( ( length > 0 ) && ( length < AUDIO_ENDPOINT_ID_SIZE ) )
		{
			legacy[length] = 0;

			strcpy( prefs.Audio, legacy );
		}
	}

	for( index = 0; index < USB2_DEFAULT_COUNT; index++ )
	{
		page = & manager->Pages[UnitPages[index]];
		unit = prefs.Units[index];

		if ( unit >= 0 )
		{
			page->Mode = MODE_CUSTOM;

			snprintf( page->Value, sizeof( page->Value ), "%ld", (long) unit );
		}
		else
		{
			page->Mode = ( unit == USB2_UNIT_FIRST ) ? MODE_FIRST : MODE_AUTO;
		}
	}

	values[0] = prefs.Audio;
	values[1] = prefs.Ethernet;

	for( index = 0; index < 2; index++ )
	{
		page = & manager->Pages[index ? PAGE_ETHERNET : PAGE_AUDIO];

		if ( strcmp( values[index], USB2_PREF_AUTO ) && values[index][0] )
		{
			if ( ! strcmp( values[index], USB2_PREF_FIRST ) )
			{
				page->Mode = MODE_FIRST;
			}
			else
			{
				page->Mode = MODE_CUSTOM;

				strcpy( page->Value, values[index] );
			}
		}
	}
}

// --

static const char *
PreferenceValue( const struct PrefsPage *page, const char *automatic, const char *first )
{
	if ( page->Mode == MODE_FIRST )
	{
		return ( first );
	}

	return ( ( page->Mode == MODE_CUSTOM ) ? page->Value : automatic );
}

// --

static S32
StoreLockMode( struct Manager *manager, const char *name, U32 tag, U32 mode, U32 previous, S32 save, S32 *pending )
{
	char value;

	value = '0' + mode;

	if ( ! SetVar( name, & value, 1, GVF_GLOBAL_ONLY | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, "Could not store the keyboard preferences." );

		return ( FALSE );
	}

	if ( ( manager->KeyboardStack ) &&
		( manager->KeyboardStack->USB2_Attr_Set( 0, tag, & mode, sizeof( mode ) ) == sizeof( mode ) ) )
	{
		return ( TRUE );
	}

	if ( ( mode ) || ( mode != previous ) )
	{
		*pending = TRUE;
	}

	return ( TRUE );
}

// --

static S32
ApplyKeyboardPrefs( struct Manager *manager, S32 save )
{
	ULONG numLock;
	ULONG capsLock;
	S32 pending;

	if ( ( ! GetAttr( CHOOSER_Selected, manager->NumLockChooser, & numLock ) ) ||
		( numLock >= USB2_NUMLOCK_COUNT ) ||
		( ! GetAttr( CHOOSER_Selected, manager->CapsLockChooser, & capsLock ) ) ||
		( capsLock >= USB2_CAPSLOCK_COUNT ) )
	{
		ShowError( manager, "Could not read the keyboard choices." );

		return ( FALSE );
	}

	pending = FALSE;

	if ( ( ! StoreLockMode( manager, USB2_NUMLOCK_VAR, USB2Tag_Attr_NumLockMode, numLock, manager->NumLock, save, & pending ) ) ||
		( ! StoreLockMode( manager, USB2_CAPSLOCK_VAR, USB2Tag_Attr_CapsLockMode, capsLock, manager->CapsLock, save, & pending ) ) )
	{
		return ( FALSE );
	}

	if ( pending )
	{
		ShowError( manager, "The keyboard choices were stored. Install the matching USB2 stack to apply them." );
	}

	return ( TRUE );
}

// --

static S32
ApplyDefaults( struct Manager *manager, S32 save )
{
	char text[USB2_PREFS_TEXT_SIZE];
	const char *units[USB2_DEFAULT_COUNT];
	const char *audio;
	const char *ethernet;
	U32 index;
	S32 length;
	S32 wifi;

	for( index = 0; index < PAGE_COUNT; index++ )
	{
		if ( ( DeviceNames[index] ) && ( manager->Pages[index].Mode == MODE_CUSTOM ) &&
			( ! manager->Pages[index].Value[0] ) )
		{
			snprintf( text, sizeof( text ), "Choose a custom device on the %s page.", SectionNames[index] );

			ShowError( manager, text );

			return ( FALSE );
		}
	}

	for( index = 0; index < USB2_DEFAULT_COUNT; index++ )
	{
		units[index] = PreferenceValue( & manager->Pages[UnitPages[index]], "-1", "-2" );
	}

	audio = PreferenceValue( & manager->Pages[PAGE_AUDIO], USB2_PREF_AUTO, USB2_PREF_FIRST );

	ethernet = PreferenceValue( & manager->Pages[PAGE_ETHERNET], USB2_PREF_AUTO, USB2_PREF_FIRST );

	length = snprintf( text, sizeof( text ), "%s %s %s %s %s %s %s",
		units[0], units[1], units[2], units[3], units[4], audio, ethernet );

	if ( ( length <= 0 ) || ( (U32) length >= sizeof( text ) ) )
	{
		ShowError( manager, "Could not format USB2 preferences." );

		return ( FALSE );
	}

	wifi = USB2WIFI_MISSING;

	if ( ( manager->WiFiPanel ) && ( manager->WiFiVisited ) )
	{
		wifi = manager->WiFi->ApplyProfilePanel( manager->WiFiPanel, manager->Window, save );

		if ( wifi == USB2WIFI_ERROR )
		{
			return ( FALSE );
		}
	}

	if ( ! SetVar( USB2_PREFS_VAR, text, length, GVF_GLOBAL_ONLY | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, ( wifi == USB2WIFI_OK ) ?
			"Wi-Fi profiles were stored, but the USB device defaults could not be written." :
			"Could not store USB2 preferences." );

		return ( FALSE );
	}

	return ( ApplyKeyboardPrefs( manager, save ) );
}

// --

static void
OpenWiFi( struct Manager *manager )
{
	manager->WiFiBase = OpenLibrary( USB2WIFI_NAME, USB2WIFI_VERSION );

	if ( ( manager->WiFiBase ) && ( ( manager->WiFiBase->lib_Version > USB2WIFI_VERSION ) ||
		( manager->WiFiBase->lib_Revision >= USB2WIFI_PANEL_REVISION ) ) )
	{
		manager->WiFi = (PTR) GetInterface( manager->WiFiBase, "main", 1, NULL );
	}
}

// --

static Object *
AddChild( Object *layout, Object *child, const struct TagItem *tags )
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

static Object *
Button( struct Manager *manager, U32 id, const char *text )
{
	return ( NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_ID, id, GA_RelVerify, TRUE, GA_Text, text, GA_Underscore, '_', TAG_END ) );
}

// --

static void
FormatButton( struct PrefsPage *page, U32 type )
{
	if ( ! page->Value[0] )
	{
		strcpy( page->ButtonText, "Select..." );
	}
	else if ( ( type == PAGE_AUDIO ) || ( type == PAGE_ETHERNET ) )
	{
		snprintf( page->ButtonText, sizeof( page->ButtonText ), "%.36s", page->Value );
	}
	else
	{
		snprintf( page->ButtonText, sizeof( page->ButtonText ), "Unit %.6s", page->Value );
	}
}

// --

static Object *
AddField( struct Manager *manager, Object *group, Object *gadget, const char *caption )
{
	struct TagItem tags[3];
	Object *label;

	if ( ! gadget )
	{
		return ( NULL );
	}

	label = NewObject( manager->Classes[CLASS_LABEL], NULL, LABEL_Text, caption, TAG_END );

	if ( ! label )
	{
		DisposeObject( gadget );

		return ( NULL );
	}

	tags[0].ti_Tag = CHILD_Label;
	tags[0].ti_Data = (Tag) label;
	tags[1].ti_Tag = CHILD_WeightedHeight;
	tags[1].ti_Data = 0;
	tags[2].ti_Tag = TAG_END;
	tags[2].ti_Data = 0;

	if ( ! AddChild( group, gadget, tags ) )
	{
		DisposeObject( label );

		return ( NULL );
	}

	return ( gadget );
}

// --

static Object *
BuildDefaultPage( struct Manager *manager, U32 type )
{
	struct PrefsPage *page;
	Object *layout;
	Object *group;
	Object *custom;

	page = & manager->Pages[type];

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	group = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
		LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, DefaultGroupTitles[type], TAG_END ), FixedHeight );

	if ( ! group )
	{
		goto failed;
	}

	page->UnitChooser = AddField( manager, group, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_DEFAULT, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, Modes, CHOOSER_Selected, page->Mode, TAG_END ), "Unit" );

	FormatButton( page, type );

	custom = NewObject( manager->Classes[CLASS_BUTTON], NULL, GA_ID, GADGET_CUSTOM,
		GA_RelVerify, TRUE, GA_Text, page->ButtonText, GA_Disabled, page->Mode != MODE_CUSTOM, TAG_END );

	page->Custom = AddField( manager, group, custom, "Custom" );

	if ( ( ! page->UnitChooser ) || ( ! page->Custom ) ||
		( ! AddChild( layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
			GA_Text, "", GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE,
			BUTTON_Transparent, TRUE, TAG_END ), NULL ) ) )
	{
		goto failed;
	}

	return ( layout );

failed:
	DisposeObject( layout );

	return ( NULL );
}

// --

static Object *
BuildEthernetPage( struct Manager *manager, Object *defaults )
{
	Object *layout;

	const char *status;
	S32 nested;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, TAG_END );

	if ( ! layout )
	{
		DisposeObject( defaults );

		return ( NULL );
	}

	nested = ( manager->WiFi ) && ( ( manager->WiFiBase->lib_Version > USB2WIFI_VERSION ) ||
		( manager->WiFiBase->lib_Revision >= USB2WIFI_DEFAULT_TAB_REVISION ) );

	if ( nested )
	{
		manager->WiFiPanel = manager->WiFi->AddProfilePanelWithDefaults( layout, defaults, GADGET_WIFI_PANEL );

		if ( manager->WiFiPanel )
		{
			return ( layout );
		}

		defaults = BuildDefaultPage( manager, PAGE_ETHERNET );
	}

	if ( ! AddChild( layout, defaults, FixedHeight ) )
	{
		goto failed;
	}

	if ( ( manager->WiFi ) && ( ! nested ) )
	{
		manager->WiFiPanel = manager->WiFi->AddProfilePanel( layout, GADGET_WIFI_PANEL );

		if ( manager->WiFiPanel )
		{
			return ( layout );
		}
	}

	status = manager->WiFi ? "Could not load Wi-Fi profiles" : "Wi-Fi profiles require usb2wifi.library 1.47";

	if ( ! AddChild( layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_Text, status, GA_Disabled, TRUE, TAG_END ), FixedHeight ) )
	{
		goto failed;
	}

	return ( layout );

failed:
	DisposeObject( layout );

	return ( NULL );
}

// --

static Object *
BuildKeyboardPage( struct Manager *manager )
{
	Object *layout;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	manager->NumLockChooser = AddField( manager, layout, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_NUMLOCK, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
		CHOOSER_LabelArray, NumLockModes, CHOOSER_Selected, manager->NumLock, TAG_END ), "Num Lock" );

	manager->CapsLockChooser = AddField( manager, layout, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_CAPSLOCK, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
		CHOOSER_LabelArray, CapsLockModes, CHOOSER_Selected, manager->CapsLock, TAG_END ), "Caps Lock" );

	manager->LockStatus = AddField( manager, layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_Text, " Unavailable", GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE,
		BUTTON_Justification, BCJ_LEFT, TAG_END ), "Current state" );

	if ( ( ! manager->NumLockChooser ) || ( ! manager->CapsLockChooser ) || ( ! manager->LockStatus ) ||
		( ! AddChild( layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
			GA_Text, "", GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE,
			BUTTON_Transparent, TRUE, TAG_END ), NULL ) ) )
	{
		DisposeObject( layout );

		return ( NULL );
	}

	return ( layout );
}

// --

static Object *
BuildPages( struct Manager *manager )
{
	struct TagItem tags[PAGE_COUNT + 1];
	Object *pages;
	Object *child;

	U32 index;

	for( index = 0; index < PAGE_COUNT; index++ )
	{
		child = ( index == PAGE_KEYBOARD ) ? BuildKeyboardPage( manager ) : BuildDefaultPage( manager, index );

		if ( ( child ) && ( index == PAGE_ETHERNET ) )
		{
			child = BuildEthernetPage( manager, child );
		}

		if ( ! child )
		{
			goto failed;
		}

		tags[index].ti_Tag = PAGE_Add;
		tags[index].ti_Data = (Tag) child;
	}

	tags[index].ti_Tag = TAG_END;
	tags[index].ti_Data = 0;

	pages = NewObjectA( manager->PageClass, NULL, tags );

	if ( ! pages )
	{
		goto failed;
	}

	return ( pages );

failed:
	while( index )
	{
		index--;

		DisposeObject( (PTR) tags[index].ti_Data );
	}

	return ( NULL );
}

// --

static Object *
BuildSections( struct Manager *manager )
{
	struct Node *node;

	U32 index;

	for( index = 0; index < PAGE_COUNT; index++ )
	{
		node = manager->ListBrowser->AllocListBrowserNode( 1,
			LBNA_Column, 0, LBNCA_Text, SectionNames[index], TAG_END );

		if ( ! node )
		{
			return ( NULL );
		}

		AddTail( & manager->SectionRows, node );
	}

	return ( NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_ID, GADGET_SECTIONS, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		LISTBROWSER_Labels, & manager->SectionRows, LISTBROWSER_Selected, PAGE_AUDIO,
		LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_AutoFit, TRUE,
		LISTBROWSER_VerticalProp, FALSE, LISTBROWSER_VertSeparators, FALSE,
		LISTBROWSER_MinVisible, PAGE_COUNT, TAG_END ) );
}

// --

static S32
OpenManagerWindow( struct Manager *manager )
{
	Object *layout;
	Object *body;
	Object *footer;

	static const struct TagItem sectionSize[] = {
		{ CHILD_MinWidth, 104 }, { CHILD_WeightedWidth, 0 }, { TAG_END, 0 }
	};

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( FALSE );
	}

	body = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_SpaceInner, TRUE,
		LAYOUT_InnerSpacing, 8, TAG_END ), NULL );

	if ( ! body )
	{
		goto failed;
	}

	manager->Sections = AddChild( body, BuildSections( manager ), sectionSize );

	manager->PageGroup = AddChild( body, BuildPages( manager ), NULL );

	footer = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_EvenSize, TRUE,
		LAYOUT_SpaceInner, TRUE, LAYOUT_InnerSpacing, 12, TAG_END ), FixedHeight );

	if ( ( ! manager->Sections ) || ( ! manager->PageGroup ) || ( ! footer ) ||
		( ! AddChild( footer, Button( manager, GADGET_SAVE, "_Save" ), NULL ) ) ||
		( ! AddChild( footer, Button( manager, GADGET_USE, "_Use" ), NULL ) ) ||
		( ! AddChild( footer, Button( manager, GADGET_CANCEL, "_Cancel" ), NULL ) ) )
	{
		goto failed;
	}

	manager->Object = NewObject( manager->Classes[CLASS_WINDOW], NULL,
		WA_Title, "USB2Prefs", WA_Width, 720, WA_AutoAdjust, TRUE, WA_Activate, TRUE,
		WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SizeGadget, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_RAWKEY,
		WINDOW_Position, WPOS_CENTERSCREEN, TAG_END );

	if ( ! manager->Object )
	{
		goto failed;
	}

	SetAttrs( manager->Object, WINDOW_Layout, layout, TAG_END );

	manager->Window = (PTR) IDoMethod( manager->Object, WM_OPEN, NULL );

	return ( manager->Window != NULL );

failed:
	DisposeObject( layout );

	return ( FALSE );
}

// --

static PTR
ReadChoices( struct Manager *manager, U32 type, U32 *count )
{
	struct IOStdReq *io;

	PTR entries;
	ULONG query_unit;
	U32 size;
	U32 stride;
	S32 error;

	io = manager->IO;
	entries = NULL;
	*count = 0;
	query_unit = USB2_PORT_BACKEND_UNIT;
	stride = sizeof( struct USB2UnitInfo );

	if ( ( type == PAGE_AUDIO ) || ( type == PAGE_VIDEO ) )
	{
		query_unit = USB2_MEDIA_QUERY_UNIT;
	}
	else if ( type == PAGE_BLUETOOTH )
	{
		query_unit = 0;
	}
	else if ( type == PAGE_ETHERNET )
	{
		query_unit = USB2_ETH_BACKEND_UNIT;
	}

	if ( OpenDevice( DeviceNames[type], query_unit, (PTR) io, 0 ) )
	{
		return ( NULL );
	}

	io->io_Command = USB2_CMD_ENUM_UNITS;
	io->io_Offset = USB2_UNIT_LIST_VERSION;

	if ( type == PAGE_AUDIO )
	{
		io->io_Command = AUDIO_CMD_ENUM_ENDPOINTS;
		io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION;
		stride = sizeof( struct AudioEndpoint );
	}
	else if ( type == PAGE_ETHERNET )
	{
		io->io_Command = USB2_ETH_CMD_ENUM_ADAPTERS;
		io->io_Offset = USB2_ETH_ADAPTER_LIST_VERSION;
		stride = sizeof( struct USB2EthAdapterEntry );
	}

	io->io_Length = 0;
	io->io_Actual = 0;
	io->io_Data = NULL;

	error = DoIO( (PTR) io );

	if ( ( type == PAGE_AUDIO ) && ( error == IOERR_NOCMD ) )
	{
		io->io_Offset = AUDIO_ENDPOINT_VERSION;

		error = DoIO( (PTR) io );
	}

	size = io->io_Actual;

	if ( ( error == IOERR_BADLENGTH ) && ( size ) && ( size % stride == 0 ) &&
		( size / stride <= USB2_DEFAULT_UNIT ) )
	{
		entries = AllocVecTags( size, TAG_END );

		if ( entries )
		{
			io->io_Data = entries;
			io->io_Length = size;

			error = DoIO( (PTR) io );

			if ( ( ! error ) && ( io->io_Actual <= size ) && ( io->io_Actual % stride == 0 ) )
			{
				*count = io->io_Actual / stride;
			}
		}
	}

	CloseDevice( (PTR) io );

	return ( entries );
}

// --

static S32
FormatChoice( struct PickerItem *item, char *text, U32 size, const void *entries, U32 index, U32 type )
{
	const struct AudioEndpoint *audio;
	const struct USB2EthAdapterEntry *ethernet;
	const struct USB2UnitInfo *unit;

	if ( type == PAGE_AUDIO )
	{
		audio = & ((const struct AudioEndpoint *) entries)[index];

		if ( ( audio->Direction != AUDIO_ENDPOINT_OUTPUT ) || ( ! audio->ID[0] ) ||
			( ! AudioPCM_SampleBytes( audio->DefaultFormat.Encoding ) ) ||
			( ( audio->DefaultFormat.Channels != 1 ) && ( audio->DefaultFormat.Channels != 2 ) ) )
		{
			return ( FALSE );
		}

		strcpy( item->Value, audio->ID );

		snprintf( text, size, "%s, unit %lu%s", audio->Name, (unsigned long) audio->LegacyUnit,
			( audio->Flags & AUDIO_ENDPOINT_BUSY ) ? " (busy)" : "" );
	}
	else if ( type == PAGE_ETHERNET )
	{
		ethernet = & ((const struct USB2EthAdapterEntry *) entries)[index];

		if ( ( ! ethernet->Info.Driver[0] ) || ( strchr( ethernet->Info.Driver, ' ' ) ) )
		{
			return ( FALSE );
		}

		strcpy( item->Value, ethernet->Info.Driver );

		snprintf( text, size, "%s (%s)",
			ethernet->Info.Title[0] ? ethernet->Info.Title : "Ethernet", ethernet->Info.Driver );
	}
	else
	{
		unit = & ((const struct USB2UnitInfo *) entries)[index];

		if ( unit->Number > USB2_MAX_DEFAULT_UNIT )
		{
			return ( FALSE );
		}

		snprintf( item->Value, sizeof( item->Value ), "%lu", (unsigned long) unit->Number );

		snprintf( text, size, "Unit %lu%s", (unsigned long) unit->Number,
			( unit->Flags & USB2_UNIT_BUSY ) ? " (busy)" : "" );
	}

	return ( TRUE );
}

// --

static S32
RunPicker( struct Manager *manager, Object *object, Object *browser, char *value )
{
	struct Node *node;
	struct PickerItem *item;

	ULONG mask;
	ULONG event;
	ULONG data;
	U16 code;

	mask = 0;

	GetAttr( WINDOW_SigMask, object, & mask );

	while( ( mask ) && ( ! ( Wait( mask | SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) ) )
	{
		while( ( event = IDoMethod( object, WM_HANDLEINPUT, & code ) ) != WMHI_LASTMSG )
		{
			if ( ( ( event & WMHI_CLASSMASK ) == WMHI_CLOSEWINDOW ) ||
				( ( ( event & WMHI_CLASSMASK ) == WMHI_RAWKEY ) && ( code == 0x45 ) ) ||
				( ( event & ( WMHI_CLASSMASK | WMHI_GADGETMASK ) ) == ( WMHI_GADGETUP | GADGET_PICK_CANCEL ) ) )
			{
				return ( FALSE );
			}

			if ( ( event & ( WMHI_CLASSMASK | WMHI_GADGETMASK ) ) == ( WMHI_GADGETUP | GADGET_PICK ) )
			{
				data = 0;

				GetAttr( LISTBROWSER_SelectedNode, browser, & data );

				node = (PTR) data;

				if ( node )
				{
					manager->ListBrowser->GetListBrowserNodeAttrs( node, LBNA_UserData, & data, TAG_END );

					item = (PTR) data;

					strcpy( value, item->Value );

					return ( TRUE );
				}
			}
		}
	}

	return ( FALSE );
}

// --

static void
PickDevice( struct Manager *manager, U32 type )
{
	struct PrefsPage *page;
	struct PickerItem *items;
	struct List rows;
	Object *object;
	Object *layout;
	Object *browser;
	Object *footer;

	PTR entries;
	char text[2 * USB2_PREF_SELECTOR_SIZE + 32];
	U32 count;
	U32 used;
	U32 index;
	U32 previous;
	S32 selected;

	page = & manager->Pages[type];

	if ( page->Mode != MODE_CUSTOM )
	{
		return;
	}

	object = NULL;
	layout = NULL;
	items = NULL;
	used = 0;
	selected = -1;

	NewList( & rows );

	entries = ReadChoices( manager, type, & count );

	if ( ! count )
	{
		ShowError( manager, "No selectable devices are available. Connect a device and reopen the list." );

		goto done;
	}

	items = AllocVecTags( count * sizeof( *items ), TAG_END );

	if ( ! items )
	{
		goto done;
	}

	for( index = 0; index < count; index++ )
	{
		if ( ! FormatChoice( & items[used], text, sizeof( text ), entries, index, type ) )
		{
			continue;
		}

		if ( type == PAGE_ETHERNET )
		{
			for( previous = 0; previous < used; previous++ )
			{
				if ( ! strcasecmp( items[previous].Value, items[used].Value ) )
				{
					break;
				}
			}

			if ( previous < used )
			{
				continue;
			}
		}

		items[used].Node = manager->ListBrowser->AllocListBrowserNode( 1, LBNA_UserData, & items[used],
			LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, text, TAG_END );

		if ( ! items[used].Node )
		{
			break;
		}

		AddTail( & rows, items[used].Node );

		if ( ( selected < 0 ) && ( ! strcmp( page->Value, items[used].Value ) ) )
		{
			selected = used;
		}

		used++;
	}

	if ( ! used )
	{
		ShowError( manager, "No selectable devices are available." );

		goto done;
	}

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		goto done;
	}

	browser = AddChild( layout, NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_RelVerify, TRUE, LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_Labels, & rows,
		LISTBROWSER_Selected, selected < 0 ? 0 : selected, LISTBROWSER_MinVisible, 5, TAG_END ), NULL );

	footer = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_EvenSize, TRUE, TAG_END ), FixedHeight );

	if ( ( ! browser ) || ( ! footer ) || ( ! AddChild( footer, Button( manager, GADGET_PICK, "_Select" ), NULL ) ) ||
		( ! AddChild( footer, Button( manager, GADGET_PICK_CANCEL, "_Cancel" ), NULL ) ) )
	{
		goto done;
	}

	object = NewObject( manager->Classes[CLASS_WINDOW], NULL, WA_Title, SectionNames[type],
		WA_Width, 480, WA_AutoAdjust, TRUE, WA_Activate, TRUE, WA_DragBar, TRUE, WA_CloseGadget, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_RAWKEY,
		WINDOW_Position, WPOS_CENTERSCREEN, TAG_END );

	if ( ! object )
	{
		goto done;
	}

	SetAttrs( object, WINDOW_Layout, layout, TAG_END );

	layout = NULL;

	if ( ( IDoMethod( object, WM_OPEN, NULL ) ) && ( RunPicker( manager, object, browser, page->Value ) ) )
	{
		FormatButton( page, type );

		RefreshSetGadgetAttrs( (struct Gadget *) page->Custom, manager->Window, NULL,
			GA_Text, page->ButtonText, TAG_END );
	}

done:
	if ( object )
	{
		DisposeObject( object );
	}

	if ( layout )
	{
		DisposeObject( layout );
	}

	manager->ListBrowser->FreeListBrowserList( & rows );

	FreeVec( items );

	FreeVec( entries );
}

// --

static void
SelectMode( struct Manager *manager, U32 type )
{
	struct PrefsPage *page;

	ULONG mode;

	page = & manager->Pages[type];

	if ( ( ! GetAttr( CHOOSER_Selected, page->UnitChooser, & mode ) ) || ( mode >= MODE_COUNT ) )
	{
		return;
	}

	page->Mode = mode;

	RefreshSetGadgetAttrs( (struct Gadget *) page->Custom, manager->Window, NULL,
		GA_Disabled, page->Mode != MODE_CUSTOM, TAG_END );
}

// --

static void
UpdateLockStatus( struct Manager *manager )
{
	const char *text;
	U32 locks;

	if ( ! manager->KeyboardStack )
	{
		return;
	}

	if ( manager->KeyboardStack->USB2_Attr_Get( 0, USB2Tag_Attr_KeyboardLocks, & locks, sizeof( locks ) ) == sizeof( locks ) )
	{
		locks &= USB2_KEYLOCK_NUM | USB2_KEYLOCK_CAPS;
		text = LockStates[locks];
	}
	else
	{
		locks = ~0U;
		text = " Unavailable";
	}

	if ( locks != manager->KeyboardLocks )
	{
		manager->KeyboardLocks = locks;

		RefreshSetGadgetAttrs( (struct Gadget *) manager->LockStatus, manager->Window, NULL, GA_Text, text, TAG_END );
	}
}

// --

static void
OpenKeyboardStack( struct Manager *manager )
{
	struct IORequest *request;

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_ReplyPort, manager->Port,
		ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return;
	}

	if ( OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		FreeSysObject( ASOT_IOREQUEST, request );

		return;
	}

	manager->KeyboardIO = request;

	manager->KeyboardStack = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );
}

// --

static void
ScheduleLockTimer( struct TimeRequest *timer )
{
	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Request.io_Flags = 0;
	timer->Time.Seconds = 0;
	timer->Time.Microseconds = 250000;

	SendIO( & timer->Request );
}

// --

static void
OpenLockTimer( struct Manager *manager )
{
	struct TimeRequest *timer;

	if ( ! manager->KeyboardStack )
	{
		return;
	}

	manager->LockTimerPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! manager->LockTimerPort )
	{
		return;
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_ReplyPort, manager->LockTimerPort,
		ASOIOR_Size, sizeof( *timer ), TAG_END );

	if ( ! timer )
	{
		return;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer->Request, 0 ) )
	{
		FreeSysObject( ASOT_IOREQUEST, timer );

		return;
	}

	manager->LockTimer = timer;

	ScheduleLockTimer( timer );
}

// --

static void
CloseLockTimer( struct Manager *manager )
{
	struct IORequest *request;

	if ( manager->LockTimer )
	{
		request = & manager->LockTimer->Request;

		if ( ! CheckIO( request ) )
		{
			AbortIO( request );
		}

		WaitIO( request );

		CloseDevice( request );

		FreeSysObject( ASOT_IOREQUEST, manager->LockTimer );
	}

	if ( manager->LockTimerPort )
	{
		FreeSysObject( ASOT_PORT, manager->LockTimerPort );
	}
}

// --

static void
SelectPage( struct Manager *manager )
{
	ULONG selected;

	if ( ( ! GetAttr( LISTBROWSER_Selected, manager->Sections, & selected ) ) ||
		( selected >= PAGE_COUNT ) || ( selected == manager->ActivePage ) )
	{
		return;
	}

	manager->ActivePage = selected;

	if ( selected == PAGE_ETHERNET )
	{
		manager->WiFiVisited = TRUE;
	}

	SetGadgetAttrs( (struct Gadget *) manager->PageGroup, manager->Window, NULL,
		PAGE_Current, selected, TAG_END );

	IDoMethod( manager->Object, WM_RETHINK );

	if ( selected == PAGE_KEYBOARD )
	{
		UpdateLockStatus( manager );
	}
}

// --

static void
RunWindow( struct Manager *manager )
{
	ULONG mask;
	ULONG timerMask;
	ULONG signals;
	ULONG event;
	ULONG type;
	U16 code;
	U32 gadget;

	mask = 0;
	timerMask = 0;

	GetAttr( WINDOW_SigMask, manager->Object, & mask );

	if ( ! mask )
	{
		return;
	}

	if ( manager->LockTimer )
	{
		timerMask = 1UL << manager->LockTimerPort->mp_SigBit;
	}

	for( ;; )
	{
		signals = Wait( mask | timerMask | SIGBREAKF_CTRL_C );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			return;
		}

		if ( ( signals & timerMask ) && ( GetMsg( manager->LockTimerPort ) ) )
		{
			if ( manager->ActivePage == PAGE_KEYBOARD )
			{
				UpdateLockStatus( manager );
			}

			ScheduleLockTimer( manager->LockTimer );
		}

		while( ( event = IDoMethod( manager->Object, WM_HANDLEINPUT, & code ) ) != WMHI_LASTMSG )
		{
			if ( ( ( event & WMHI_CLASSMASK ) == WMHI_CLOSEWINDOW ) ||
				( ( ( event & WMHI_CLASSMASK ) == WMHI_RAWKEY ) && ( code == 0x45 ) ) )
			{
				return;
			}

			if ( ( event & WMHI_CLASSMASK ) != WMHI_GADGETUP )
			{
				continue;
			}

			gadget = event & WMHI_GADGETMASK;

			if ( gadget == GADGET_SECTIONS )
			{
				SelectPage( manager );

				continue;
			}

			type = manager->ActivePage;

			if ( ( type == PAGE_ETHERNET ) && ( manager->WiFiPanel ) &&
				( gadget >= GADGET_WIFI_PANEL ) && ( gadget < GADGET_WIFI_PANEL + 16 ) )
			{
				manager->WiFi->HandleProfilePanel( manager->WiFiPanel, manager->Window, gadget );

				continue;
			}

			switch( gadget )
			{
				case GADGET_DEFAULT:
					if ( DeviceNames[type] )
					{
						SelectMode( manager, type );
					}
					break;

				case GADGET_CUSTOM:
					if ( DeviceNames[type] )
					{
						PickDevice( manager, type );
					}
					break;

				case GADGET_SAVE:
				case GADGET_USE:
					if ( ApplyDefaults( manager, gadget == GADGET_SAVE ) )
					{
						return;
					}
					break;

				case GADGET_CANCEL:
					return;
			}
		}
	}
}

// --

int
main( void )
{
	struct Manager manager;
	struct Library *intuition;
	struct LayoutIFace *layout;

	S32 result;
	U32 index;

	result = RETURN_FAIL;

	memset( & manager, 0, sizeof( manager ) );

	manager.KeyboardLocks = ~0U;

	NewList( & manager.SectionRows );

	intuition = OpenLibrary( "intuition.library", 50 );

	if ( ! intuition )
	{
		return ( result );
	}

	IIntuition = (PTR) GetInterface( intuition, "main", 1, NULL );

	if ( ! IIntuition )
	{
		goto done;
	}

	manager.Port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! manager.Port )
	{
		goto done;
	}

	manager.IO = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *manager.IO ),
		ASOIOR_ReplyPort, manager.Port, TAG_END );

	if ( ! manager.IO )
	{
		goto done;
	}

	for( index = 0; index < CLASS_COUNT; index++ )
	{
		manager.Bases[index] = OpenClass( ClassNames[index], 50, & manager.Classes[index] );

		if ( ! manager.Bases[index] )
		{
			Printf( "Could not open %s.\n", ClassNames[index] );

			goto done;
		}
	}

	manager.ListBrowser = (PTR) GetInterface( (PTR) manager.Bases[CLASS_LIST], "main", 1, NULL );

	layout = (PTR) GetInterface( (PTR) manager.Bases[CLASS_LAYOUT], "main", 1, NULL );

	if ( ! layout )
	{
		goto done;
	}

	manager.PageClass = layout->PAGE_GetClass();

	DropInterface( (PTR) layout );

	LoadDefaults( & manager );

	OpenWiFi( & manager );

	if ( ( manager.ListBrowser ) && ( manager.PageClass ) && ( OpenManagerWindow( & manager ) ) )
	{
		OpenKeyboardStack( & manager );

		OpenLockTimer( & manager );

		RunWindow( & manager );

		result = RETURN_OK;
	}

done:
	CloseLockTimer( & manager );

	if ( manager.KeyboardStack )
	{
		DropInterface( (PTR) manager.KeyboardStack );
	}

	if ( manager.KeyboardIO )
	{
		CloseDevice( manager.KeyboardIO );

		FreeSysObject( ASOT_IOREQUEST, manager.KeyboardIO );
	}

	if ( manager.Object )
	{
		DisposeObject( manager.Object );
	}

	if ( manager.WiFiPanel )
	{
		manager.WiFi->FreeProfilePanel( manager.WiFiPanel );
	}

	if ( manager.WiFi )
	{
		DropInterface( (PTR) manager.WiFi );
	}

	if ( manager.WiFiBase )
	{
		CloseLibrary( manager.WiFiBase );
	}

	if ( manager.ListBrowser )
	{
		manager.ListBrowser->FreeListBrowserList( & manager.SectionRows );

		DropInterface( (PTR) manager.ListBrowser );
	}

	for( index = CLASS_COUNT; index; index-- )
	{
		if ( manager.Bases[index - 1] )
		{
			CloseClass( manager.Bases[index - 1] );
		}
	}

	if ( manager.IO )
	{
		FreeSysObject( ASOT_IOREQUEST, manager.IO );
	}

	if ( manager.Port )
	{
		FreeSysObject( ASOT_PORT, manager.Port );
	}

	if ( IIntuition )
	{
		DropInterface( (PTR) IIntuition );
	}

	CloseLibrary( intuition );

	return ( result );
}

// --
