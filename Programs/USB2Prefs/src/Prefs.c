
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <classes/window.h>
#include <devices/timer.h>
#include <devices/usb2deviceprefs.h>
#include <devices/usb2defaults.h>
#include <devices/usb2pcm.h>
#include <libraries/usb2wifi.h>
#include <gadgets/button.h>
#include <gadgets/chooser.h>
#include <gadgets/clicktab.h>
#include <gadgets/getfile.h>
#include <gadgets/layout.h>
#include <gadgets/listbrowser.h>
#include <gadgets/string.h>
#include <gadgets/slider.h>
#include <images/bevel.h>
#include <images/label.h>
#include <interfaces/bluetooth2.h>
#include <interfaces/chooser.h>
#include <interfaces/layout.h>
#include <interfaces/listbrowser.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2media.h>
#include <interfaces/usb2eth.h>
#include <interfaces/usb2port.h>
#include <interfaces/wb.h>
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
	PAGE_NOTIFICATIONS,
	PAGE_PARALLEL,
	PAGE_PRINTER,
	PAGE_SERIAL,
	PAGE_STORAGE,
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
	NOTIFY_SOUND_OFF,
	NOTIFY_SOUND_BUILTIN,
	NOTIFY_SOUND_CUSTOM
};

enum
{
	CLASS_WINDOW,
	CLASS_LAYOUT,
	CLASS_LIST,
	CLASS_BUTTON,
	CLASS_CHOOSER,
	CLASS_LABEL,
	CLASS_STRING,
	CLASS_GETFILE,
	CLASS_CLICKTAB,
	CLASS_SLIDER,
	CLASS_COUNT
};

enum
{
	POLICY_TAB_DEFAULT,
	POLICY_TAB_OVERRIDES
};

enum
{
	QUIRK_DEFAULT,
	QUIRK_FORCE_OFF,
	QUIRK_FORCE_ON,
	QUIRK_FIELD_COUNT = 4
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
	GADGET_AUDIO_REFRESH,
	GADGET_AUDIO_UNIT_LEVEL,
	GADGET_AUDIO_UNIT_CHOICE = GADGET_AUDIO_UNIT_LEVEL + USB2_AHI_UNIT_COUNT,
	GADGET_NOTIFY_SOUND = GADGET_AUDIO_UNIT_CHOICE + USB2_AHI_UNIT_COUNT,
	GADGET_NOTIFY_FILE = GADGET_NOTIFY_SOUND + USB2_NOTIFY_EVENTS,
	GADGET_NOTIFY_LAST = GADGET_NOTIFY_FILE + USB2_NOTIFY_EVENTS - 1,
	GADGET_POLICY_TABS,
	GADGET_POLICY_DEVICE,
	GADGET_POLICY_FIRST,
	GADGET_POLICY_LAST = GADGET_POLICY_FIRST + 7,
	GADGET_POLICY_CONNECTED,
	GADGET_POLICY_ADD,
	GADGET_POLICY_REMOVE,
	GADGET_POLICY_DEFAULT_MOUNT,
	GADGET_POLICY_DEFAULT_END = GADGET_POLICY_DEFAULT_MOUNT + USB2_STORAGE_KIND_COUNT,
	GADGET_POLICY_DEFAULT_PROTOCOL = GADGET_POLICY_DEFAULT_END,
	GADGET_POLICY_DEFAULT_LINE,
	GADGET_POLICY_DEFAULT_LINE_LAST = GADGET_POLICY_DEFAULT_LINE + GADGET_POLICY_LAST - GADGET_POLICY_FIRST,
	GADGET_QUIRK_FIRST,
	GADGET_QUIRK_LAST = GADGET_QUIRK_FIRST + QUIRK_FIELD_COUNT - 1,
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

#define POLICY_DEVICE_LIMIT ( 2 * USB2_DEVICE_PREFS_MAX )
#define POLICY_STORAGE  USB2_DEVICE_MODEL_STORAGE
#define POLICY_SERIAL   USB2_DEVICE_MODEL_SERIAL
#define POLICY_PARALLEL USB2_DEVICE_MODEL_PARALLEL
#define POLICY_KEYBOARD USB2_DEVICE_MODEL_KEYBOARD

enum PolicyField
{
	POLICY_MOUNT,
	POLICY_BAUD,
	POLICY_PARITY,
	POLICY_STOPS,
	POLICY_BOOT,
	POLICY_BOT,
	POLICY_PARALLEL_MODE,
	POLICY_PARALLEL_HANDSHAKE,
	POLICY_FIELD_COUNT
};

struct PolicyDevice
{
	struct USB2UnitIdentity Identity;
	U32 Capabilities;
	S32 Connected;
	char ID[sizeof( "0000:0000" )];
	char Description[112];
	char Label[128];
};

struct PolicyPage
{
	Object *Tabs;
	struct List Devices;
	struct ColumnInfo *Columns;
	Object *Device;
	Object *Connected;
	Object *ID;
	Object *Comment;
	Object *Remove;
	Object *DefaultProtocol;
	Object *DefaultLine[POLICY_FIELD_COUNT];
	Object *DefaultMount[USB2_STORAGE_KIND_COUNT];
	Object *Controls[POLICY_FIELD_COUNT];
	const char *Labels[POLICY_DEVICE_LIMIT + 1];
	U8 Rows[POLICY_DEVICE_LIMIT];
	U8 ConnectedRows[USB2_DEVICE_PREFS_MAX];
	U32 ConnectedCount;
	U32 ConnectedSelection;
	U32 Count;
	U32 QuirkCount;
	U32 Selected;
	S32 RowsDirty;
};

struct QuirkPage
{
	struct USB2_MSDQuirkRule *Rules;
	struct USB2_MSDQuirkOverride *Edits;
	Object *Fields[QUIRK_FIELD_COUNT];
	U32 RuleCount;
	U32 EditCount;
};

struct AudioChoices
{
	struct List Labels[USB2_AHI_UNIT_COUNT];
	U32 Selected[USB2_AHI_UNIT_COUNT];
};

struct Manager
{
	struct ClassLibrary *Bases[CLASS_COUNT];
	struct IClass *Classes[CLASS_COUNT];
	struct ListBrowserIFace *ListBrowser;
	struct IClass *PageClass;
	struct MsgPort *Port;
	struct IOStdReq *IO;
	struct IORequest *USBStackIO;
	struct USB2IFace *USBStack;
	struct USB2_DevicePrefs *DevicePrefs;
	struct PolicyDevice *PolicyDevices;
	struct PolicyPage PolicyPages[PAGE_COUNT];
	struct QuirkPage Quirks;
	U32 PolicyDeviceCount;
	S32 DevicePrefsChanged;
	struct MsgPort *LockTimerPort;
	struct TimeRequest *LockTimer;
	struct Window *Window;
	struct Library *WiFiBase;
	struct USB2WiFiIFace *WiFi;
	struct USB2WiFiPanel *WiFiPanel;
	S32 WiFiVisited;
	struct PrefsPage Pages[PAGE_COUNT];
	struct List SectionRows;
	struct ChooserIFace *Chooser;
	struct AudioChoices *AudioChoices;
	struct List AudioRows;
	struct ColumnInfo *AudioColumns;
	struct AudioEndpoint *AudioEndpoints;
	struct USB2AudioUnitChoice AudioPresets[USB2_AHI_UNIT_COUNT];
	Object *Object;
	Object *Sections;
	Object *PageGroup;
	Object *NumLockChooser;
	Object *AudioList;
	Object *AudioUnitChooser[USB2_AHI_UNIT_COUNT];
	Object *AudioUnitSlider[USB2_AHI_UNIT_COUNT];
	Object *CapsLockChooser;
	Object *NotifySoundChooser[USB2_NOTIFY_EVENTS];
	Object *NotifyDesktopChooser[USB2_NOTIFY_EVENTS];
	Object *NotifySoundPath[USB2_NOTIFY_EVENTS];
	Object *LockStatus[2];
	U32 ActivePage;
	U32 AudioEndpointCount;
	U32 AudioRefreshTicks;
	U32 AudioVolume[USB2_AHI_UNIT_COUNT];
	U32 OriginalAudioVolume[USB2_AHI_UNIT_COUNT];
	BOOL AudioVolumeSupported;
	BOOL AudioPresetsLoaded;
	BOOL AudioPresetsChanged;
	U32 NumLock;
	U32 CapsLock;
	struct USB2_NotificationPrefs Notifications;
	U32 KeyboardLocks;
};

struct IntuitionIFace *IIntuition;

static const char Version[] __attribute__((used)) = "\0$VER: USB2Prefs 1.38 (17.12.2026)";
static const char *const ClassNames[] =
{
	"window.class",
	"gadgets/layout.gadget",
	"gadgets/listbrowser.gadget",
	"gadgets/button.gadget",
	"gadgets/chooser.gadget",
	"images/label.image",
	"gadgets/string.gadget",
	"gadgets/getfile.gadget",
	"gadgets/clicktab.gadget",
	"gadgets/slider.gadget"
};

static const char *const SectionNames[PAGE_COUNT] =
{
	[PAGE_AUDIO] = "Audio",
	[PAGE_BLUETOOTH] = "Bluetooth",
	[PAGE_ETHERNET] = "Ethernet",
	[PAGE_KEYBOARD] = "Keyboard",
	[PAGE_NOTIFICATIONS] = "Notifications",
	[PAGE_PARALLEL] = "Parallel",
	[PAGE_PRINTER] = "Printer",
	[PAGE_SERIAL] = "Serial",
	[PAGE_STORAGE] = "Storage",
	[PAGE_VIDEO] = "Video"
};

static const U32 VisiblePages[] =
{
	PAGE_AUDIO,
	PAGE_BLUETOOTH,
	PAGE_ETHERNET,
	PAGE_KEYBOARD,
	PAGE_NOTIFICATIONS,
	PAGE_PARALLEL,
	// PAGE_PRINTER,
	PAGE_SERIAL,
	PAGE_STORAGE,
	// PAGE_VIDEO,
};

enum
{
	VISIBLE_PAGE_COUNT = sizeof( VisiblePages ) / sizeof( VisiblePages[0] )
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
static const struct
{
	U32 Flag;
	const char *Off;
	const char *On;
	const char *Unavailable;
} LockStates[] = {
	{ USB2_KEYLOCK_NUM, "Num Lock: Off", "Num Lock: On", "Num Lock: Unavailable" },
	{ USB2_KEYLOCK_CAPS, "Caps Lock: Off", "Caps Lock: On", "Caps Lock: Unavailable" }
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

static const char *const MountModes[] = { "Use default", "Mount read-only", "Skip automount", "Mount read-write", NULL };
static const char *const DefaultMountModes[] = { "Automatic", "Mount read-only", "Skip automount", "Mount read-write", NULL };
static const char *const MediaNames[] = { "Hard disks", "Floppies", "CD-ROM and optical" };
static const char *const BaudModes[] = {
	"Use default", "1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200", "230400", NULL
};
static const U32 BaudRates[] = { 0, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400 };
static const char *const ParityModes[] = { "Use default", "None", "Odd", "Even", NULL };
static const char *const StopModes[] = { "Use default", "1", "2", NULL };
static const char *const ParallelModes[] = { "Use default", "Standard", "Fast", "Slow", NULL };
static const char *const HandshakeModes[] = { "Use default", "Standard", "ACK", NULL };
static const char *const DefaultBaudModes[] = {
	"Driver default", "1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200", "230400", NULL
};
static const char *const DefaultParityModes[] = { "Driver default", "None", "Odd", "Even", NULL };
static const char *const DefaultStopModes[] = { "Driver default", "1", "2", NULL };
static const char *const DefaultParallelModes[] = { "Driver default", "Standard", "Fast", "Slow", NULL };
static const char *const DefaultHandshakeModes[] = { "Driver default", "Standard", "ACK", NULL };
static const char *const *const DefaultLineModes[POLICY_FIELD_COUNT] = {
	[POLICY_BAUD] = DefaultBaudModes, [POLICY_PARITY] = DefaultParityModes, [POLICY_STOPS] = DefaultStopModes,
	[POLICY_PARALLEL_MODE] = DefaultParallelModes, [POLICY_PARALLEL_HANDSHAKE] = DefaultHandshakeModes
};
static const char *const BootModes[] = { "Use default", "Automatic", "Boot protocol", "Report protocol", NULL };
static const U8 BootFlags[] = { 0, USB2_COMPAT_AUTO_KEYBOARD, USB2_COMPAT_BOOT_KEYBOARD, USB2_COMPAT_REPORT_KEYBOARD };
static const char *const TransportModes[] = { "Use default", "Automatic", "Prefer Bulk-Only Transport", NULL };

static const struct
{
	U32 Page;
	U32 Capability;
	const char *Label;
	const char *const *Choices;
} PolicyFields[POLICY_FIELD_COUNT] = {
	[POLICY_MOUNT]  = { PAGE_STORAGE, POLICY_STORAGE, "Automount", MountModes },
	[POLICY_BAUD]   = { PAGE_SERIAL, POLICY_SERIAL, "Baud rate", BaudModes },
	[POLICY_PARITY] = { PAGE_SERIAL, POLICY_SERIAL, "Parity", ParityModes },
	[POLICY_STOPS]  = { PAGE_SERIAL, POLICY_SERIAL, "Stop bits", StopModes },
	[POLICY_BOOT]   = { PAGE_KEYBOARD, POLICY_KEYBOARD, "Keyboard protocol", BootModes },
	[POLICY_BOT]    = { PAGE_STORAGE, POLICY_STORAGE, "Storage transport", TransportModes },
	[POLICY_PARALLEL_MODE] = { PAGE_PARALLEL, POLICY_PARALLEL, "I/O mode", ParallelModes },
	[POLICY_PARALLEL_HANDSHAKE] = { PAGE_PARALLEL, POLICY_PARALLEL, "Handshake", HandshakeModes }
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

	USB2_ReadNotificationPrefs( IDOS, IExec, &manager->Notifications );

	if ( ! USB2_ReadPrefs( IDOS, & prefs ) )
	{
		length = USB2_GetEnv( IDOS, USB2_ENV( AUDIO_DEFAULT_VAR ), legacy, sizeof( legacy ), GVF_GLOBAL_ONLY );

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

static U32
PolicyCapabilities( struct USB2IFace *usb2, const struct USB2_Interface *ifc )
{
	U8 *config;
	U32 size;
	U32 remaining;
	U32 span;
	U32 result;

	if ( ( usb2->USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( ! size ) || ( size > 65535 ) )
	{
		return ( 0 );
	}

	config = AllocVecTags( size, TAG_END );

	if ( ! config )
	{
		return ( 0 );
	}

	result = 0;

	if ( usb2->USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, config, size ) == size )
	{
		for ( remaining = 0; size - remaining >= 2; remaining += span )
		{
			U8 *descriptor;

			descriptor = config + remaining;
			span = descriptor[0];

			if ( ( span < 2 ) || ( span > size - remaining ) )
			{
				break;
			}

			if ( ( span >= sizeof( struct USB2_Interface_Desc ) ) && ( descriptor[1] == DSCTYPE_Interface ) &&
				( descriptor[2] == ifc->IFC_Num ) )
			{
				if ( descriptor[5] == USBCLASS_Mass_Storage )
				{
					result |= POLICY_STORAGE;
				}
				else if ( ( descriptor[5] == USBCLASS_HID ) && ( descriptor[6] == 1 ) && ( descriptor[7] == 1 ) )
				{
					result |= POLICY_KEYBOARD;
				}
			}
		}
	}

	FreeVec( config );

	return ( result );
}

// --

static void
PolicyLabel( struct PolicyDevice *row, struct USB2IFace *usb2, USB2_ID id )
{
	const struct USB2UnitIdentity *identity;

	U8 descriptor[255];
	char product[42];
	U32 size;
	U32 index;
	U32 used;
	U32 prefix;

	identity = &row->Identity;
	snprintf( row->ID, sizeof( row->ID ), "%04x:%04x", (unsigned) identity->VendorID, (unsigned) identity->DeviceID );

	if ( ! USB2_HasUnitIdentity( identity ) )
	{
		strcpy( row->Label, row->ID );

		return;
	}

	product[0] = 0;
	used = 0;

	if ( usb2 )
	{
		size = usb2->USB2_Attr_Get( id, USB2Tag_Attr_ProductStr, descriptor, sizeof( descriptor ) );

		if ( ( size >= 4 ) && ( size <= sizeof( descriptor ) ) && ( descriptor[0] == size ) &&
			( ! ( size & 1 ) ) && ( descriptor[1] == DSCTYPE_String ) )
		{
			for ( index = 2; ( index < size ) && ( used < sizeof( product ) - 1 ); index += 2 )
			{
				product[used++] = ( ! descriptor[index + 1 ] && descriptor[index] >= 32 && descriptor[index] < 127 ) ?
					descriptor[index] : '?';
			}

			product[used] = 0;
		}
	}

	prefix = product[0] ? used + 2 : 0;

	used = snprintf( row->Description, sizeof( row->Description ), "%s%sif %u%s",
		product, product[0] ? "  " : "", (unsigned) identity->Interface, usb2 ? "" : " (disconnected)" );

	if ( identity->Port.Depth )
	{
		used += snprintf( row->Description + used, sizeof( row->Description ) - used, "  @%lx", (unsigned long) identity->Port.Controller );

		for ( index = 0; index < identity->Port.Depth; index++ )
		{
			used += snprintf( row->Description + used, sizeof( row->Description ) - used, ".%lu",
				(unsigned long) identity->Port.Ports[index] );
		}
	}

	snprintf( row->Label, sizeof( row->Label ), "%s%s%s %s",
		product, product[0] ? "  " : "", row->ID, row->Description + prefix );
}
// --

static int
ComparePolicyDevices( const void *left, const void *right )
{
	const struct PolicyDevice *a;
	const struct PolicyDevice *b;

	a = left;
	b = right;

	return ( strcasecmp( a->Label, b->Label ) );
}

// --

static PTR ReadChoices( struct Manager *manager, U32 type, S32 identities, U32 *count, BOOL *complete );

// --

static void
LoadConnectedPorts( struct Manager *manager, U32 type, U32 capability )
{
	const struct USB2PortUnitInfo *entry;
	struct USB2PortUnitInfo *units;
	struct PolicyDevice *row;

	U32 count;
	U32 index;

	units = ReadChoices( manager, type, TRUE, &count, NULL );

	for ( index = 0; ( index < count ) && ( manager->PolicyDeviceCount < USB2_DEVICE_PREFS_MAX ); index++ )
	{
		entry = &units[index];

		if ( ! USB2_HasUnitIdentity( &entry->Identity ) )
		{
			continue;
		}

		row = &manager->PolicyDevices[manager->PolicyDeviceCount++];
		row->Identity = entry->Identity;
		row->Capabilities = capability;
		row->Connected = TRUE;

		snprintf( row->ID, sizeof( row->ID ), "%04x:%04x",
			(unsigned) row->Identity.VendorID, (unsigned) row->Identity.DeviceID );

		snprintf( row->Description, sizeof( row->Description ), "Unit %lu%s",
			(unsigned long) entry->Unit.Number, ( entry->Unit.Flags & USB2_UNIT_BUSY ) ? " (busy)" : "" );

		snprintf( row->Label, sizeof( row->Label ), "%s  %s", row->ID, row->Description );
	}

	FreeVec( units );
}

// --

static void
LoadDevicePolicies( struct Manager *manager )
{
	struct USB2_DevicePrefs *prefs;
	struct USB2IFace *usb2;
	struct USB2_Interface ifc;
	struct USB2_Device_Desc descriptor;
	struct PolicyDevice *row;
	const struct USB2_DevicePreference *entry;

	U32 index;
	U32 candidate;
	U32 capabilities;

	usb2 = manager->USBStack;

	if ( ! usb2 )
	{
		return;
	}

	prefs = AllocVecTags( sizeof( *prefs ), AVT_Clear, 0, TAG_END );

	if ( ! prefs )
	{
		return;
	}

	if ( usb2->USB2_Attr_Get( 0, USB2Tag_Attr_DevicePrefs, prefs, sizeof( *prefs ) ) != sizeof( *prefs ) )
	{
		FreeVec( prefs );

		return;
	}

	manager->DevicePrefs = prefs;

	manager->PolicyDevices = AllocVecTags( POLICY_DEVICE_LIMIT * sizeof( *row ), AVT_Clear, 0, TAG_END );

	if ( ! manager->PolicyDevices )
	{
		return;
	}

	LoadConnectedPorts( manager, PAGE_SERIAL, POLICY_SERIAL );

	LoadConnectedPorts( manager, PAGE_PARALLEL, POLICY_PARALLEL );

	for ( candidate = 0; manager->PolicyDeviceCount < USB2_DEVICE_PREFS_MAX; candidate++ )
	{
		if ( usb2->USB2_Ifc_FindTags( USB2Tag_Find_SeeClaimed, TRUE, USB2Tag_Find_Index, candidate,
			USB2Tag_Find_Copy, &ifc, TAG_END ) != &ifc )
		{
			break;
		}

		capabilities = PolicyCapabilities( usb2, &ifc );

		if ( ( ! capabilities ) ||
			( usb2->USB2_Attr_Get( ifc.FKT_ID, USB2Tag_Attr_DeviceDesc, &descriptor, sizeof( descriptor ) ) != sizeof( descriptor ) ) )
		{
			continue;
		}

		row = &manager->PolicyDevices[manager->PolicyDeviceCount];
		row->Capabilities = capabilities;
		row->Identity.VendorID = LE_SWAP16( descriptor.VendorID );
		row->Identity.DeviceID = LE_SWAP16( descriptor.DeviceID );
		row->Identity.Interface = ifc.IFC_Num;

		USB2_ReadUnitIdentityAt( &row->Identity, usb2, ifc.FKT_ID );

		if ( USB2_HasUnitIdentity( &row->Identity ) )
		{
			row->Connected = TRUE;

			PolicyLabel( row, usb2, ifc.FKT_ID );

			manager->PolicyDeviceCount++;
		}
	}

	for ( candidate = 0; candidate < prefs->Count; candidate++ )
	{
		entry = &prefs->Entries[candidate];

		for ( index = 0; index < manager->PolicyDeviceCount; index++ )
		{
			if ( USB2_MatchUnitIdentity( &entry->Identity, &manager->PolicyDevices[index].Identity ) )
			{
				break;
			}
		}

		if ( index < manager->PolicyDeviceCount )
		{
			continue;
		}

		row = &manager->PolicyDevices[manager->PolicyDeviceCount++];
		row->Identity = entry->Identity;
		row->Capabilities = entry->ModelPages |
			( ( entry->Policy.Baud || entry->Policy.Parity || entry->Policy.StopBits ) ? POLICY_SERIAL : 0 ) |
			( ( entry->Policy.ParallelMode || entry->Policy.ParallelHandshake ) ? POLICY_PARALLEL : 0 ) |
			( ( entry->Policy.Mount || ( entry->Policy.Compatibility & USB2_COMPAT_STORAGE_MASK ) ) ? POLICY_STORAGE : 0 ) |
			( ( entry->Policy.Compatibility & USB2_COMPAT_KEYBOARD_MASK ) ? POLICY_KEYBOARD : 0 );

		PolicyLabel( row, NULL, 0 );
	}

	qsort( manager->PolicyDevices, manager->PolicyDeviceCount, sizeof( *row ), ComparePolicyDevices );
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

	if ( ! USB2_SetEnv( IDOS, name, & value, 1, GVF_GLOBAL_ONLY | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, "Could not store the keyboard preferences." );

		return ( FALSE );
	}

	if ( ( manager->USBStack ) &&
		( manager->USBStack->USB2_Attr_Set( 0, tag, & mode, sizeof( mode ) ) == sizeof( mode ) ) )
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

	if ( ( ! StoreLockMode( manager, USB2_ENV( USB2_NUMLOCK_VAR ), USB2Tag_Attr_NumLockMode, numLock, manager->NumLock, save, & pending ) ) ||
		( ! StoreLockMode( manager, USB2_ENV( USB2_CAPSLOCK_VAR ), USB2Tag_Attr_CapsLockMode, capsLock, manager->CapsLock, save, & pending ) ) )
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
ApplyDevicePolicies( struct Manager *manager, S32 save )
{
	struct USB2_DevicePrefs *prefs;

	U32 length;

	prefs = manager->DevicePrefs;

	if ( ( ! prefs ) || ( ( ! manager->DevicePrefsChanged ) && ( ! save ) ) )
	{
		return ( TRUE );
	}

	length = USB2_DevicePrefsSize( prefs->Count );

	if ( ! USB2_SetEnv( IDOS, USB2_ENV( USB2_DEVICE_PREFS_VAR ), (PTR) prefs, length, GVF_GLOBAL_ONLY | GVF_BINARY_VAR |
		( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, "Could not store the USB2 per-device settings." );

		return ( FALSE );
	}

	if ( manager->USBStack->USB2_Attr_Set( 0, USB2Tag_Attr_DevicePrefs, prefs, sizeof( *prefs ) ) != sizeof( *prefs ) )
	{
		ShowError( manager, "The per-device settings were written. USB2 could not apply them to this session." );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
ApplyNotifications( struct Manager *manager, S32 save )
{
	struct USB2_NotificationPrefs settings;

	ULONG sound;
	ULONG desktop;
	ULONG value;
	const char *path;
	size_t length;
	U32 event;
	S32 changed;

	memset( &settings, 0, sizeof( settings ) );

	for ( event = 0; event < USB2_NOTIFY_EVENTS; event++ )
	{
		if ( ( ! GetAttr( CHOOSER_Selected, manager->NotifySoundChooser[event], &sound ) ) ||
			( ! GetAttr( CHOOSER_Selected, manager->NotifyDesktopChooser[event], &desktop ) ) ||
			( sound > NOTIFY_SOUND_CUSTOM ) )
		{
			ShowError( manager, "Could not read the notification choices." );

			return ( FALSE );
		}

		settings.Mode[event] = ( sound != NOTIFY_SOUND_OFF ? USB2_NOTIFY_SOUND : 0 ) |
			( desktop ? USB2_NOTIFY_DESKTOP : 0 );

		if ( sound == NOTIFY_SOUND_BUILTIN )
		{
			continue;
		}

		value = 0;

		GetAttr( GETFILE_FullFile, manager->NotifySoundPath[event], &value );

		path = value ? (const char *) value : "";

		length = strlen( path );

		if ( sound == NOTIFY_SOUND_CUSTOM )
		{
			if ( ( ! length ) || ( ! *FilePart( path ) ) )
			{
				ShowError( manager, event == USB2_NOTIFY_ADDED ?
					"Choose a custom sound file for Device added." : "Choose a custom sound file for Device removed." );

				return ( FALSE );
			}

			if ( length >= sizeof( settings.SoundPath[event] ) )
			{
				ShowError( manager, "The notification sound path is too long." );

				return ( FALSE );
			}
		}

		if ( length < sizeof( settings.SoundPath[event] ) )
		{
			memcpy( settings.SoundPath[event], path, length + 1 );
		}
	}

	changed = ( memcmp( &settings, &manager->Notifications, sizeof( settings ) ) != 0 );

	if ( ( ! save ) && ( ! changed ) )
	{
		return ( TRUE );
	}

	if ( ! USB2_SetEnv( IDOS, USB2_ENV( USB2_NOTIFICATION_PREFS_VAR ), (PTR) &settings, sizeof( settings ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, "Could not store the USB2 notification preferences." );

		return ( FALSE );
	}

	if ( ( ! manager->USBStack ) || ( manager->USBStack->USB2_Attr_Set( 0, USB2Tag_Attr_NotificationPrefs,
		&settings, sizeof( settings ) ) != sizeof( settings ) ) )
	{
		if ( changed )
		{
			ShowError( manager, "The notification preferences were stored. Install the matching USB2 stack to apply them." );
		}
	}

	manager->Notifications = settings;

	return ( TRUE );
}

// --

static S32
ApplyQuirkOverrides( struct Manager *manager )
{
	struct QuirkPage *page;

	U32 bytes;

	page = &manager->Quirks;
	bytes = page->EditCount * sizeof( *page->Edits );

	if ( ! bytes )
	{
		return ( TRUE );
	}

	if ( manager->USBStack->USB2_Attr_Set( 0, USB2Tag_Attr_MSDQuirks, page->Edits, bytes ) != bytes )
	{
		ShowError( manager, "Could not apply the storage quirk changes." );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
SetAudioVolume( struct Manager *manager, U32 unit, U32 level, S32 save, U32 expected )
{
	struct USB2_AHIPlaybackControl settings;

	if ( ( ! save ) && ( level == manager->AudioVolume[unit] ) )
	{
		return ( TRUE );
	}

	settings.Level = level;
	settings.Save = save != 0;
	settings.Expected = expected;

	if ( manager->USBStack->USB2_Attr_Set( unit, USB2Tag_Attr_AHIUnitLevel, &settings, sizeof( settings ) ) != sizeof( settings ) )
	{
		ShowError( manager, "Could not apply the USB2 audio level." );

		return ( FALSE );
	}

	manager->AudioVolume[unit] = level;

	return ( TRUE );
}

// --

static S32
ApplyAudioVolume( struct Manager *manager, U32 unit, S32 save )
{
	ULONG level;

	if ( ! manager->AudioVolumeSupported )
	{
		return ( TRUE );
	}

	if ( ! GetAttr( SLIDER_Level, manager->AudioUnitSlider[unit], &level ) )
	{
		ShowError( manager, "Could not read the USB2 audio level." );

		return ( FALSE );
	}

	return ( SetAudioVolume( manager, unit, level, save, USB2_AHI_PLAYBACK_UNCONDITIONAL ) );
}

// --

static S32
ApplyAudioVolumes( struct Manager *manager, S32 save )
{
	U32 unit;

	for( unit = 0; unit < USB2_AHI_UNIT_COUNT; unit++ )
	{
		if ( ! ApplyAudioVolume( manager, unit, save ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static void
LoadAudioPresets( struct Manager *manager )
{
	manager->AudioPresetsLoaded = USB2_ReadAudioUnitChoices( IDOS, IExec, manager->AudioPresets, FALSE );

	if ( ! manager->AudioPresetsLoaded )
	{
		manager->AudioPresetsChanged = USB2_ReadAudioUnitChoices( IDOS, IExec, manager->AudioPresets, TRUE );
	}
}

// --

static S32
StoreAudioPresets( struct Manager *manager, S32 save )
{
	if ( ( ! manager->AudioPresetsChanged ) && ( ( ! save ) || ( ! manager->AudioPresetsLoaded ) ) )
	{
		return ( TRUE );
	}

	if ( ! USB2_SetEnv( IDOS, USB2_ENV( USB2_AUDIO_UNITS_VAR ), (PTR) manager->AudioPresets, sizeof( manager->AudioPresets ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, "Could not store the audio presets." );

		return ( FALSE );
	}

	manager->AudioPresetsChanged = FALSE;
	manager->AudioPresetsLoaded = TRUE;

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

	audio = PreferenceValue( & manager->Pages[PAGE_AUDIO], USB2_PREF_FIRST, USB2_PREF_FIRST );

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

	if ( ! USB2_SetEnv( IDOS, USB2_ENV( USB2_PREFS_VAR ), text, length, GVF_GLOBAL_ONLY | ( save ? GVF_SAVE_VAR : 0 ) ) )
	{
		ShowError( manager, ( wifi == USB2WIFI_OK ) ?
			"Wi-Fi profiles were stored, but the USB device defaults could not be written." :
			"Could not store USB2 preferences." );

		return ( FALSE );
	}

	return ( ( ApplyKeyboardPrefs( manager, save ) ) && ( ApplyDevicePolicies( manager, save ) ) &&
		( ApplyNotifications( manager, save ) ) && ( ApplyQuirkOverrides( manager ) ) &&
		( ApplyAudioVolumes( manager, save ) ) && ( StoreAudioPresets( manager, save ) ) );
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

static const struct PolicyDevice *
SelectedPolicyDevice( const struct Manager *manager, U32 type )
{
	const struct PolicyPage *page;

	page = &manager->PolicyPages[type];

	if ( page->Selected < page->Count )
	{
		return ( &manager->PolicyDevices[page->Rows[page->Selected]] );
	}

	if ( page->ConnectedSelection )
	{
		return ( &manager->PolicyDevices[page->ConnectedRows[page->ConnectedSelection - 1]] );
	}

	return ( NULL );
}

// --

static S32
PolicyIndex( const struct Manager *manager, const struct PolicyDevice *device, struct USB2_DevicePolicy *policy )
{
	S32 index;

	memset( policy, 0, sizeof( *policy ) );

	if ( ! device )
	{
		return ( -1 );
	}

	if ( USB2_HasUnitIdentity( &device->Identity ) )
	{
		index = USB2_FindDevicePref( manager->DevicePrefs, &device->Identity );
	}
	else
	{
		index = USB2_FindModelPref( manager->DevicePrefs, device->Identity.VendorID, device->Identity.DeviceID );
	}

	if ( index >= 0 )
	{
		*policy = manager->DevicePrefs->Entries[index].Policy;
	}

	return ( index );
}

// --

static U32
KeyboardProtocolChoice( U8 compatibility )
{
	U32 index;

	compatibility &= USB2_COMPAT_KEYBOARD_MASK;

	for ( index = 0; index < sizeof( BootFlags ) / sizeof( BootFlags[0] ); index++ )
	{
		if ( compatibility == BootFlags[index] )
		{
			return ( index );
		}
	}

	return ( 0 );
}

// --

static U32
PolicyFieldValue( U32 field, const struct USB2_DevicePolicy *policy )
{
	U32 index;

	switch ( field )
	{
		case POLICY_MOUNT:
			return ( policy->Mount );

		case POLICY_BAUD:
			for ( index = 0; index < sizeof( BaudRates ) / sizeof( BaudRates[0] ); index++ )
			{
				if ( BaudRates[index] == policy->Baud )
				{
					return ( index );
				}
			}
			break;

		case POLICY_PARITY:
			return ( policy->Parity );

		case POLICY_STOPS:
			return ( policy->StopBits );

		case POLICY_PARALLEL_MODE:
			return ( policy->ParallelMode );

		case POLICY_PARALLEL_HANDSHAKE:
			return ( policy->ParallelHandshake );

		case POLICY_BOOT:
			return ( KeyboardProtocolChoice( policy->Compatibility ) );

		case POLICY_BOT:
			return ( ( policy->Compatibility & USB2_COMPAT_PREFER_BOT ) ? 2 :
				!! ( policy->Compatibility & USB2_COMPAT_AUTO_STORAGE ) );
	}

	return ( 0 );
}

// --

static S32
PolicyFieldDisabled( U32 field, const struct PolicyDevice *device )
{
	return ( ( ! device ) || ( ! ( device->Capabilities & PolicyFields[field].Capability ) ) );
}

// --

static Object *
PolicyChooser( struct Manager *manager, U32 id, const char *const *choices, U32 selected, S32 disabled )
{
	return ( NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, disabled,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, choices, CHOOSER_Selected, selected, TAG_END ) );
}

// --

static U32
PolicyCapabilitiesForPage( U32 type )
{
	static const U8 capabilities[PAGE_COUNT] = {
		[PAGE_KEYBOARD] = POLICY_KEYBOARD, [PAGE_SERIAL] = POLICY_SERIAL,
		[PAGE_PARALLEL] = POLICY_PARALLEL, [PAGE_STORAGE] = POLICY_STORAGE
	};

	return ( capabilities[type] );
}

// --

static S32
HasPolicyOverride( const struct USB2_DevicePreference *entry, U32 type )
{
	if ( entry->ModelPages & PolicyCapabilitiesForPage( type ) )
	{
		return ( TRUE );
	}

	if ( type == PAGE_SERIAL )
	{
		return ( ( entry->Policy.Baud ) || ( entry->Policy.Parity ) || ( entry->Policy.StopBits ) );
	}

	if ( type == PAGE_PARALLEL )
	{
		return ( ( entry->Policy.ParallelMode ) || ( entry->Policy.ParallelHandshake ) );
	}

	if ( type == PAGE_KEYBOARD )
	{
		return ( entry->Policy.Compatibility & USB2_COMPAT_KEYBOARD_MASK );
	}

	return ( ( entry->Policy.Mount ) || ( entry->Policy.Compatibility & USB2_COMPAT_STORAGE_MASK ) );
}

// --

static void
BuildConnectedChoices( struct Manager *manager, U32 type )
{
	const struct PolicyDevice *device;
	struct PolicyPage *page;

	U32 wanted;
	U32 index;

	page = &manager->PolicyPages[type];
	wanted = PolicyCapabilitiesForPage( type );

	for ( index = 0; index < manager->PolicyDeviceCount; index++ )
	{
		device = &manager->PolicyDevices[index];

		if ( ( device->Connected ) && ( device->Capabilities & wanted ) )
		{
			page->ConnectedRows[page->ConnectedCount++] = index;
			page->Labels[page->ConnectedCount] = device->Label;
		}
	}

	page->Labels[0] = page->ConnectedCount ? "Select a connected device" : "No connected devices";
}

// --

static S32 AddQuirkRow( struct Manager *manager, struct List *list, const struct USB2_MSDQuirkRule *rule );
static S32 LoadQuirkRules( struct Manager *manager );
static S32 BuildStorageControls( struct Manager *manager, Object *group, const struct USB2_DevicePolicy *policy,
	const struct PolicyDevice *device );
static void RefreshQuirkFields( struct Manager *manager );
static const struct USB2_MSDQuirkRule *SelectedQuirk( const struct Manager *manager );

// --

static void
BuildPolicyRows( struct Manager *manager, U32 type, U32 target )
{
	struct PolicyPage *page;
	struct USB2_DevicePolicy policy;
	const struct USB2_DevicePreference *entry;
	const struct PolicyDevice *device;
	struct Node *node;

	const char *comment;
	S32 rule;
	U32 wanted;
	U32 index;

	page = &manager->PolicyPages[type];
	wanted = PolicyCapabilitiesForPage( type );
	page->Count = 0;
	page->QuirkCount = 0;
	page->Selected = ~0U;

	for ( index = 0; index < manager->PolicyDeviceCount; index++ )
	{
		device = &manager->PolicyDevices[index];

		if ( ! ( device->Capabilities & wanted ) )
		{
			continue;
		}

		rule = PolicyIndex( manager, device, &policy );

		if ( rule < 0 )
		{
			continue;
		}

		entry = &manager->DevicePrefs->Entries[rule];

		if ( ! HasPolicyOverride( entry, type ) )
		{
			continue;
		}

		comment = device->Description;

		if ( ! USB2_HasUnitIdentity( &device->Identity ) )
		{
			comment = entry->Comment[0] ? entry->Comment : "All matching devices";
		}

		node = manager->ListBrowser->AllocListBrowserNode( 2,
			LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, device->ID,
			LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, comment, TAG_END );

		if ( ! node )
		{
			break;
		}

		AddTail( &page->Devices, node );

		if ( index == target )
		{
			page->Selected = page->Count;
		}

		page->Rows[page->Count++] = index;
	}

	if ( type == PAGE_STORAGE )
	{
		for ( index = 0; index < manager->Quirks.RuleCount; index++ )
		{
			if ( ! AddQuirkRow( manager, &page->Devices, &manager->Quirks.Rules[index] ) )
			{
				break;
			}

			page->QuirkCount++;
		}
	}
}

// --

static Object *
BuildPolicyDefaults( struct Manager *manager, U32 type )
{
	const struct USB2_DeviceDefaults *defaults;
	struct PolicyPage *page;
	Object *layout;

	U32 kind;
	U32 protocol;
	S32 disabled;

	page = &manager->PolicyPages[type];
	disabled = ! manager->DevicePrefs;
	defaults = disabled ? &(const struct USB2_DeviceDefaults){ 0 } : &manager->DevicePrefs->Defaults;
	if ( type == PAGE_KEYBOARD )
	{
		protocol = KeyboardProtocolChoice( defaults->Compatibility );
		protocol = protocol ? protocol - 1 : 0;
	}
	else
	{
		protocol = !! ( defaults->Compatibility & USB2_COMPAT_PREFER_BOT );
	}

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, LAYOUT_BevelStyle, BVS_GROUP,
		LAYOUT_Label, "Defaults", TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	if ( type == PAGE_STORAGE )
	{
		for ( kind = 0; kind < USB2_STORAGE_KIND_COUNT; kind++ )
		{
			page->DefaultMount[kind] = AddField( manager, layout, PolicyChooser( manager, GADGET_POLICY_DEFAULT_MOUNT + kind,
				DefaultMountModes, defaults->Mount[kind], disabled ), MediaNames[kind] );

			if ( ! page->DefaultMount[kind] )
			{
				goto failed;
			}
		}
	}

	page->DefaultProtocol = AddField( manager, layout,
		PolicyChooser( manager, GADGET_POLICY_DEFAULT_PROTOCOL, type == PAGE_KEYBOARD ? BootModes + 1 : TransportModes + 1,
			protocol, disabled ), type == PAGE_KEYBOARD ? "Keyboard protocol" : "Storage transport" );

	if ( ! page->DefaultProtocol )
	{
		goto failed;
	}

	return ( layout );

failed:
	DisposeObject( layout );

	return ( NULL );
}

// --

static S32
BuildRuleInput( struct Manager *manager, Object *panel, struct PolicyPage *page, S32 disabled )
{
	static const struct TagItem idWidth[] = {
		{ CHILD_WeightedWidth, 0 }, { CHILD_MinWidth, 220 }, { TAG_END, 0 }
	};
	Object *row;
	Object *id;

	row = AddField( manager, panel, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_SpaceInner, TRUE,
		LAYOUT_InnerSpacing, 5, TAG_END ), "USB ID (VID:PID)" );

	if ( ! row )
	{
		return ( FALSE );
	}

	id = AddChild( row, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, TAG_END ), idWidth );

	if ( ! id )
	{
		return ( FALSE );
	}

	page->ID = AddChild( id, NewObject( manager->Classes[CLASS_STRING], NULL,
		GA_ID, GADGET_POLICY_ADD, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, disabled,
		STRINGA_MaxChars, sizeof( "0000:0000" ), TAG_END ), FixedHeight );

	page->Comment = AddChild( row, NewObject( manager->Classes[CLASS_STRING], NULL,
		GA_ID, GADGET_POLICY_ADD, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, disabled,
		STRINGA_MaxChars, USB2_DEVICE_COMMENT_SIZE, TAG_END ), NULL );

	return ( ( page->ID ) && ( page->Comment ) );
}

// --

static Object *
BuildPolicyButtons( struct Manager *manager, Object *layout, struct PolicyPage *page, S32 disabled )
{
	Object *buttons;

	buttons = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_EvenSize, TRUE,
		LAYOUT_SpaceInner, TRUE, TAG_END ), FixedHeight );

	if ( ( ! buttons ) || ( ! AddChild( buttons, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_ID, GADGET_POLICY_ADD, GA_Text, "Add ID", GA_RelVerify, TRUE, GA_Disabled, disabled, TAG_END ), NULL ) ) )
	{
		return ( NULL );
	}

	page->Remove = AddChild( buttons, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_ID, GADGET_POLICY_REMOVE, GA_Text, "Remove override", GA_RelVerify, TRUE, GA_Disabled, TRUE, TAG_END ), NULL );

	return ( page->Remove );
}

// --

static Object *
BuildPolicyField( struct Manager *manager, Object *layout, U32 field, const struct USB2_DevicePolicy *policy,
	const struct PolicyDevice *device )
{
	return ( AddField( manager, layout,
		PolicyChooser( manager, GADGET_POLICY_FIRST + field, PolicyFields[field].Choices,
			PolicyFieldValue( field, policy ), PolicyFieldDisabled( field, device ) ), PolicyFields[field].Label ) );
}

// --

static Object *
BuildPolicyPanel( struct Manager *manager, U32 type )
{
	struct PolicyPage *page;
	struct USB2_DevicePolicy policy;
	const struct PolicyDevice *device;
	Object *layout;
	Object *settings;

	U32 field;
	S32 disabled;

	page = &manager->PolicyPages[type];
	disabled = ( ! manager->DevicePrefs ) || ( ! manager->PolicyDevices );

	if ( ( type == PAGE_STORAGE ) && ( ! LoadQuirkRules( manager ) ) )
	{
		return ( NULL );
	}

	BuildPolicyRows( manager, type, ~0U );

	device = SelectedPolicyDevice( manager, type );

	PolicyIndex( manager, device, &policy );

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	page->Columns = manager->ListBrowser->AllocLBColumnInfo( 2,
		LBCIA_Column, 0, LBCIA_Title, "USB ID", LBCIA_Weight, 20,
		LBCIA_Column, 1, LBCIA_Title, type == PAGE_STORAGE ? "Comment / built-in rule" : "Comment",
		LBCIA_Weight, 80, TAG_END );

	if ( ! page->Columns )
	{
		goto failed;
	}

	page->Device = AddChild( layout, NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_ID, GADGET_POLICY_DEVICE, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		LISTBROWSER_Labels, &page->Devices, LISTBROWSER_Selected, -1,
		LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_MinVisible, 3,
		LISTBROWSER_ColumnInfo, page->Columns, LISTBROWSER_ColumnTitles, TRUE,
		LISTBROWSER_VertSeparators, TRUE, TAG_END ), NULL );

	if ( ( ! page->Device ) || ( ! BuildPolicyButtons( manager, layout, page, disabled ) ) )
	{
		goto failed;
	}

	BuildConnectedChoices( manager, type );

	page->Connected = AddField( manager, layout,
		PolicyChooser( manager, GADGET_POLICY_CONNECTED, page->Labels, 0, ! page->ConnectedCount ), "Connected device" );

	if ( ( ! page->Connected ) || ( ! BuildRuleInput( manager, layout, page, disabled ) ) )
	{
		goto failed;
	}

	if ( type == PAGE_STORAGE )
	{
		settings = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
			LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
			LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, "Storage settings", TAG_END ), FixedHeight );

		if ( ( ! settings ) || ( ! BuildStorageControls( manager, settings, &policy, device ) ) )
		{
			goto failed;
		}

		return ( layout );
	}

	for ( field = 0; field < POLICY_FIELD_COUNT; field++ )
	{
		if ( PolicyFields[field].Page != type )
		{
			continue;
		}

		page->Controls[field] = BuildPolicyField( manager, layout, field, &policy, device );

		if ( ! page->Controls[field] )
		{
			goto failed;
		}
	}

	return ( layout );

failed:
	DisposeObject( layout );

	return ( NULL );
}

// --

static void
RefreshPolicyControls( struct Manager *manager, U32 type )
{
	struct PolicyPage *page;
	struct USB2_DevicePolicy policy;
	const struct PolicyDevice *device;

	U32 field;

	page = &manager->PolicyPages[type];

	device = SelectedPolicyDevice( manager, type );

	PolicyIndex( manager, device, &policy );

	if ( page->Remove )
	{
		RefreshSetGadgetAttrs( (struct Gadget *) page->Remove, manager->Window, NULL,
			GA_Disabled, page->Selected >= page->Count, TAG_END );
	}

	for ( field = 0; field < POLICY_FIELD_COUNT; field++ )
	{
		if ( page->Controls[field] )
		{
			RefreshSetGadgetAttrs( (struct Gadget *) page->Controls[field], manager->Window, NULL,
				CHOOSER_Selected, PolicyFieldValue( field, &policy ),
				GA_Disabled, PolicyFieldDisabled( field, device ), TAG_END );
		}
	}

	if ( ( type == PAGE_STORAGE ) && ( manager->Quirks.RuleCount ) )
	{
		RefreshQuirkFields( manager );
	}
}

// --

static void
SetRuleInput( struct Manager *manager, struct PolicyPage *page, const char *id, const char *comment )
{
	RefreshSetGadgetAttrs( (struct Gadget *) page->ID, manager->Window, NULL, STRINGA_TextVal, id, TAG_END );

	RefreshSetGadgetAttrs( (struct Gadget *) page->Comment, manager->Window, NULL, STRINGA_TextVal, comment, TAG_END );
}

// --

static void
RefreshRuleInput( struct Manager *manager, U32 type )
{
	const struct PolicyDevice *device;
	const struct USB2_MSDQuirkRule *quirk;
	struct PolicyPage *page;

	const char *id;
	const char *comment;
	S32 rule;
	char quirkID[10];

	page = &manager->PolicyPages[type];

	if ( ! page->ID )
	{
		return;
	}

	id = "";
	comment = "";

	device = SelectedPolicyDevice( manager, type );

	if ( device )
	{
		id = device->ID;
	}
	else if ( type == PAGE_STORAGE )
	{
		quirk = SelectedQuirk( manager );

		if ( quirk )
		{
			snprintf( quirkID, sizeof( quirkID ), "%04X:%04X",
				(unsigned) quirk->Override.VendorID, (unsigned) quirk->Override.ProductID );

			id = quirkID;
		}
	}

	if ( ( device ) && ( ! USB2_HasUnitIdentity( &device->Identity ) ) )
	{
		rule = USB2_FindModelPref( manager->DevicePrefs, device->Identity.VendorID, device->Identity.DeviceID );

		if ( rule >= 0 )
		{
			comment = manager->DevicePrefs->Entries[rule].Comment;
		}
	}

	SetRuleInput( manager, page, id, comment );
}

// --

static void
SelectPolicyDevice( struct Manager *manager, U32 type )
{
	struct PolicyPage *page;

	ULONG selected;

	page = &manager->PolicyPages[type];

	if ( ( page->Device ) && ( GetAttr( LISTBROWSER_Selected, page->Device, &selected ) ) )
	{
		page->Selected = selected < page->Count + page->QuirkCount ? selected : ~0U;

		if ( ( page->Connected ) && ( page->ConnectedSelection ) )
		{
			page->ConnectedSelection = 0;

			RefreshSetGadgetAttrs( (struct Gadget *) page->Connected, manager->Window, NULL, CHOOSER_Selected, 0, TAG_END );
		}

		RefreshPolicyControls( manager, type );

		RefreshRuleInput( manager, type );
	}
}

// --

static void
SelectConnectedDevice( struct Manager *manager, U32 type )
{
	struct PolicyPage *page;

	ULONG selected;
	U32 index;
	U32 row;

	page = &manager->PolicyPages[type];

	if ( ( ! page->Connected ) || ( ! GetAttr( CHOOSER_Selected, page->Connected, &selected ) ) ||
		( selected > page->ConnectedCount ) )
	{
		return;
	}

	page->Selected = ~0U;
	page->ConnectedSelection = selected;

	if ( selected )
	{
		row = page->ConnectedRows[selected - 1];

		for ( index = 0; index < page->Count; index++ )
		{
			if ( page->Rows[index] == row )
			{
				page->Selected = index;
				break;
			}
		}
	}

	RefreshSetGadgetAttrs( (struct Gadget *) page->Device, manager->Window, NULL,
		LISTBROWSER_Selected, (S32) page->Selected, TAG_END );

	RefreshPolicyControls( manager, type );

	RefreshRuleInput( manager, type );
}

// --

static void
WritePolicy( struct Manager *manager, const struct PolicyDevice *device, const struct USB2_DevicePolicy *policy, S32 index )
{
	struct USB2_DevicePrefs *prefs;

	prefs = manager->DevicePrefs;

	if ( ( ! policy->Baud ) && ( ! policy->Parity ) && ( ! policy->StopBits ) &&
		( ! policy->ParallelMode ) && ( ! policy->ParallelHandshake ) && ( ! policy->Mount ) && ( ! policy->Compatibility ) &&
		( ( index < 0 ) || ( ! prefs->Entries[index].ModelPages ) ) )
	{
		if ( index >= 0 )
		{
			prefs->Count--;

			memmove( &prefs->Entries[index], &prefs->Entries[index + 1],
				( prefs->Count - index ) * sizeof( prefs->Entries[0] ) );

			memset( &prefs->Entries[prefs->Count], 0, sizeof( prefs->Entries[0] ) );

			manager->DevicePrefsChanged = TRUE;
		}
	}
	else if ( ( index < 0 ) && ( prefs->Count == USB2_DEVICE_PREFS_MAX ) )
	{
		ShowError( manager, "The USB2 per-device settings table is full." );
	}
	else
	{
		if ( index < 0 )
		{
			index = prefs->Count++;
			prefs->Entries[index].Identity = device->Identity;
		}

		prefs->Entries[index].Policy = *policy;
		manager->DevicePrefsChanged = TRUE;
	}
}

// --

static void RebuildPolicyRows( struct Manager *manager, U32 type, U32 target );

// --

static void
SetLinePolicy( struct USB2_DevicePolicy *policy, U32 field, U32 selected )
{
	switch ( field )
	{
		case POLICY_BAUD:
			policy->Baud = BaudRates[selected];
			break;

		case POLICY_PARITY:
			policy->Parity = selected;
			break;

		case POLICY_STOPS:
			policy->StopBits = selected;
			break;

		case POLICY_PARALLEL_MODE:
			policy->ParallelMode = selected;
			break;

		case POLICY_PARALLEL_HANDSHAKE:
			policy->ParallelHandshake = selected;
			break;
	}
}

// --

static S32
ReadPolicyChoice( Object *chooser, U32 field, ULONG *selected )
{
	U32 count;

	if ( ( ! chooser ) || ( ! GetAttr( CHOOSER_Selected, chooser, selected ) ) )
	{
		return ( FALSE );
	}

	for ( count = 0; PolicyFields[field].Choices[count]; count++ )
	{
	}

	return ( *selected < count );
}

// --

static void
ChangePolicyField( struct Manager *manager, U32 type, U32 field )
{
	struct USB2_DevicePolicy policy;
	struct PolicyPage *page;
	const struct PolicyDevice *device;

	ULONG selected;
	S32 index;

	page = &manager->PolicyPages[type];

	device = SelectedPolicyDevice( manager, type );

	if ( ( ! device ) || ( ! ReadPolicyChoice( page->Controls[field], field, &selected ) ) )
	{
		return;
	}

	index = PolicyIndex( manager, device, &policy );

	switch ( field )
	{
		case POLICY_MOUNT:
			policy.Mount = selected;
			break;

		case POLICY_BOOT:
			policy.Compatibility = ( policy.Compatibility & ~USB2_COMPAT_KEYBOARD_MASK ) | BootFlags[selected];
			break;

		case POLICY_BOT:
			policy.Compatibility = ( policy.Compatibility & ~USB2_COMPAT_STORAGE_MASK ) |
				( selected == 2 ? USB2_COMPAT_PREFER_BOT : ( selected ? USB2_COMPAT_AUTO_STORAGE : 0 ) );
			break;

		default:
			SetLinePolicy( &policy, field, selected );
			break;
	}

	WritePolicy( manager, device, &policy, index );

	RebuildPolicyRows( manager, type, device - manager->PolicyDevices );
}

// --

static void
RebuildPolicyRows( struct Manager *manager, U32 type, U32 target )
{
	struct PolicyPage *page;

	page = &manager->PolicyPages[type];
	page->RowsDirty = FALSE;

	SetAttrs( page->Device, LISTBROWSER_Labels, ~0UL, TAG_END );

	manager->ListBrowser->FreeListBrowserList( &page->Devices );

	NewList( &page->Devices );

	BuildPolicyRows( manager, type, target );

	RefreshSetGadgetAttrs( (struct Gadget *) page->Device, manager->Window, NULL,
		LISTBROWSER_Labels, &page->Devices, LISTBROWSER_Selected, (S32) page->Selected, TAG_END );

	RefreshPolicyControls( manager, type );
}

// --

static void
AddPolicyID( struct Manager *manager, U32 type )
{
	struct USB2_DevicePrefs *prefs;
	struct USB2_DevicePreference *entry;
	struct PolicyDevice *device;
	struct PolicyPage *page;

	const char *id;
	const char *digits;
	const char *digit;
	ULONG value;
	U32 index;
	U32 slot;
	U32 offset;
	U32 number;
	U16 vendor;
	U16 product;
	S32 rule;

	page = &manager->PolicyPages[type];
	prefs = manager->DevicePrefs;
	digits = "0123456789abcdef";
	value = 0;
	number = 0;

	if ( ( ! prefs ) || ( ! page->ID ) || ( ! GetAttr( STRINGA_TextVal, page->ID, &value ) ) || ( ! value ) )
	{
		return;
	}

	id = (PTR) value;

	if ( ( strlen( id ) != 9 ) || ( id[4] != ':' ) )
	{
		goto invalid;
	}

	for ( offset = 0; offset < 9; offset++ )
	{
		if ( offset == 4 )
		{
			continue;
		}

		digit = strchr( digits, ( id[offset] >= 'A' && id[offset] <= 'F' ) ? id[offset] + 'a' - 'A' : id[offset] );

		if ( ! digit )
		{
			goto invalid;
		}

		number = ( number << 4 ) | ( digit - digits );
	}

	vendor = number >> 16;
	product = number;

	if ( ! vendor )
	{
		goto invalid;
	}

	slot = manager->PolicyDeviceCount;

	for ( index = 0; index < manager->PolicyDeviceCount; index++ )
	{
		device = &manager->PolicyDevices[index];

		if ( ( ! USB2_HasUnitIdentity( &device->Identity ) ) && ( device->Identity.VendorID == vendor ) &&
			( device->Identity.DeviceID == product ) )
		{
			slot = index;
			break;
		}

		if ( ( ! device->Capabilities ) && ( slot == manager->PolicyDeviceCount ) )
		{
			slot = index;
		}
	}

	if ( slot >= POLICY_DEVICE_LIMIT )
	{
		ShowError( manager, "The USB ID list is full." );

		return;
	}

	rule = USB2_FindModelPref( prefs, vendor, product );

	if ( ( rule < 0 ) && ( prefs->Count == USB2_DEVICE_PREFS_MAX ) )
	{
		ShowError( manager, "The USB2 per-device settings table is full." );

		return;
	}

	if ( slot == manager->PolicyDeviceCount )
	{
		manager->PolicyDeviceCount++;
	}

	device = &manager->PolicyDevices[slot];
	device->Identity.VendorID = vendor;
	device->Identity.DeviceID = product;
	device->Capabilities |= PolicyCapabilitiesForPage( type );

	PolicyLabel( device, NULL, 0 );

	if ( rule < 0 )
	{
		rule = prefs->Count++;
		prefs->Entries[rule].Identity = device->Identity;
	}

	entry = &prefs->Entries[rule];
	entry->ModelPages |= PolicyCapabilitiesForPage( type );
	value = 0;

	if ( ( GetAttr( STRINGA_TextVal, page->Comment, &value ) ) && ( value ) )
	{
		snprintf( entry->Comment, sizeof( entry->Comment ), "%s", (const char *) value );
	}

	manager->DevicePrefsChanged = TRUE;
	for ( index = 0; index < PAGE_COUNT; index++ )
	{
		if ( ( index != type ) && ( entry->ModelPages & PolicyCapabilitiesForPage( index ) ) )
		{
			manager->PolicyPages[index].RowsDirty = TRUE;
		}
	}

	page->ConnectedSelection = 0;

	RefreshSetGadgetAttrs( (struct Gadget *) page->Connected, manager->Window, NULL, CHOOSER_Selected, 0, TAG_END );

	RebuildPolicyRows( manager, type, slot );

	SetRuleInput( manager, page, "", "" );

	return;

invalid:
	ShowError( manager, "Enter the four-digit hexadecimal vendor and product IDs as VID:PID." );
}

// --

static void
RemovePolicyOverride( struct Manager *manager, U32 type )
{
	struct USB2_DevicePolicy policy;
	struct PolicyPage *page;
	const struct PolicyDevice *device;

	S32 index;
	U32 row;

	page = &manager->PolicyPages[type];
	device = SelectedPolicyDevice( manager, type );

	if ( ( ! device ) || ( page->Selected >= page->Count ) )
	{
		return;
	}

	index = PolicyIndex( manager, device, &policy );

	if ( type == PAGE_SERIAL )
	{
		policy.Baud = 0;
		policy.Parity = 0;
		policy.StopBits = 0;
	}
	else if ( type == PAGE_PARALLEL )
	{
		policy.ParallelMode = 0;
		policy.ParallelHandshake = 0;
	}
	else if ( type == PAGE_KEYBOARD )
	{
		policy.Compatibility &= ~USB2_COMPAT_KEYBOARD_MASK;
	}
	else
	{
		policy.Compatibility &= ~USB2_COMPAT_STORAGE_MASK;
		policy.Mount = USB2_STORAGE_AUTO;
	}

	if ( index >= 0 )
	{
		manager->DevicePrefs->Entries[index].ModelPages &= ~PolicyCapabilitiesForPage( type );
	}

	WritePolicy( manager, device, &policy, index );

	row = page->Rows[page->Selected];

	if ( ! USB2_HasUnitIdentity( &device->Identity ) )
	{
		manager->PolicyDevices[row].Capabilities &= ~PolicyCapabilitiesForPage( type );
	}

	page->ConnectedSelection = 0;

	RefreshSetGadgetAttrs( (struct Gadget *) page->Connected, manager->Window, NULL, CHOOSER_Selected, 0, TAG_END );

	RebuildPolicyRows( manager, type, ~0U );

	SetRuleInput( manager, page, "", "" );
}

// --

static void
ChangePolicyDefault( struct Manager *manager, U32 type, U32 gadget )
{
	struct USB2_DeviceDefaults *defaults;
	struct PolicyPage *page;

	ULONG selected;
	U32 kind;

	if ( ! manager->DevicePrefs )
	{
		return;
	}

	page = &manager->PolicyPages[type];
	defaults = &manager->DevicePrefs->Defaults;

	if ( gadget == GADGET_POLICY_DEFAULT_PROTOCOL )
	{
		if ( ( ! page->DefaultProtocol ) || ( ! GetAttr( CHOOSER_Selected, page->DefaultProtocol, &selected ) ) ||
			( selected > ( type == PAGE_KEYBOARD ? 2 : 1 ) ) )
		{
			return;
		}

		if ( type == PAGE_KEYBOARD )
		{
			defaults->Compatibility = ( defaults->Compatibility & ~USB2_COMPAT_KEYBOARD_MASK ) |
				( selected ? BootFlags[selected + 1] : 0 );
		}
		else
		{
			defaults->Compatibility = ( defaults->Compatibility & ~USB2_COMPAT_PREFER_BOT ) |
				( selected ? USB2_COMPAT_PREFER_BOT : 0 );
		}
	}
	else
	{
		kind = gadget - GADGET_POLICY_DEFAULT_MOUNT;

		if ( ( ! page->DefaultMount[kind] ) || ( ! GetAttr( CHOOSER_Selected, page->DefaultMount[kind], &selected ) ) ||
			( selected > USB2_STORAGE_READWRITE ) )
		{
			return;
		}

		defaults->Mount[kind] = selected;
	}

	manager->DevicePrefsChanged = TRUE;
}

// --

static void
ReadLineDefaults( const struct USB2_DeviceDefaults *defaults, struct USB2_DevicePolicy *policy )
{
	policy->Baud = defaults->Baud;
	policy->Parity = defaults->Parity;
	policy->StopBits = defaults->StopBits;
	policy->ParallelMode = defaults->ParallelMode;
	policy->ParallelHandshake = defaults->ParallelHandshake;
}

// --

static void
ChangeLineDefault( struct Manager *manager, U32 type, U32 field )
{
	struct USB2_DeviceDefaults *defaults;
	struct USB2_DevicePolicy policy;

	ULONG selected;

	if ( ( ! manager->DevicePrefs ) ||
		( ! ReadPolicyChoice( manager->PolicyPages[type].DefaultLine[field], field, &selected ) ) )
	{
		return;
	}

	defaults = &manager->DevicePrefs->Defaults;

	ReadLineDefaults( defaults, &policy );

	SetLinePolicy( &policy, field, selected );

	defaults->Baud = policy.Baud;
	defaults->Parity = policy.Parity;
	defaults->StopBits = policy.StopBits;
	defaults->ParallelMode = policy.ParallelMode;
	defaults->ParallelHandshake = policy.ParallelHandshake;
	manager->DevicePrefsChanged = TRUE;
}

// --

static Object *
BuildLineDefaults( struct Manager *manager, U32 type )
{
	struct USB2_DevicePolicy policy;
	struct PolicyPage *page;
	Object *layout;

	U32 field;
	S32 disabled;

	page = &manager->PolicyPages[type];
	disabled = ! manager->DevicePrefs;

	memset( &policy, 0, sizeof( policy ) );

	if ( ! disabled )
	{
		ReadLineDefaults( &manager->DevicePrefs->Defaults, &policy );
	}

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, LAYOUT_BevelStyle, BVS_GROUP,
		LAYOUT_Label, type == PAGE_SERIAL ? "Serial line defaults" : "Parallel line defaults", TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	for ( field = 0; field < POLICY_FIELD_COUNT; field++ )
	{
		if ( PolicyFields[field].Page != type )
		{
			continue;
		}

		page->DefaultLine[field] = AddField( manager, layout, PolicyChooser( manager, GADGET_POLICY_DEFAULT_LINE + field,
			DefaultLineModes[field], PolicyFieldValue( field, &policy ), disabled ), PolicyFields[field].Label );

		if ( ! page->DefaultLine[field] )
		{
			DisposeObject( layout );

			return ( NULL );
		}
	}

	return ( layout );
}

// --

static Object *
AddDefaultSpace( struct Manager *manager, Object *layout )
{
	return ( AddChild( layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_Text, "", GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE,
		BUTTON_Transparent, TRUE, TAG_END ), NULL ) );
}

// --

static S32
BuildAudioPresets( struct Manager *manager, Object *layout )
{
	Object *group;
	Object *row;

	static const char *const labels[USB2_AHI_UNIT_COUNT] = {
		"Speaker - Unit 0", "Mic - Unit 1", "Unit 2", "Unit 3", "Unit 4"
	};
	static const struct TagItem volumeWidth[] = {
		{ CHILD_WeightedWidth, 33 }, { TAG_END, 0 }
	};
	static const struct TagItem chooserWidth[] = {
		{ CHILD_WeightedWidth, 67 }, { TAG_END, 0 }
	};
	U32 slot;

	group = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, TAG_END ), FixedHeight );

	if ( ! group )
	{
		return ( FALSE );
	}

	for( slot = 0; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		row = AddField( manager, group, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
			LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_SpaceInner, TRUE, TAG_END ), labels[slot] );

		if ( ! row )
		{
			return ( FALSE );
		}

		if ( manager->Classes[CLASS_SLIDER] )
		{
			manager->AudioUnitSlider[slot] = AddChild( row,
				NewObject( manager->Classes[CLASS_SLIDER], NULL, GA_ID, GADGET_AUDIO_UNIT_LEVEL + slot,
					GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, ! manager->AudioVolumeSupported,
					SLIDER_Orientation, SLIDER_HORIZONTAL, SLIDER_Invert, FALSE,
					SLIDER_Min, 0, SLIDER_Max, USB2_AHI_PLAYBACK_VOLUME_FULL, SLIDER_Level, manager->AudioVolume[slot],
					SLIDER_LevelFormat, "%ld%%", SLIDER_LevelPlace, PLACETEXT_RIGHT, TAG_END ), volumeWidth );

			if ( ! manager->AudioUnitSlider[slot] )
			{
				return ( FALSE );
			}
		}

		manager->AudioUnitChooser[slot] = AddChild( row,
			NewObject( manager->Classes[CLASS_CHOOSER], NULL, GA_ID, GADGET_AUDIO_UNIT_CHOICE + slot,
				GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
				CHOOSER_MaxLabels, AUDIO_ENDPOINT_CAPACITY + 2,
				CHOOSER_Labels, &manager->AudioChoices->Labels[slot],
				CHOOSER_Selected, manager->AudioChoices->Selected[slot], TAG_END ), chooserWidth );

		if ( ! manager->AudioUnitChooser[slot] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
BuildAudioDevices( struct Manager *manager, Object *layout )
{
	Object *group;

	group = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
		LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, "Connected audio devices", TAG_END ), NULL );

	if ( ! group )
	{
		return ( FALSE );
	}

	manager->AudioColumns = manager->ListBrowser->AllocLBColumnInfo( 2,
		LBCIA_Column, 0, LBCIA_Title, "Name", LBCIA_Weight, 68,
		LBCIA_Column, 1, LBCIA_Title, "Type", LBCIA_Weight, 32, TAG_END );

	if ( ! manager->AudioColumns )
	{
		return ( FALSE );
	}

	manager->AudioList = AddChild( group, NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_TabCycle, TRUE,
		LISTBROWSER_Labels, &manager->AudioRows, LISTBROWSER_Selected, -1,
		LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_MinVisible, 4,
		LISTBROWSER_ColumnInfo, manager->AudioColumns, LISTBROWSER_ColumnTitles, TRUE,
		LISTBROWSER_VertSeparators, TRUE, TAG_END ), NULL );

	return ( ( manager->AudioList ) &&
		( AddChild( group, Button( manager, GADGET_AUDIO_REFRESH, "Refresh" ), FixedHeight ) ) );
}

// --

static Object *
BuildDefaultPage( struct Manager *manager, U32 type )
{
	struct PrefsPage *page;
	Object *layout;
	Object *group;
	Object *custom;

	S32 disabled;

	page = & manager->Pages[type];
	disabled = ( type == PAGE_SERIAL ) || ( type == PAGE_PARALLEL ) ||
		( type == PAGE_ETHERNET ) || ( type == PAGE_BLUETOOTH );

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	if ( type == PAGE_AUDIO )
	{
		if ( ( ! BuildAudioPresets( manager, layout ) ) || ( ! BuildAudioDevices( manager, layout ) ) )
		{
			goto failed;
		}

		return ( layout );
	}

	group = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
		LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, DefaultGroupTitles[type], TAG_END ), FixedHeight );

	if ( ! group )
	{
		goto failed;
	}

	page->UnitChooser = AddField( manager, group, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_DEFAULT, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, disabled,
		CHOOSER_PopUp, TRUE, CHOOSER_LabelArray, Modes, CHOOSER_Selected, page->Mode, TAG_END ), "Unit" );

	FormatButton( page, type );

	custom = NewObject( manager->Classes[CLASS_BUTTON], NULL, GA_ID, GADGET_CUSTOM,
		GA_RelVerify, TRUE, GA_Text, page->ButtonText, GA_Disabled,
		( disabled ) || ( page->Mode != MODE_CUSTOM ), TAG_END );

	page->Custom = AddField( manager, group, custom, "Custom" );

	if ( ( ! page->UnitChooser ) || ( ! page->Custom ) )
	{
		goto failed;
	}

	if ( ( type == PAGE_SERIAL ) || ( type == PAGE_PARALLEL ) )
	{
		if ( ! AddChild( layout, BuildLineDefaults( manager, type ), FixedHeight ) )
		{
			goto failed;
		}
	}

	if ( ! AddDefaultSpace( manager, layout ) )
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
	Object *locks;
	Object *states;
	Object *cell;

	U32 index;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	locks = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
		LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, "Lock keys", TAG_END ), FixedHeight );

	if ( ! locks )
	{
		goto failed;
	}

	manager->NumLockChooser = AddField( manager, locks, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_NUMLOCK, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
		CHOOSER_LabelArray, NumLockModes, CHOOSER_Selected, manager->NumLock, TAG_END ), "Num Lock" );

	manager->CapsLockChooser = AddField( manager, locks, NewObject( manager->Classes[CLASS_CHOOSER], NULL,
		GA_ID, GADGET_CAPSLOCK, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
		CHOOSER_LabelArray, CapsLockModes, CHOOSER_Selected, manager->CapsLock, TAG_END ), "Caps Lock" );

	if ( ( ! manager->NumLockChooser ) || ( ! manager->CapsLockChooser ) )
	{
		goto failed;
	}

	states = AddChild( locks, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_BevelStyle, BVS_THIN,
		LAYOUT_EvenSize, TRUE, TAG_END ), FixedHeight );

	if ( ! states )
	{
		goto failed;
	}

	for ( index = 0; index < sizeof( LockStates ) / sizeof( LockStates[0] ); index++ )
	{
		cell = AddChild( states, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
			LAYOUT_BevelStyle, BVS_THIN, TAG_END ), NULL );

		if ( ! cell )
		{
			goto failed;
		}

		manager->LockStatus[index] = AddChild( cell, NewObject( manager->Classes[CLASS_BUTTON], NULL,
			GA_Text, LockStates[index].Unavailable, GA_ReadOnly, TRUE,
			BUTTON_Transparent, TRUE, BUTTON_BevelStyle, BVS_NONE, TAG_END ), NULL );

		if ( ! manager->LockStatus[index] )
		{
			goto failed;
		}
	}

	if ( ( ! AddChild( layout, BuildPolicyDefaults( manager, PAGE_KEYBOARD ), FixedHeight ) ) ||
		( ! AddDefaultSpace( manager, layout ) ) )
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
BuildStoragePage( struct Manager *manager )
{
	Object *layout;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	if ( ( ! AddChild( layout, BuildPolicyDefaults( manager, PAGE_STORAGE ), FixedHeight ) ) ||
		( ! AddDefaultSpace( manager, layout ) ) )
	{
		DisposeObject( layout );

		return ( NULL );
	}

	return ( layout );
}

// --

static Object *
BuildNotificationsPage( struct Manager *manager )
{
	static const char *const popupChoices[] = { "Off", "On", NULL };
	static const char *const soundChoices[] = { "Off", "Built-in Sound", "Custom Sound", NULL };
	static const char *const labels[] = { "Device added", "Device removed" };

	Object *layout;
	Object *group;
	U32 event;
	U32 mode;
	U32 sound;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		return ( NULL );
	}

	for ( event = 0; event < USB2_NOTIFY_EVENTS; event++ )
	{
		mode = manager->Notifications.Mode[event];
		sound = NOTIFY_SOUND_OFF;

		if ( mode & USB2_NOTIFY_SOUND )
		{
			sound = manager->Notifications.SoundPath[event][0] ? NOTIFY_SOUND_CUSTOM : NOTIFY_SOUND_BUILTIN;
		}

		group = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
			LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE,
			LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_Label, labels[event], TAG_END ), FixedHeight );

		if ( ! group )
		{
			goto failed;
		}

		manager->NotifyDesktopChooser[event] = AddField( manager, group,
			NewObject( manager->Classes[CLASS_CHOOSER], NULL, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
				CHOOSER_LabelArray, popupChoices, CHOOSER_Selected, ( mode & USB2_NOTIFY_DESKTOP ) != 0, TAG_END ),
			"Workbench pop-up" );

		manager->NotifySoundChooser[event] = AddField( manager, group,
			NewObject( manager->Classes[CLASS_CHOOSER], NULL, GA_ID, GADGET_NOTIFY_SOUND + event,
				GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
				CHOOSER_LabelArray, soundChoices, CHOOSER_Selected, sound, TAG_END ), "Sound" );

		manager->NotifySoundPath[event] = AddField( manager, group,
			NewObject( manager->Classes[CLASS_GETFILE], NULL, GA_ID, GADGET_NOTIFY_FILE + event,
				GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Disabled, sound != NOTIFY_SOUND_CUSTOM, GETFILE_ReadOnly, TRUE,
				GETFILE_TitleText, event == USB2_NOTIFY_ADDED ? "Choose insertion sound" : "Choose removal sound",
				GETFILE_FullFile, manager->Notifications.SoundPath[event], TAG_END ), "Sound file" );

		if ( ( ! manager->NotifySoundChooser[event] ) || ( ! manager->NotifyDesktopChooser[event] ) ||
			( ! manager->NotifySoundPath[event] ) )
		{
			goto failed;
		}
	}

	if ( ! AddChild( layout, NewObject( manager->Classes[CLASS_BUTTON], NULL,
		GA_Text, "", GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE, BUTTON_Transparent, TRUE, TAG_END ), NULL ) )
	{
		goto failed;
	}

	return ( layout );

failed:
	DisposeObject( layout );

	return ( NULL );
}

// --

static const char *const QuirkChoices[] = { "Use built-in", "Force off", "Force on", NULL };
static const char *const QuirkOnChoices[] = { "Built-in (on)", "Force off", "Force on", NULL };
static const char *const QuirkOffChoices[] = { "Built-in (off)", "Force off", "Force on", NULL };

static const struct
{
	U16 Flag;
	const char *Label;
	const char *Summary;
} QuirkFields[QUIRK_FIELD_COUNT] =
{
	{ USB2_MSD_QUIRK_PREFER_BOT, "Prefer Bulk-Only", "Bulk-Only" },
	{ USB2_MSD_QUIRK_SINGLE_LUN, "Use LUN 0 only", "Single LUN" },
	{ USB2_MSD_QUIRK_FIX_CAPACITY, "Correct capacity", "Fix capacity" },
	{ USB2_MSD_QUIRK_READ_RESIDUE, "Ignore read residue", "Ignore read residue" }
};

// --

static int
CompareQuirkRules( const void *left, const void *right )
{
	const struct USB2_MSDQuirkRule *a;
	const struct USB2_MSDQuirkRule *b;

	a = left;
	b = right;

	if ( a->Override.VendorID != b->Override.VendorID )
	{
		return ( a->Override.VendorID - b->Override.VendorID );
	}

	if ( a->Override.ProductID != b->Override.ProductID )
	{
		return ( a->Override.ProductID - b->Override.ProductID );
	}

	if ( a->FirstVersion != b->FirstVersion )
	{
		return ( a->FirstVersion - b->FirstVersion );
	}

	return ( a->LastVersion - b->LastVersion );
}

// --

static S32
LoadQuirkRules( struct Manager *manager )
{
	struct QuirkPage *page;
	struct USB2_MSDQuirkRule *rules;

	U32 bytes;
	U32 index;
	U32 rows;

	if ( ! manager->USBStack )
	{
		return ( TRUE );
	}

	page = &manager->Quirks;

	bytes = manager->USBStack->USB2_Attr_Get( 0, USB2Tag_Attr_MSDQuirks, NULL, 0 );

	if ( ! bytes )
	{
		return ( TRUE );
	}

	if ( bytes % sizeof( *page->Rules ) )
	{
		return ( FALSE );
	}

	page->RuleCount = bytes / sizeof( *page->Rules );

	page->Rules = AllocVecTags( bytes, TAG_END );

	page->Edits = AllocVecTags( page->RuleCount * sizeof( *page->Edits ), TAG_END );

	if ( ( ! page->Rules ) || ( ! page->Edits ) ||
		( manager->USBStack->USB2_Attr_Get( 0, USB2Tag_Attr_MSDQuirks, page->Rules, bytes ) != bytes ) )
	{
		return ( FALSE );
	}

	rules = page->Rules;

	qsort( rules, page->RuleCount, sizeof( *rules ), CompareQuirkRules );

	rows = 0;

	for ( index = 0; index < page->RuleCount; index++ )
	{
		if ( ( rows ) && ( ! CompareQuirkRules( &rules[rows - 1], &rules[index] ) ) )
		{
			rules[rows - 1].BuiltIn |= rules[index].BuiltIn;
		}
		else
		{
			rules[rows++] = rules[index];
		}
	}

	page->RuleCount = rows;

	return ( TRUE );
}

// --

static S32
AddQuirkRow( struct Manager *manager, struct List *list, const struct USB2_MSDQuirkRule *rule )
{
	struct Node *node;

	U32 index;
	char id[10];
	char detail[128];
	char summary[96];

	snprintf( id, sizeof( id ), "%04X:%04X", (unsigned) rule->Override.VendorID, (unsigned) rule->Override.ProductID );

	summary[0] = 0;

	for ( index = 0; index < QUIRK_FIELD_COUNT; index++ )
	{
		if ( rule->BuiltIn & QuirkFields[index].Flag )
		{
			if ( summary[0] )
			{
				strlcat( summary, ", ", sizeof( summary ) );
			}

			strlcat( summary, QuirkFields[index].Summary, sizeof( summary ) );
		}
	}

	snprintf( detail, sizeof( detail ), "Built-in %04X-%04X: %s",
		(unsigned) rule->FirstVersion, (unsigned) rule->LastVersion, summary );

	node = manager->ListBrowser->AllocListBrowserNode( 2,
		LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, id,
		LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, detail, TAG_END );

	if ( ! node )
	{
		return ( FALSE );
	}

	AddTail( list, node );

	return ( TRUE );
}

// --

static S32
BuildStorageControls( struct Manager *manager, Object *group, const struct USB2_DevicePolicy *policy,
	const struct PolicyDevice *device )
{
	struct PolicyPage *page;
	Object *columns;
	Object *column;

	static const U32 storage_fields[] = { POLICY_MOUNT, POLICY_BOT };

	U32 index;
	U32 first;
	U32 field;

	page = &manager->PolicyPages[PAGE_STORAGE];

	columns = AddChild( group, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_EvenSize, TRUE, LAYOUT_SpaceInner, TRUE, TAG_END ), FixedHeight );

	if ( ! columns )
	{
		return ( FALSE );
	}

	for ( first = 0; first < QUIRK_FIELD_COUNT; first += 2 )
	{
		column = AddChild( columns, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
			LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceInner, TRUE, TAG_END ), NULL );

		if ( ! column )
		{
			return ( FALSE );
		}

		field = storage_fields[first / 2];

		page->Controls[field] = BuildPolicyField( manager, column, field, policy, device );

		if ( ! page->Controls[field] )
		{
			return ( FALSE );
		}

		if ( ! manager->Quirks.RuleCount )
		{
			continue;
		}

		for ( index = first; index < first + 2; index++ )
		{
			manager->Quirks.Fields[index] = AddField( manager, column,
				PolicyChooser( manager, GADGET_QUIRK_FIRST + index, QuirkChoices, QUIRK_DEFAULT, TRUE ),
				QuirkFields[index].Label );

			if ( ! manager->Quirks.Fields[index] )
			{
				return ( FALSE );
			}

		}
	}

	return ( TRUE );
}

// --

static const struct USB2_MSDQuirkRule *
SelectedQuirk( const struct Manager *manager )
{
	const struct PolicyPage *page;
	const struct PolicyDevice *device;
	const struct USB2_MSDQuirkRule *rule;

	U32 index;

	page = &manager->PolicyPages[PAGE_STORAGE];

	if ( ( page->Selected >= page->Count ) && ( page->Selected - page->Count < page->QuirkCount ) )
	{
		return ( &manager->Quirks.Rules[page->Selected - page->Count] );
	}

	device = SelectedPolicyDevice( manager, PAGE_STORAGE );

	if ( device )
	{
		for ( index = 0; index < manager->Quirks.RuleCount; index++ )
		{
			rule = &manager->Quirks.Rules[index];

			if ( ( rule->Override.VendorID == device->Identity.VendorID ) &&
				( rule->Override.ProductID == device->Identity.DeviceID ) )
			{
				return ( rule );
			}
		}
	}

	return ( NULL );
}

// --

static struct USB2_MSDQuirkOverride *
FindQuirkEdit( struct QuirkPage *page, const struct USB2_MSDQuirkRule *rule )
{
	struct USB2_MSDQuirkOverride *edit;

	U32 index;

	for ( index = 0; index < page->EditCount; index++ )
	{
		edit = &page->Edits[index];

		if ( ( edit->VendorID == rule->Override.VendorID ) && ( edit->ProductID == rule->Override.ProductID ) )
		{
			return ( edit );
		}
	}

	return ( NULL );
}

// --

static void
RefreshQuirkFields( struct Manager *manager )
{
	struct QuirkPage *page;
	const struct PolicyPage *storage;
	const struct USB2_MSDQuirkRule *rule;
	const struct USB2_MSDQuirkOverride *edit;

	const char *const *choices;
	U32 index;
	U32 mode;
	U16 flag;
	S32 builtInRow;

	page = &manager->Quirks;
	storage = &manager->PolicyPages[PAGE_STORAGE];
	builtInRow = ( storage->Selected >= storage->Count ) &&
		( storage->Selected - storage->Count < storage->QuirkCount );

	rule = SelectedQuirk( manager );

	edit = NULL;

	if ( rule )
	{
		edit = FindQuirkEdit( page, rule );

		if ( ! edit )
		{
			edit = &rule->Override;
		}
	}

	for ( index = 0; index < QUIRK_FIELD_COUNT; index++ )
	{
		flag = QuirkFields[index].Flag;
		mode = QUIRK_DEFAULT;
		choices = QuirkChoices;

		if ( ( rule ) && ( builtInRow ) )
		{
			choices = ( rule->BuiltIn & flag ) ? QuirkOnChoices : QuirkOffChoices;
		}

		if ( ( edit ) && ( edit->Mask & flag ) )
		{
			mode = ( edit->Flags & flag ) ? QUIRK_FORCE_ON : QUIRK_FORCE_OFF;
		}

		RefreshSetGadgetAttrs( (struct Gadget *) page->Fields[index], manager->Window, NULL,
			GA_Disabled, ! rule, CHOOSER_LabelArray, choices, CHOOSER_Selected, mode, TAG_END );
	}
}

// --

static void
ChangeQuirkField( struct Manager *manager, U32 index )
{
	struct QuirkPage *page;
	const struct USB2_MSDQuirkRule *rule;
	struct USB2_MSDQuirkOverride *edit;

	ULONG mode;
	U16 flag;

	page = &manager->Quirks;

	rule = SelectedQuirk( manager );

	if ( ( ! rule ) || ( ! GetAttr( CHOOSER_Selected, page->Fields[index], &mode ) ) || ( mode > QUIRK_FORCE_ON ) )
	{
		return;
	}

	edit = FindQuirkEdit( page, rule );

	if ( ! edit )
	{
		edit = &page->Edits[page->EditCount++];
		*edit = rule->Override;
	}

	flag = QuirkFields[index].Flag;
	edit->Mask &= ~flag;
	edit->Flags &= ~flag;

	if ( mode != QUIRK_DEFAULT )
	{
		edit->Mask |= flag;
	}

	if ( mode == QUIRK_FORCE_ON )
	{
		edit->Flags |= flag;
	}
}

// --

static Object *
BuildPolicyTabs( struct Manager *manager, U32 type, Object *defaults )
{
	static const char *const labels[] = { "Default", "Overrides", NULL };

	Object *overrides;
	Object *pages;
	Object *tabs;

	overrides = BuildPolicyPanel( manager, type );

	if ( ! overrides )
	{
		DisposeObject( defaults );

		return ( NULL );
	}

	pages = NewObject( manager->PageClass, NULL, PAGE_Current, POLICY_TAB_DEFAULT,
		PAGE_Add, defaults, PAGE_Add, overrides, TAG_END );

	if ( ! pages )
	{
		DisposeObject( overrides );

		DisposeObject( defaults );

		return ( NULL );
	}

	tabs = NewObject( manager->Classes[CLASS_CLICKTAB], NULL, GA_ID, GADGET_POLICY_TABS,
		GA_RelVerify, TRUE, GA_Text, labels,
		CLICKTAB_Current, POLICY_TAB_DEFAULT, CLICKTAB_PageGroup, pages, TAG_END );

	if ( ! tabs )
	{
		DisposeObject( pages );
	}

	manager->PolicyPages[type].Tabs = tabs;

	return ( tabs );
}

// --

static Object *
BuildPages( struct Manager *manager )
{
	struct TagItem tags[VISIBLE_PAGE_COUNT + 1];
	Object *pages;
	Object *child;

	U32 index;
	U32 type;

	for( index = 0; index < VISIBLE_PAGE_COUNT; index++ )
	{
		type = VisiblePages[index];

		switch ( type )
		{
			case PAGE_KEYBOARD:
				child = BuildKeyboardPage( manager );
				break;

			case PAGE_NOTIFICATIONS:
				child = BuildNotificationsPage( manager );
				break;

			case PAGE_STORAGE:
				child = BuildStoragePage( manager );
				break;

			default:
				child = BuildDefaultPage( manager, type );
				break;
		}

		if ( ( child ) && ( type == PAGE_ETHERNET ) )
		{
			child = BuildEthernetPage( manager, child );
		}
		else if ( ( child ) && ( PolicyCapabilitiesForPage( type ) ) )
		{
			child = BuildPolicyTabs( manager, type, child );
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

	for( index = 0; index < VISIBLE_PAGE_COUNT; index++ )
	{
		node = manager->ListBrowser->AllocListBrowserNode( 1,
			LBNA_Column, 0, LBNCA_Text, SectionNames[VisiblePages[index]], TAG_END );

		if ( ! node )
		{
			return ( NULL );
		}

		AddTail( & manager->SectionRows, node );
	}

	return ( NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_ID, GADGET_SECTIONS, GA_RelVerify, TRUE, GA_TabCycle, TRUE,
		LISTBROWSER_Labels, & manager->SectionRows, LISTBROWSER_Selected, 0,
		LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_AutoFit, TRUE,
		LISTBROWSER_VerticalProp, FALSE, LISTBROWSER_VertSeparators, FALSE,
		LISTBROWSER_MinVisible, VISIBLE_PAGE_COUNT, TAG_END ) );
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
		WA_Title, "USB2Prefs", WA_AutoAdjust, TRUE, WA_Activate, TRUE,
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
ReadChoices( struct Manager *manager, U32 type, S32 identities, U32 *count, BOOL *complete )
{
	struct IOStdReq *io;

	PTR entries;
	ULONG query_unit;
	U32 size;
	U32 stride;
	U32 attempt;
	S32 error;

	io = manager->IO;
	entries = NULL;
	*count = 0;
	query_unit = USB2_PORT_BACKEND_UNIT;
	stride = sizeof( struct USB2UnitInfo );

	if ( complete )
	{
		*complete = FALSE;
	}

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

	if ( identities )
	{
		io->io_Offset = USB2_PORT_UNIT_LIST_VERSION;
		stride = sizeof( struct USB2PortUnitInfo );
	}
	else if ( type == PAGE_AUDIO )
	{
		io->io_Command = AUDIO_CMD_ENUM_ENDPOINTS;
		io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION | AUDIO_ENDPOINT_ENUM_TRY_USB;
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
		io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION;

		error = DoIO( (PTR) io );

		if ( error == IOERR_NOCMD )
		{
			io->io_Offset = AUDIO_ENDPOINT_VERSION;

			error = DoIO( (PTR) io );
		}
	}

	// The number of endpoints can change between the size query and the read.
	for( attempt = 0; ( attempt < 3 ) && ( error == IOERR_BADLENGTH ); attempt++ )
	{
		if ( ( type == PAGE_AUDIO ) && ( io->io_Offset & AUDIO_ENDPOINT_ENUM_USB_BUSY ) )
		{
			break;
		}

		size = io->io_Actual;

		if ( ( ! size ) || ( size <= io->io_Length ) || ( size % stride ) ||
			( size / stride > USB2_DEFAULT_UNIT ) )
		{
			break;
		}

		FreeVec( entries );

		entries = AllocVecTags( size, TAG_END );

		if ( ! entries )
		{
			break;
		}

		io->io_Data = entries;
		io->io_Length = size;

		error = DoIO( (PTR) io );
	}

	if ( ( ! error ) && ( io->io_Actual <= io->io_Length ) && ( io->io_Actual % stride == 0 ) &&
		( ( type != PAGE_AUDIO ) || ( ! ( io->io_Offset & AUDIO_ENDPOINT_ENUM_USB_BUSY ) ) ) )
	{
		*count = io->io_Actual / stride;

		if ( complete )
		{
			*complete = TRUE;
		}
	}
	else
	{
		FreeVec( entries );

		entries = NULL;
	}

	CloseDevice( (PTR) io );
	io->io_Data = NULL;

	return ( entries );
}

// --

static S32
AudioUnitAccepts( U32 slot, const struct AudioEndpoint *endpoint )
{
	return ( ( endpoint ) && ( endpoint->ID[0] ) &&
		( memchr( endpoint->ID, 0, sizeof( endpoint->ID ) ) ) &&
		( AudioPCM_SampleBytes( endpoint->DefaultFormat.Encoding ) ) &&
		( ( endpoint->DefaultFormat.Channels == 1 ) || ( endpoint->DefaultFormat.Channels == 2 ) ) &&
		( ( ( slot != 1 ) && ( endpoint->Direction == AUDIO_ENDPOINT_OUTPUT ) ) ||
		  ( ( slot != 0 ) && ( endpoint->Direction == AUDIO_ENDPOINT_INPUT ) ) ) );
}

// --

static const struct AudioEndpoint *
SelectedAudioEndpoint( struct Manager *manager )
{
	struct Node *node;

	ULONG data;

	data = 0;

	GetAttr( LISTBROWSER_SelectedNode, manager->AudioList, &data );

	node = (PTR) data;

	if ( node )
	{
		manager->ListBrowser->GetListBrowserNodeAttrs( node, LBNA_UserData, &data, TAG_END );
	}

	return ( (PTR) data );
}

// --

static const char *
AudioUnitID( struct Manager *manager, U32 slot )
{
	const struct PrefsPage *page;

	if ( slot )
	{
		return ( manager->AudioPresets[slot].ID );
	}

	page = &manager->Pages[PAGE_AUDIO];

	return ( page->Mode == MODE_CUSTOM ? page->Value : "" );
}

// --

static BOOL
SameAudioPreset( const char *id, const char *name, const char *otherID, const char *otherName )
{
	if ( ( ! id[0] ) || ( strcmp( id, otherID ) ) )
	{
		return ( FALSE );
	}

	return ( ( strcmp( id, AUDIO_BLUETOOTH_ID ) ) || ( ! name[0] ) || ( ! otherName[0] ) ||
		( ! strncmp( name, otherName, AUDIO_ENDPOINT_NAME_SIZE ) ) );
}

// --

static void
RemoveDuplicateAudioPresets( struct Manager *manager )
{
	struct USB2AudioUnitChoice *preset;

	U32 slot;
	U32 other;

	// Keep the lowest unit when loading preferences saved with duplicates.
	for( slot = 1; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		preset = &manager->AudioPresets[slot];

		for( other = 0; other < slot; other++ )
		{
			if ( SameAudioPreset( preset->ID, preset->Name, AudioUnitID( manager, other ),
				manager->AudioPresets[other].Name ) )
			{
				memset( preset, 0, sizeof( *preset ) );

				manager->AudioPresetsChanged = TRUE;
				break;
			}
		}
	}
}

// --

static BOOL
AudioPresetInUse( struct Manager *manager, U32 slot, const struct AudioEndpoint *endpoint )
{
	U32 other;

	for( other = 0; other < USB2_AHI_UNIT_COUNT; other++ )
	{
		if ( ( other != slot ) && ( SameAudioPreset( AudioUnitID( manager, other ),
			manager->AudioPresets[other].Name, endpoint->ID, endpoint->Name ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static const struct AudioEndpoint *
FindAudioUnitEndpoint( struct Manager *manager, U32 slot, const struct AudioEndpoint *entries, U32 count )
{
	const struct AudioEndpoint *endpoint;

	const char *id;
	U32 index;

	id = AudioUnitID( manager, slot );

	for( index = 0; index < count; index++ )
	{
		endpoint = &entries[index];

		if ( ( AudioUnitAccepts( slot, endpoint ) ) &&
			( ( ( ! id[0] ) && ( slot < 2 ) ) ||
			  ( SameAudioPreset( id, manager->AudioPresets[slot].Name, endpoint->ID, endpoint->Name ) ) ) )
		{
			return ( endpoint );
		}
	}

	return ( NULL );
}

// --

static void
FreeAudioChoices( struct Manager *manager, struct AudioChoices *choices )
{
	struct Node *node;

	U32 slot;

	if ( ! choices )
	{
		return;
	}

	for( slot = 0; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		while( ( node = RemHead( &choices->Labels[slot] ) ) )
		{
			manager->Chooser->FreeChooserNode( node );
		}
	}

	FreeVec( choices );
}

// --

static struct AudioChoices *
BuildAudioChoices( struct Manager *manager, const struct AudioEndpoint *entries, U32 count )
{
	struct AudioChoices *choices;
	const struct AudioEndpoint *current;
	const struct AudioEndpoint *endpoint;
	struct List *labels;
	struct Node *node;

	const char *id;
	const char *name;
	char text[AUDIO_ENDPOINT_NAME_SIZE + 18];
	U32 slot;
	U32 index;
	U32 choice;

	choices = AllocVecTags( sizeof( *choices ), TAG_END );

	if ( ! choices )
	{
		return ( NULL );
	}

	for( slot = 0; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		NewList( &choices->Labels[slot] );
	}

	for( slot = 0; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		labels = &choices->Labels[slot];
		choices->Selected[slot] = 0;
		choice = 1;

		id = AudioUnitID( manager, slot );

		current = FindAudioUnitEndpoint( manager, slot, entries, count );

		node = manager->Chooser->AllocChooserNode( CNA_Text, slot < 2 ? "Automatic" : "Select",
			CNA_UserData, 0, TAG_END );

		if ( ! node )
		{
			goto failed;
		}

		AddTail( labels, node );

		for( index = 0; index < count; index++ )
		{
			endpoint = &entries[index];

			if ( ( ! AudioUnitAccepts( slot, endpoint ) ) || ( AudioPresetInUse( manager, slot, endpoint ) ) )
			{
				continue;
			}

			if ( slot < 2 )
			{
				snprintf( text, sizeof( text ), "%.63s", endpoint->Name );
			}
			else
			{
				snprintf( text, sizeof( text ), "%.63s (%s)", endpoint->Name,
					endpoint->Direction == AUDIO_ENDPOINT_INPUT ? "input" : "output" );
			}

			node = manager->Chooser->AllocChooserNode( CNA_CopyText, TRUE, CNA_Text, text,
				CNA_UserData, endpoint, TAG_END );

			if ( ! node )
			{
				goto failed;
			}

			AddTail( labels, node );

			if ( ( id[0] ) && ( endpoint == current ) )
			{
				choices->Selected[slot] = choice;
			}

			choice++;
		}

		if ( ( id[0] ) && ( ! current ) )
		{
			name = manager->AudioPresets[slot].Name[0] ? manager->AudioPresets[slot].Name : id;

			snprintf( text, sizeof( text ), "%.63s (disconnected)", name );

			node = manager->Chooser->AllocChooserNode( CNA_CopyText, TRUE, CNA_Text, text,
				CNA_UserData, 0, TAG_END );

			if ( ! node )
			{
				goto failed;
			}

			AddTail( labels, node );

			choices->Selected[slot] = choice;
		}
	}

	return ( choices );

failed:
	FreeAudioChoices( manager, choices );

	return ( NULL );
}

// --

static void
SetAudioChoices( struct Manager *manager, struct AudioChoices *choices )
{
	struct AudioChoices *previousChoices;

	U32 slot;

	previousChoices = manager->AudioChoices;
	manager->AudioChoices = choices;

	for( slot = 0; slot < USB2_AHI_UNIT_COUNT; slot++ )
	{
		RefreshSetGadgetAttrs( (struct Gadget *) manager->AudioUnitChooser[slot], manager->Window, NULL,
			CHOOSER_Labels, &choices->Labels[slot], CHOOSER_Selected, choices->Selected[slot], TAG_END );
	}

	FreeAudioChoices( manager, previousChoices );
}

// --

static void
EditAudioPreset( struct Manager *manager, U32 slot, const struct AudioEndpoint *endpoint )
{
	struct USB2AudioUnitChoice *preset;
	struct PrefsPage *page;

	if ( ! slot )
	{
		page = &manager->Pages[PAGE_AUDIO];
		page->Mode = endpoint ? MODE_CUSTOM : MODE_FIRST;

		strcpy( page->Value, endpoint ? endpoint->ID : "" );
	}

	preset = &manager->AudioPresets[slot];

	memset( preset, 0, sizeof( *preset ) );

	if ( endpoint )
	{
		strcpy( preset->ID, endpoint->ID );

		snprintf( preset->Name, sizeof( preset->Name ), "%.63s", endpoint->Name );
	}
}

// --

static void
RefreshAudioDevices( struct Manager *manager )
{
	struct PrefsPage *page;
	struct AudioChoices *choices;
	struct List rows;
	struct AudioEndpoint *entries;
	struct AudioEndpoint *endpoint;
	const struct AudioEndpoint *previous;
	struct Node *node;

	const char *direction;
	const char *transport;
	char type[32];
	U32 count;
	U32 index;
	S32 selected;
	BOOL complete;

	entries = ReadChoices( manager, PAGE_AUDIO, FALSE, &count, &complete );

	if ( ( ! complete ) || ( ( count == manager->AudioEndpointCount ) &&
		( ( ! count ) || ( ! memcmp( entries, manager->AudioEndpoints, count * sizeof( *entries ) ) ) ) ) )
	{
		FreeVec( entries );

		return;
	}

	page = &manager->Pages[PAGE_AUDIO];
	selected = -1;
	previous = SelectedAudioEndpoint( manager );

	NewList( &rows );

	for( index = 0; index < count; index++ )
	{
		endpoint = &entries[index];

		direction = ( endpoint->Direction == AUDIO_ENDPOINT_INPUT ) ? "input" : "output";
		if ( endpoint->Transport == AUDIO_TRANSPORT_PCI )
		{
			transport = "PCI";
		}
		else
		{
			transport = ( endpoint->Transport == AUDIO_TRANSPORT_BLUETOOTH ) ? "Bluetooth" : "USB";
		}

		snprintf( type, sizeof( type ), "%s %s%s", transport, direction,
			( endpoint->Flags & AUDIO_ENDPOINT_BUSY ) ? " (busy)" : "" );

		node = manager->ListBrowser->AllocListBrowserNode( 2, LBNA_UserData, endpoint,
			LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_MaxChars, sizeof( endpoint->Name ),
			LBNCA_Text, endpoint->Name,
			LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, type, TAG_END );

		if ( ! node )
		{
			manager->ListBrowser->FreeListBrowserList( &rows );

			FreeVec( entries );

			return;
		}

		AddTail( &rows, node );

		if ( previous )
		{
			if ( ( endpoint->Direction == previous->Direction ) && ( endpoint->Transport == previous->Transport ) &&
				( ! strncmp( endpoint->ID, previous->ID, sizeof( endpoint->ID ) ) ) &&
				( ( endpoint->Transport != AUDIO_TRANSPORT_BLUETOOTH ) ||
					( ! strncmp( endpoint->Name, previous->Name, sizeof( endpoint->Name ) ) ) ) )
			{
				selected = index;
			}
		}
		else if ( ( page->Mode == MODE_CUSTOM ) && ( AudioUnitAccepts( 0, endpoint ) ) &&
			( ! strcmp( endpoint->ID, page->Value ) ) )
		{
			selected = index;
		}
	}

	choices = BuildAudioChoices( manager, entries, count );

	if ( ! choices )
	{
		manager->ListBrowser->FreeListBrowserList( &rows );

		FreeVec( entries );

		return;
	}

	SetAudioChoices( manager, choices );

	SetAttrs( manager->AudioList, LISTBROWSER_Labels, ~0UL, TAG_END );

	manager->ListBrowser->FreeListBrowserList( &manager->AudioRows );

	NewList( &manager->AudioRows );

	while( ( node = RemHead( &rows ) ) )
	{
		AddTail( &manager->AudioRows, node );
	}

	FreeVec( manager->AudioEndpoints );

	manager->AudioEndpoints = entries;
	manager->AudioEndpointCount = count;

	RefreshSetGadgetAttrs( (struct Gadget *) manager->AudioList, manager->Window, NULL,
		LISTBROWSER_Labels, &manager->AudioRows, LISTBROWSER_Selected, selected, TAG_END );
}

// --

static S32
FormatChoice( struct PickerItem *item, char *text, U32 size, const void *entries, U32 index, U32 type )
{
	const struct USB2EthAdapterEntry *ethernet;
	const struct USB2UnitInfo *unit;

	if ( type == PAGE_ETHERNET )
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

static const struct PickerItem *
RunPicker( struct Manager *manager, Object *object, Object *browser )
{
	struct Node *node;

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
				return ( NULL );
			}

			if ( ( event & ( WMHI_CLASSMASK | WMHI_GADGETMASK ) ) == ( WMHI_GADGETUP | GADGET_PICK ) )
			{
				data = 0;

				GetAttr( LISTBROWSER_SelectedNode, browser, & data );

				node = (PTR) data;

				if ( node )
				{
					manager->ListBrowser->GetListBrowserNodeAttrs( node, LBNA_UserData, & data, TAG_END );

					return ( (PTR) data );
				}
			}
		}
	}

	return ( NULL );
}

// --

static const struct PickerItem *
ShowDevicePicker( struct Manager *manager, const char *title, struct List *rows, S32 selected )
{
	const struct PickerItem *picked;
	Object *object;
	Object *layout;
	Object *browser;
	Object *footer;

	object = NULL;
	picked = NULL;

	layout = NewObject( manager->Classes[CLASS_LAYOUT], NULL, LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
		LAYOUT_SpaceInner, TRUE, LAYOUT_SpaceOuter, TRUE, TAG_END );

	if ( ! layout )
	{
		goto done;
	}

	browser = AddChild( layout, NewObject( manager->Classes[CLASS_LIST], NULL,
		GA_RelVerify, TRUE, LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_Labels, rows,
		LISTBROWSER_Selected, selected, LISTBROWSER_MinVisible, 5, TAG_END ), NULL );

	footer = AddChild( layout, NewObject( manager->Classes[CLASS_LAYOUT], NULL,
		LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_EvenSize, TRUE, TAG_END ), FixedHeight );

	if ( ( ! browser ) || ( ! footer ) || ( ! AddChild( footer, Button( manager, GADGET_PICK, "_Select" ), NULL ) ) ||
		( ! AddChild( footer, Button( manager, GADGET_PICK_CANCEL, "_Cancel" ), NULL ) ) )
	{
		goto done;
	}

	object = NewObject( manager->Classes[CLASS_WINDOW], NULL, WA_Title, title,
		WA_Width, 480, WA_AutoAdjust, TRUE, WA_Activate, TRUE, WA_DragBar, TRUE, WA_CloseGadget, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_RAWKEY,
		WINDOW_Position, WPOS_CENTERSCREEN, TAG_END );

	if ( ! object )
	{
		goto done;
	}

	SetAttrs( object, WINDOW_Layout, layout, TAG_END );

	layout = NULL;

	if ( IDoMethod( object, WM_OPEN, NULL ) )
	{
		picked = RunPicker( manager, object, browser );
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

	return ( picked );
}

// --

static void
PickDevice( struct Manager *manager, U32 type )
{
	struct PrefsPage *page;
	struct PickerItem *items;
	struct List rows;
	const struct PickerItem *picked;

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

	items = NULL;
	used = 0;
	selected = -1;

	NewList( & rows );

	entries = ReadChoices( manager, type, FALSE, & count, NULL );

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

	picked = ShowDevicePicker( manager, SectionNames[type], &rows, selected < 0 ? 0 : selected );

	if ( picked )
	{
		strcpy( page->Value, picked->Value );

		FormatButton( page, type );

		RefreshSetGadgetAttrs( (struct Gadget *) page->Custom, manager->Window, NULL,
			GA_Text, page->ButtonText, TAG_END );
	}

done:
	manager->ListBrowser->FreeListBrowserList( & rows );

	FreeVec( items );

	FreeVec( entries );
}

// --

static void
SwitchAudioOutput( struct Manager *manager, U32 slot, const struct AudioEndpoint *endpoint )
{
	struct USB2_AHIPlaybackRoute route;
	struct USB2_AHIPlaybackRouteUpdate update;

	if ( ( ! manager->USBStack ) || ( ! endpoint ) || ( endpoint->Direction != AUDIO_ENDPOINT_OUTPUT ) )
	{
		return;
	}

	if ( ( manager->USBStack->USB2_Attr_Get( 0, USB2Tag_Attr_AHIPlaybackRoute, &route, sizeof( route ) )
		!= sizeof( route ) ) || ( ! route.Workers ) )
	{
		return;
	}

	memset( &update, 0, sizeof( update ) );

	update.Action = USB2_AHI_ROUTE_REQUEST;
	update.Unit = slot;

	strcpy( update.Endpoint, endpoint->ID );

	if ( endpoint->Transport == AUDIO_TRANSPORT_BLUETOOTH )
	{
		snprintf( update.Name, sizeof( update.Name ), "%.63s", endpoint->Name );
	}

	if ( manager->USBStack->USB2_Attr_Set( 0, USB2Tag_Attr_AHIPlaybackRoute, &update, sizeof( update ) ) != sizeof( update ) )
	{
		ShowError( manager, "USB2 AHI could not switch the active playback session. The preset can still be saved." );
	}
}

// --

static void
SelectAudioUnit( struct Manager *manager, U32 slot )
{
	const struct AudioEndpoint *endpoint;
	struct AudioChoices *choices;
	struct USB2AudioUnitChoice previous;
	struct PrefsPage *page;
	struct Node *node;

	char previousValue[USB2_PREF_SELECTOR_SIZE];
	U32 previousMode;
	ULONG choice;
	ULONG data;
	ULONG index;
	S32 selected;

	if ( ! GetAttr( CHOOSER_Selected, manager->AudioUnitChooser[slot], &choice ) )
	{
		return;
	}

	node = GetHead( &manager->AudioChoices->Labels[slot] );

	for( index = 0; ( node ) && ( index < choice ); index++ )
	{
		node = GetSucc( node );
	}

	if ( ! node )
	{
		return;
	}

	data = 0;

	manager->Chooser->GetChooserNodeAttrs( node, CNA_UserData, &data, TAG_END );

	if ( ( choice ) && ( ! data ) )
	{
		RefreshSetGadgetAttrs( (struct Gadget *) manager->AudioUnitChooser[slot], manager->Window, NULL,
			CHOOSER_Selected, manager->AudioChoices->Selected[slot], TAG_END );

		return;
	}

	endpoint = (PTR) data;
	page = &manager->Pages[PAGE_AUDIO];
	previous = manager->AudioPresets[slot];
	previousMode = page->Mode;

	strcpy( previousValue, page->Value );

	EditAudioPreset( manager, slot, endpoint );

	choices = BuildAudioChoices( manager, manager->AudioEndpoints, manager->AudioEndpointCount );

	if ( ! choices )
	{
		manager->AudioPresets[slot] = previous;
		page->Mode = previousMode;

		strcpy( page->Value, previousValue );

		RefreshSetGadgetAttrs( (struct Gadget *) manager->AudioUnitChooser[slot], manager->Window, NULL,
			CHOOSER_Selected, manager->AudioChoices->Selected[slot], TAG_END );

		ShowError( manager, "Could not update the audio device choices." );

		return;
	}

	manager->AudioPresetsChanged = TRUE;

	SetAudioChoices( manager, choices );

	SwitchAudioOutput( manager, slot, endpoint );

	endpoint = FindAudioUnitEndpoint( manager, slot, manager->AudioEndpoints, manager->AudioEndpointCount );

	selected = endpoint ? (S32) ( endpoint - manager->AudioEndpoints ) : -1;

	RefreshSetGadgetAttrs( (struct Gadget *) manager->AudioList, manager->Window, NULL,
		LISTBROWSER_Selected, selected, TAG_END );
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
	U32 index;

	if ( ! manager->USBStack )
	{
		return;
	}

	if ( manager->USBStack->USB2_Attr_Get( 0, USB2Tag_Attr_KeyboardLocks, & locks, sizeof( locks ) ) == sizeof( locks ) )
	{
		locks &= USB2_KEYLOCK_NUM | USB2_KEYLOCK_CAPS;
	}
	else
	{
		locks = ~0U;
	}

	if ( locks != manager->KeyboardLocks )
	{
		manager->KeyboardLocks = locks;

		for ( index = 0; index < sizeof( LockStates ) / sizeof( LockStates[0] ); index++ )
		{
			text = ( locks == ~0U ) ? LockStates[index].Unavailable :
				( locks & LockStates[index].Flag ) ? LockStates[index].On : LockStates[index].Off;

			RefreshSetGadgetAttrs( (struct Gadget *) manager->LockStatus[index], manager->Window, NULL,
				GA_Text, text, TAG_END );
		}
	}
}

// --

static void
OpenUSBStack( struct Manager *manager )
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

	manager->USBStackIO = request;

	manager->USBStack = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );
}

// --

static void
LoadStackAudioLevels( struct Manager *manager )
{
	U32 unit;

	for( unit = 0; unit < USB2_AHI_UNIT_COUNT; unit++ )
	{
		manager->AudioVolume[unit] = USB2_AHI_PLAYBACK_VOLUME_FULL;
	}

	manager->AudioVolumeSupported = ( manager->USBStack ) && ( manager->Classes[CLASS_SLIDER] ) &&
		( manager->USBStack->USB2_Attr_Get( 0, USB2Tag_Attr_AHIUnitLevel, NULL, 0 ) == sizeof( U32 ) );

	for( unit = 0; ( manager->AudioVolumeSupported ) && ( unit < USB2_AHI_UNIT_COUNT ); unit++ )
	{
		if ( manager->USBStack->USB2_Attr_Get( unit, USB2Tag_Attr_AHIUnitLevel,
			&manager->AudioVolume[unit], sizeof( U32 ) ) != sizeof( U32 ) )
		{
			manager->AudioVolume[unit] = USB2_ReadAHIUnitLevel( IDOS, unit );
		}

		manager->OriginalAudioVolume[unit] = manager->AudioVolume[unit];
	}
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

	if ( ! manager->USBStack )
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

static ULONG
CurrentPolicyTab( const struct PolicyPage *page )
{
	ULONG selected;

	selected = POLICY_TAB_DEFAULT;

	if ( page->Tabs )
	{
		GetAttr( CLICKTAB_Current, page->Tabs, & selected );
	}

	return ( selected );
}

// --

static void
RefreshPolicyTab( struct Manager *manager, U32 type )
{
	struct PolicyPage *page;

	page = &manager->PolicyPages[type];

	if ( CurrentPolicyTab( page ) == POLICY_TAB_OVERRIDES )
	{
		if ( page->RowsDirty )
		{
			RebuildPolicyRows( manager, type, ~0U );
		}
		else
		{
			RefreshPolicyControls( manager, type );
		}
	}
	else if ( type == PAGE_KEYBOARD )
	{
		UpdateLockStatus( manager );
	}
}

// --

static void
SelectPage( struct Manager *manager )
{
	ULONG selected;
	U32 type;

	if ( ( ! GetAttr( LISTBROWSER_Selected, manager->Sections, & selected ) ) ||
		( selected >= VISIBLE_PAGE_COUNT ) )
	{
		return;
	}

	type = VisiblePages[selected];

	if ( type == manager->ActivePage )
	{
		return;
	}

	manager->ActivePage = type;

	if ( type == PAGE_ETHERNET )
	{
		manager->WiFiVisited = TRUE;
	}

	SetGadgetAttrs( (struct Gadget *) manager->PageGroup, manager->Window, NULL,
		PAGE_Current, selected, TAG_END );

	IDoMethod( manager->Object, WM_RETHINK );

	if ( type == PAGE_AUDIO )
	{
		RefreshAudioDevices( manager );
	}

	RefreshPolicyTab( manager, type );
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

			if ( gadget == GADGET_POLICY_TABS )
			{
				RefreshPolicyTab( manager, type );

				continue;
			}

			if ( ( gadget >= GADGET_NOTIFY_SOUND ) && ( gadget < GADGET_NOTIFY_FILE ) )
			{
				ULONG sound;
				U32 alert;

				alert = gadget - GADGET_NOTIFY_SOUND;

				if ( GetAttr( CHOOSER_Selected, manager->NotifySoundChooser[alert], &sound ) )
				{
					RefreshSetGadgetAttrs( (struct Gadget *) manager->NotifySoundPath[alert], manager->Window, NULL,
						GA_Disabled, sound != NOTIFY_SOUND_CUSTOM, TAG_END );
				}

				continue;
			}

			if ( ( gadget >= GADGET_NOTIFY_FILE ) && ( gadget <= GADGET_NOTIFY_LAST ) )
			{
				gfRequestFile( manager->NotifySoundPath[gadget - GADGET_NOTIFY_FILE], manager->Window );

				continue;
			}

			if ( gadget == GADGET_POLICY_DEVICE )
			{
				SelectPolicyDevice( manager, type );

				continue;
			}

			if ( ( gadget >= GADGET_QUIRK_FIRST ) && ( gadget <= GADGET_QUIRK_LAST ) )
			{
				ChangeQuirkField( manager, gadget - GADGET_QUIRK_FIRST );

				continue;
			}

			if ( gadget == GADGET_POLICY_CONNECTED )
			{
				SelectConnectedDevice( manager, type );

				continue;
			}

			if ( gadget == GADGET_POLICY_ADD )
			{
				AddPolicyID( manager, type );

				continue;
			}

			if ( gadget == GADGET_POLICY_REMOVE )
			{
				RemovePolicyOverride( manager, type );

				continue;
			}

			if ( ( gadget >= GADGET_POLICY_DEFAULT_MOUNT ) && ( gadget <= GADGET_POLICY_DEFAULT_PROTOCOL ) )
			{
				ChangePolicyDefault( manager, type, gadget );

				continue;
			}

			if ( ( gadget >= GADGET_POLICY_DEFAULT_LINE ) && ( gadget <= GADGET_POLICY_DEFAULT_LINE_LAST ) )
			{
				ChangeLineDefault( manager, type, gadget - GADGET_POLICY_DEFAULT_LINE );

				continue;
			}

			if ( ( gadget >= GADGET_POLICY_FIRST ) && ( gadget <= GADGET_POLICY_LAST ) )
			{
				ChangePolicyField( manager, type, gadget - GADGET_POLICY_FIRST );

				continue;
			}

			if ( ( type == PAGE_ETHERNET ) && ( manager->WiFiPanel ) &&
				( gadget >= GADGET_WIFI_PANEL ) && ( gadget < GADGET_WIFI_PANEL + 16 ) )
			{
				manager->WiFi->HandleProfilePanel( manager->WiFiPanel, manager->Window, gadget );

				continue;
			}

			if ( ( gadget >= GADGET_AUDIO_UNIT_LEVEL ) && ( gadget < GADGET_AUDIO_UNIT_CHOICE ) )
			{
				ApplyAudioVolume( manager, gadget - GADGET_AUDIO_UNIT_LEVEL, FALSE );

				continue;
			}

			if ( ( gadget >= GADGET_AUDIO_UNIT_CHOICE ) && ( gadget < GADGET_NOTIFY_SOUND ) )
			{
				SelectAudioUnit( manager, gadget - GADGET_AUDIO_UNIT_CHOICE );

				continue;
			}

			switch( gadget )
			{
				case GADGET_AUDIO_REFRESH:
					RefreshAudioDevices( manager );
					break;

				case GADGET_DEFAULT:
					if ( ( type != PAGE_AUDIO ) && ( DeviceNames[type] ) )
					{
						SelectMode( manager, type );
					}
					break;

				case GADGET_CUSTOM:
					if ( ( type != PAGE_AUDIO ) && ( DeviceNames[type] ) )
					{
						PickDevice( manager, type );
					}
					break;

				case GADGET_SAVE:
				case GADGET_USE:
					if ( ApplyDefaults( manager, gadget == GADGET_SAVE ) )
					{
						memcpy( manager->OriginalAudioVolume, manager->AudioVolume, sizeof( manager->AudioVolume ) );

						return;
					}
					break;

				case GADGET_CANCEL:
					return;
			}
		}

		if ( ( signals & timerMask ) && ( GetMsg( manager->LockTimerPort ) ) )
		{
			if ( ( manager->ActivePage == PAGE_KEYBOARD ) &&
				( CurrentPolicyTab( &manager->PolicyPages[PAGE_KEYBOARD] ) == POLICY_TAB_DEFAULT ) )
			{
				UpdateLockStatus( manager );
			}
			else if ( manager->ActivePage == PAGE_AUDIO )
			{
				if ( ++manager->AudioRefreshTicks >= 4 )
				{
					manager->AudioRefreshTicks = 0;

					RefreshAudioDevices( manager );
				}
			}

			ScheduleLockTimer( manager->LockTimer );
		}
	}
}

// --

static BOOL
OpenVolume( void )
{
	struct Library *base;
	struct WorkbenchIFace *workbench;

	BOOL opened;

	opened = FALSE;

	base = OpenLibrary( "workbench.library", 50 );

	if ( base )
	{
		workbench = (PTR) GetInterface( base, "main", 1, NULL );

		if ( workbench )
		{
			opened = ( workbench->OpenWorkbenchObjectA( "PROGDIR:/Tools/USB2Mixer", NULL ) ) ||
				( workbench->OpenWorkbenchObjectA( "SYS:Tools/USB2Mixer", NULL ) );

			DropInterface( (PTR) workbench );
		}

		CloseLibrary( base );
	}

	return ( opened );
}

// --

int
main( int argc, char **argv )
{
	struct Manager manager;
	struct Library *intuition;
	struct LayoutIFace *layout;

	S32 result;
	U32 index;

	result = RETURN_FAIL;

	memset( & manager, 0, sizeof( manager ) );

	manager.KeyboardLocks = ~0U;
	manager.ActivePage = VisiblePages[0];

	for ( index = 0; index < PAGE_COUNT; index++ )
	{
		NewList( &manager.PolicyPages[index].Devices );
	}

	NewList( & manager.SectionRows );

	NewList( & manager.AudioRows );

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

	if ( ( argc == 2 ) && ( ! strcasecmp( argv[1], "VOLUME" ) ) )
	{
		if ( OpenVolume() )
		{
			result = RETURN_OK;
		}
		else
		{
			ShowError( &manager, "Could not open USB2Mixer. Look for it in the USB2 Tools drawer." );
		}

		goto done;
	}

	manager.Port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! manager.Port )
	{
		goto done;
	}

	OpenUSBStack( & manager );

	manager.IO = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *manager.IO ),
		ASOIOR_ReplyPort, manager.Port, TAG_END );

	if ( ! manager.IO )
	{
		goto done;
	}

	for( index = 0; index < CLASS_COUNT; index++ )
	{
		manager.Bases[index] = OpenClass( ClassNames[index], 50, & manager.Classes[index] );

		if ( ( ! manager.Bases[index] ) && ( index != CLASS_SLIDER ) )
		{
			Printf( "Could not open %s.\n", ClassNames[index] );

			goto done;
		}
	}

	manager.Chooser = (PTR) GetInterface( (PTR) manager.Bases[CLASS_CHOOSER], "main", 1, NULL );

	if ( ! manager.Chooser )
	{
		goto done;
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

	LoadAudioPresets( &manager );

	RemoveDuplicateAudioPresets( &manager );

	manager.AudioChoices = BuildAudioChoices( &manager, NULL, 0 );

	if ( ! manager.AudioChoices )
	{
		goto done;
	}

	OpenWiFi( & manager );

	LoadStackAudioLevels( & manager );

	LoadDevicePolicies( & manager );

	if ( ( manager.ListBrowser ) && ( manager.PageClass ) && ( OpenManagerWindow( & manager ) ) )
	{
		OpenLockTimer( & manager );

		RefreshAudioDevices( &manager );

		RunWindow( & manager );

		for( index = 0; ( manager.AudioVolumeSupported ) && ( index < USB2_AHI_UNIT_COUNT ); index++ )
		{
			if ( manager.AudioVolume[index] != manager.OriginalAudioVolume[index] )
			{
				SetAudioVolume( &manager, index, manager.OriginalAudioVolume[index], FALSE, manager.AudioVolume[index] );
			}
		}

		result = RETURN_OK;
	}

done:
	CloseLockTimer( & manager );

	if ( manager.USBStack )
	{
		DropInterface( (PTR) manager.USBStack );
	}

	if ( manager.USBStackIO )
	{
		CloseDevice( manager.USBStackIO );

		FreeSysObject( ASOT_IOREQUEST, manager.USBStackIO );
	}

	if ( manager.Object )
	{
		DisposeObject( manager.Object );
	}

	if ( manager.Chooser )
	{
		FreeAudioChoices( &manager, manager.AudioChoices );

		DropInterface( (PTR) manager.Chooser );
	}

	FreeVec( manager.PolicyDevices );

	FreeVec( manager.DevicePrefs );

	FreeVec( manager.Quirks.Rules );

	FreeVec( manager.Quirks.Edits );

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

		manager.ListBrowser->FreeListBrowserList( &manager.AudioRows );

		FreeVec( manager.AudioEndpoints );

		if ( manager.AudioColumns )
		{
			manager.ListBrowser->FreeLBColumnInfo( manager.AudioColumns );
		}


		for ( index = 0; index < PAGE_COUNT; index++ )
		{
			manager.ListBrowser->FreeListBrowserList( &manager.PolicyPages[index].Devices );

			if ( manager.PolicyPages[index].Columns )
			{
				manager.ListBrowser->FreeLBColumnInfo( manager.PolicyPages[index].Columns );
			}
		}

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
