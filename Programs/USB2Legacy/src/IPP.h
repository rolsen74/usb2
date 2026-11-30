/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_IPP_H
#define USB2_LEGACY_IPP_H

#include "Legacy.h"

#define IPP_PATH "/ipp/print"
#define IPP_TIMEOUT 30000000U
#define IPP_RESPONSE_MAX ( 256U * 1024 )
#define IPP_REQUEST_ID 1

S32 IPP_ReadResponse( struct USB2_EPResource *in, U8 *body, U32 capacity );

#endif
