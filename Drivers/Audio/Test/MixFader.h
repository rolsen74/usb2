
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef USB2_MIX_FADER_H
#define USB2_MIX_FADER_H

#include <intuition/classes.h>
#include <utility/tagitem.h>

#define MIXF_Level ( TAG_USER + 0x72000 )
#define MIXF_Muted ( TAG_USER + 0x72001 )
#define MIXF_Peak ( TAG_USER + 0x72002 )
#define MIXF_Active ( TAG_USER + 0x72003 )
#define MIXF_Title ( TAG_USER + 0x72004 )
#define MIXF_TitlePen ( TAG_USER + 0x72005 )
#define MIXF_PEAK_UNAVAILABLE (~0U)
#define MIXF_VOLUME_CHANGED 1
#define MIXF_MUTE_CHANGED 2

Class *Mix_MakeFaderClass( void );

#endif
