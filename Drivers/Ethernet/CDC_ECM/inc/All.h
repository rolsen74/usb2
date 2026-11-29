
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef CDC_ECM_ALL_H
#define CDC_ECM_ALL_H

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>
#include <proto/utility.h>

#include <devices/newstyle.h>
#include <devices/sana2.h>
#include <devices/sana2specialstats.h>
#include <exec/emulation.h>
#include <exec/execbase.h>
#include <interfaces/timer.h>

#include <stddef.h>
#include <string.h>

// --

#include "Types.h"
#include "Debug.h"
#define ETHERNET_MTU 1514
#include "Device.h"
#include "WiredChip.h"
#include "Unit.h"
#include "Sana2Commands.h"

#endif
