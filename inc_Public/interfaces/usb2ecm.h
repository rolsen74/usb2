
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INTERFACES_USB2ECM_H
#define INTERFACES_USB2ECM_H

#include <exec/types.h>

#define USB2_ETH_CMD_ECM_CONTROL 0x8013
#define USB2_ECM_CONTROL_VERSION 1

enum USB2ECMOperation
{
	USB2_ECM_GET_CAPABILITIES = 0,
	USB2_ECM_GET_STATISTIC,
	USB2_ECM_GET_POWER_FILTER,
	USB2_ECM_SET_POWER_FILTER,
	USB2_ECM_CLEAR_POWER_FILTER
};

/*
** Pass this structure in ios2_Data and its size in ios2_DataLength.
** Selector is a CDC ECM statistic code (1 through 29) or a zero-based filter index.
** Value returns the raw statistic or the device's active-filter status.
** SET takes a low-bit-first mask and pattern starting at the Ethernet destination address.
** The last pattern byte must be selected by the mask. Keep input buffers valid until reply.
** Power filters affect device state. Host wake signalling is managed outside this interface.
*/
struct USB2ECMControl
{
	ULONG Version;
	ULONG Operation;
	ULONG Selector;
	ULONG Value;
	ULONG Statistics;		// Bit (selector - 1) advertises a statistic.
	ULONG MulticastFilters;	// D15 indicates hash filtering. D14..D0 give the count.
	ULONG PowerFilters;
	ULONG MaskLength;
	const UBYTE *Mask;
	ULONG PatternLength;
	const UBYTE *Pattern;
};

#endif
