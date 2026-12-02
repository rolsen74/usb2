
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef USB2_LEGACY_UVC_CONTROLS_H
#define USB2_LEGACY_UVC_CONTROLS_H

#include "Legacy.h"

#define UVC_INPUT_TERMINAL 2
#define UVC_PROCESSING_UNIT 5
#define UVC_SET_CUR 0x01
#define UVC_GET_CUR 0x81
#define UVC_GET_MIN 0x82
#define UVC_GET_MAX 0x83
#define UVC_GET_RES 0x84
#define UVC_GET_INFO 0x86
#define UVC_GET_DEF 0x87
#define UVC_INFO_GET 0x01
#define UVC_INFO_SET 0x02
#define UVC_INFO_SET_DISABLED 0x24
#define UVC_INFO_ASYNC 0x10
#define UVC_CONTROL_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define UVC_CONTROL_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )

S32 Legacy_UVCHasControl( const struct LegacyTarget *target, U32 id, U8 type, U8 bit );

#endif
