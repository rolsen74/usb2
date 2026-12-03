
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INC_PRIVATE_USB2_ALL_H
#error Include "usb2_all.h" first
#endif

#ifndef INC_PRIVATE_HCD_XHCI_H
#define INC_PRIVATE_HCD_XHCI_H

/***************************************************************************/

/***************************************************************************/

struct _XHCI
{
	struct XHCI_State * State;
};

#define XHCI_RING_TRBS 256
#define XHCI_ISO_PAIR_TRBS ( XHCI_RING_TRBS - 2 )
#define XHCI_ISO_FRAME_WINDOW 895U

struct XHCI_TRB
{
	U32 Parameter_Low;
	U32 Parameter_High;
	U32 Status;
	U32 Control;
};

struct XHCI_Ring
{
	struct XHCI_TRB * TRBs;
	struct XHCI_TRB * Unpublished;
	U32 Physical;
	U32 Enqueue;
	U32 Dequeue;
	U32 Cycle;
	U32 Consumer_Cycle;
};

struct XHCI_Buffer
{
	struct XHCI_Buffer * Next;
	PTR Memory;
	U32 Physical;
	U32 Offset;
	U32 Length;
	U32 Actual;
	U32 TRB_Physical;
	U32 Done;
	U32 Failed;
};

struct XHCI_Slot
{
	USB2_ID Function_ID;
	USB2_ID Parent_ID;
	PTR Input;
	PTR Output;
	U32 Input_Physical;
	U32 Output_Physical;
	U32 Slot_ID;
	U32 Address;
	U32 Speed;
	U32 Context_Entries;
	U32 EP0_Packet;
	U32 Hub_Configured;
	struct XHCI_Ring EndPoints[32];
};

struct XHCI_PortProtocol
{
	U8 Major;
	U8 Slot_Type;
	U8 Speed[16]; // Stack speed plus one, or zero for an unknown ID.
	U8 Speed_ID[4];
	U8 CustomSpeedIDs;
	U64 RxRate[16];
	U64 TxRate[16];
};

struct XHCI_State
{
	U32 Capability_Length;
	U8 Large_ESIT;
	U8 Contiguous_Frame_ID;
	U8 ISO_Lead_Frames;
	U32 Operational;
	U32 Runtime;
	U32 Doorbells;
	U32 Context_Size;
	U32 Max_Slots;
	U32 Max_Ports;
	U32 Legacy_Offset;
	U32 Legacy_Claimed;
	U32 Scratchpad_Count;
	U32 Scratchpad_Physical;
	U32 Scratchpad_MemID;
	U32 DCBAA_Physical;
	U32 ERST_Physical;
	PTR DCBAA;
	PTR ERST;
	PTR Scratchpad_Array;
	PTR * Scratchpads;
	struct XHCI_Ring Commands;
	struct XHCI_Ring Events;
	U32 Command_Physical;
	U32 Command_Completion;
	U32 Command_Slot;
	U32 Command_Done;
	struct XHCI_Slot * Slots[256];
	struct USB2_Signal Signal_Event;
	U8 Port_Reset_Change[256];
	struct XHCI_PortProtocol Port[256];
	U32 Iso_Empty_Ring;
	U32 Iso_Missed_Service;
};

/***************************************************************************/

extern const struct HCDFunctions XHCIFunctions;

/***************************************************************************/

#endif // INC_PRIVATE_HCD_XHCI_H
