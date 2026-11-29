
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
Wacom_Position( struct WacomTablet *tablet, const struct WacomSample *sample )
{
	struct InputEvent event;
	struct IENewTablet position;
	struct TagItem tags[3];

	tags[0].ti_Tag = TABLETA_Pressure;
	tags[0].ti_Data = sample->Pressure;
	tags[1].ti_Tag = TABLETA_ButtonBits;
	tags[1].ti_Data = sample->Buttons;
	tags[2].ti_Tag = TAG_DONE;
	tags[2].ti_Data = 0;

	position = ( struct IENewTablet )
	{
		.ient_TabletX = sample->X,
		.ient_TabletY = sample->Y,
		.ient_RangeX = WACOM_MAX_X + 1,
		.ient_RangeY = WACOM_MAX_Y + 1,
		.ient_TagList = tags
	};

	event = ( struct InputEvent )
	{
		.ie_Class = IECLASS_NEWPOINTERPOS,
		.ie_SubClass = IESUBCLASS_NEWTABLET,
		.ie_Code = IECODE_NOBUTTON
	};

	event.ie_Qualifier = tablet->InputIFace->PeekQualifier();
	event.ie_EventAddress = &position;
	tablet->Input->io_Command = IND_WRITEEVENT;
	tablet->Input->io_Data = &event;
	tablet->Input->io_Length = sizeof( event );

	IExec->DoIO( (PTR) tablet->Input );
}

// --
