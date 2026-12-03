
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/Wacom.h"

// --

void
Wacom_Buttons( struct WacomTablet *tablet, U8 buttons )
{
	struct USB2_HIDPointerButtons update;
	struct InputEvent event;

	static const U16 codes[] = { IECODE_LBUTTON, IECODE_RBUTTON, IECODE_MBUTTON };
	static const U16 qualifiers[] = { IEQUALIFIER_LEFTBUTTON, IEQUALIFIER_RBUTTON, IEQUALIFIER_MIDBUTTON };
	U32 changed;
	U32 index;
	U32 mask;

	changed = tablet->Buttons ^ buttons;

	if ( ! changed )
	{
		return;
	}

	update.Registration = tablet->Registration;
	update.Buttons = buttons;

	if ( tablet->USB->USB2_Attr_Set( tablet->InterfaceID, USB2Tag_Attr_HIDPointerButtons, &update, sizeof( update ) ) == sizeof( update ) )
	{
		tablet->StackButtons = TRUE;
		tablet->Buttons = buttons;

		return;
	}

	if ( tablet->StackButtons )
	{
		// Unregister releases any buttons owned by the shared HID path.
		return;
	}

	for( index = 0; index < sizeof( codes ) / sizeof( codes[0] ); index++ )
	{
		mask = 1U << index;

		if ( ! ( changed & mask ) )
		{
			continue;
		}

		event = ( struct InputEvent ){ .ie_Class = IECLASS_RAWMOUSE, .ie_Code = codes[index] };

		event.ie_Qualifier = tablet->InputIFace->PeekQualifier();

		if ( buttons & mask )
		{
			event.ie_Qualifier |= qualifiers[index];
		}
		else
		{
			event.ie_Code |= IECODE_UP_PREFIX;
			event.ie_Qualifier &= ~qualifiers[index];
		}

		tablet->Input->io_Command = IND_ADDEVENT;
		tablet->Input->io_Data = &event;
		tablet->Input->io_Length = sizeof( event );

		IExec->DoIO( (PTR) tablet->Input );
	}

	tablet->Buttons = buttons;
}

// --
