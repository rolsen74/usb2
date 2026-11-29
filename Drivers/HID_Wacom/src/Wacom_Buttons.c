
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
	struct InputEvent event;

	static const U16 codes[] = { IECODE_LBUTTON, IECODE_RBUTTON, IECODE_MBUTTON };
	static const U16 qualifiers[] = { IEQUALIFIER_LEFTBUTTON, IEQUALIFIER_RBUTTON, IEQUALIFIER_MIDBUTTON };
	U32 changed;
	U32 index;
	U32 mask;

	changed = tablet->Buttons ^ buttons;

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
