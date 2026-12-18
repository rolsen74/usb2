
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2_H
#define DEVICES_USB2_H

/***************************************************************************/

#include "proto/exec.h"

#include <stdint.h>

/***************************************************************************/

#pragma pack( 1 )

/***************************************************************************/

#undef LE_SWAP16
#define LE_SWAP16( x ) __builtin_bswap16 ( x )

#undef LE_SWAP32
#define LE_SWAP32( x ) __builtin_bswap32 ( x )

#undef LE_SWAP64
#define LE_SWAP64( x ) __builtin_bswap64 ( x )

#ifndef BE_SWAP16
#define BE_SWAP16( x ) ( x )
#endif

#ifndef BE_SWAP32
#define BE_SWAP32( x ) ( x )
#endif

#ifndef BE_SWAP64
#define BE_SWAP64( x ) ( x )
#endif

#ifndef USB2_ID
typedef uint64_t USB2_ID;
#endif

#ifndef MIN
#define MIN( x, y ) ( ( ( x ) < ( y ) ) ? ( x ) : ( y ) )
#endif

#ifndef MAX
#define MAX( x, y ) ( ( ( x ) > ( y ) ) ? ( x ) : ( y ) )
#endif

#ifndef U8
typedef uint8_t U8;
#endif

#ifndef U16
typedef uint16_t U16;
#endif

#ifndef U32
typedef uint32_t U32;
#endif

#ifndef U64
typedef uint64_t U64;
#endif

#ifndef S8
typedef int8_t S8;
#endif

#ifndef S16
typedef int16_t S16;
#endif

#ifndef S32
typedef int32_t S32;
#endif

#ifndef S64
typedef int64_t S64;
#endif

#ifndef PTR
typedef void * PTR;
#endif

#ifndef STR
typedef char * STR;
#endif

/***************************************************************************/

enum USBCLASS
{
	USBCLASS_None = 0x00,
	USBCLASS_Audio,
	USBCLASS_CDC_Control,
	USBCLASS_HID,
	// ..
	USBCLASS_Physical = 0x05,
	USBCLASS_Image,
	USBCLASS_Printer,
	USBCLASS_Mass_Storage,
	USBCLASS_HUB,
	USBCLASS_CDC_Data,
	USBCLASS_Smart_Card,
	// ..
	USBCLASS_Content_Security = 0x0D,
	USBCLASS_Video,
	USBCLASS_Personal_Healthcase,
	USBCLASS_AV_Device,
	USBCLASS_Billboard_Device,
	USBCLASS_TypeC_Bridge = 0x12,
	USBCLASS_Bulk_Display = 0x13,
	USBCLASS_MCTP = 0x14,
	USBCLASS_I3C = 0x3c,
	// ..
	USBCLASS_Diagnostic_Device = 0xDC,
	// ..
	USBCLASS_Wireless_Controller = 0xE0,
	// ..
	USBCLASS_Miscellaneous = 0xEF,
	// ..
	USBCLASS_Application_Specific = 0xFE,
	USBCLASS_Vendor_Specific
};

/***************************************************************************/

enum USBSPEED
{
	USBSPEED_Low = 0,
	USBSPEED_Full,
	USBSPEED_High,
	USBSPEED_Super,
};

/***************************************************************************/

// Standard Request Codes

enum
{
	REQCODE_Get_Status = 0,
	REQCODE_Clear_Feature,
	REQCODE_Reserved,
	REQCODE_Set_Feature,
	REQCODE_Reserved2,
	REQCODE_Set_Address,
	REQCODE_Get_Descriptor,
	REQCODE_Set_Descriptor,
	REQCODE_Get_Configuration,
	REQCODE_Set_Configuration,
	REQCODE_Get_Interface,
	REQCODE_Set_Interface,
	REQCODE_Synch_Frame,
};

// Descriptor Types

enum
{
	DSCTYPE_Device = 1,
	DSCTYPE_Configuration,
	DSCTYPE_String,
	DSCTYPE_Interface,
	DSCTYPE_EndPoint,
	DSCTYPE_Device_Qualifier,
	DSCTYPE_Other_Speed_Configuration,
	DSCTYPE_Interface_Power,
	DSCTYPE_OTG,
	DSCTYPE_Debug,
	DSCTYPE_Interface_Association,
	DSCTYPE_BOS = 0x0f,
	DSCTYPE_Device_Capability,
};

#define USB2_CAP_BILLBOARD 0x0d
#define USB2_CAP_BILLBOARD_MODE 0x0f
#define USB2_BILLBOARD_HEADER_SIZE 44

/***************************************************************************/

struct USB2_Descriptor
{
	U8 Length;
	U8 DescriptorType;
};

/***************************************************************************/

struct USB2_SetupData
{
	U8	RequestType;
	U8	RequestCode;
	U16 Value;
	U16 Index;
	U16 Length;
};

#define REQTYPE_Host_to_Device 0x00
#define REQTYPE_Device_to_Host 0x80
#define REQTYPE_Write		   REQTYPE_Host_to_Device
#define REQTYPE_Read		   REQTYPE_Device_to_Host

#define REQTYPE_Standard	   0x00
#define REQTYPE_Class		   0x20
#define REQTYPE_Vendor		   0x40

#define REQTYPE_Device		   0x00
#define REQTYPE_Interface	   0x01
#define REQTYPE_EndPoint	   0x02
#define REQTYPE_Other		   0x03

/***************************************************************************/

struct USB2_Device_Desc
{
	U8	Length;
	U8	DescriptorType;
	U16 USBVers;
	U8	DeviceClass;
	U8	DeviceSubClass;
	U8	DeviceProtocol;
	U8	MaxPacketSize0;
	U16 VendorID;
	U16 DeviceID;
	U16 DeviceVers;
	U8	ManufacturerStrNr;
	U8	DeviceStrNr;
	U8	SerialStrNr;
	U8	NumConfigurations;
};

/***************************************************************************/

struct USB2_DeviceQualifier_Desc
{
	U8	Length;
	U8	DescriptorType;
	U16 USB;
	U8	DeviceClass;
	U8	DeviceSubClass;
	U8	DeviceProtocol;
	U8	MaxPacketSize0;
	U8	NumConfigurations;
	U8	Reserved;
};

/***************************************************************************/

struct USB2_Config_Desc
{
	U8	Length;
	U8	DescriptorType;
	U16 TotalLength;
	U8	NumInterfaces;
	U8	ConfigurationValue;
	U8	ConfigurationStrNr;
	U8	Attributes;
	U8	MaxPower;
};

/***************************************************************************/

struct USB2_OtherSpeed_Desc
{
	U8	Length;
	U8	DescriptorType;
	U16 TotalLength;
	U8	NumInterfaces;
	U8	ConfigurationValue;
	U8	Configuration;
	U8	Attributes;
	U8	MaxPower;
};

/***************************************************************************/

struct USB2_Interface_Desc
{
	U8 Length;
	U8 DescriptorType;
	U8 InterfaceNumber;
	U8 AlternateSetting;
	U8 NumEndPoints;
	U8 InterfaceClass;
	U8 InterfaceSubClass;
	U8 InterfaceProtocol;
	U8 InterfaceStrNr;
};

/***************************************************************************/

struct USB2_EndPoint_Desc
{
	U8	Length;
	U8	DescriptorType;
	U8	EndPointAddress;
	U8	Attributes;
	U16 MaxPacketSize;
	U8	Interval;
};

#define EPADR_EndPoint_Mask	   0x0F

#define EPADR_Dir_Mask		   0x80
#define EPADR_Dir_Out		   0x00
#define EPADR_Dir_In		   0x80

#define EPADR_Dir_Number( x )  ( x & EPADR_EndPoint_Mask )

#define EPATT_Type_Mask		   0x03
#define EPATT_Type_Control	   0x00
#define EPATT_Type_Isochronous 0x01
#define EPATT_Type_Bulk		   0x02
#define EPATT_Type_Interrupt   0x03

/***************************************************************************/

struct USB2_String_Desc
{
	U8	Length;
	U8	DescriptorType;
	U16 LangID[];
};

/***************************************************************************/

// A Descriptor can max be 255 bytes (we use 256 for alignment)
// the HUB descriptor ends with two flexiable
// fields that depend on number of Ports
// I just make one large of max size
struct USB2_HUB_Desc
{
	U8	Length;
	U8	DescriptorType;
	U8	NbrPorts;
	U16 HubCharacteristics;
	U8	PwrOn2PwrGood; // Delay in 2ms units
	U8	HubContrCurrent;
	U8	Data[256 - 7];
};

struct USB2_HUB_SS_Desc
{
	U8	Length;
	U8	DescriptorType;
	U8	NbrPorts;
	U16 HubCharacteristics;
	U8	PwrOn2PwrGood; // Delay in 2ms units
	U8	HubContrCurrent;
	U8	HubHdrDecLat;
	U16 HubDelay;
	U8	DeviceRemovable[32]; // The SuperSpeed wire descriptor uses the first two bytes
};

/***************************************************************************/

struct USB2_HID_Desc
{
	U8 Length;
	U8 DescriptorType;

	U16 Version;
	U8	CountryCode;
	U8	NumDescriptors;

	struct
	{
		U8	Type;
		U16 Length;
	} Descriptors[1];
};

/***************************************************************************/

struct USB2_Association_Desc
{
	U8 Length;
	U8 DescriptorType;

	U8 FirstInterface;
	U8 InterfaceCount;

	U8 FunctionClass;
	U8 FunctionSubClass;
	U8 FunctionProtocol;
	U8 Function;
};

/***************************************************************************/

struct USB2_IORequest
{
	/* Standard */

	struct Message	io_Message;
	struct Device * io_Device;
	struct Unit *	io_Unit;
	U16				io_Command;
	U8				io_Flags;
	S8				io_Error;
	U32				io_Actual;
	U32				io_Length;
	PTR				io_Data;
	U32				io_Offset;

	/* USB */

	U32						io_SetupLength;
	struct USB2_SetupData * io_SetupData;

	U32 io_UserValue; // Not used by the stack
	PTR io_UserData;  // Not used by the stack

	U32 io_TimeOut; // 0 = No Timeout, 1 sec = 1.000.000

	U8 io_AddZeroPackets;
	U8 io_AllowShortPackets;
	union
	{
		U8 io_Pad[2];
		struct
		{
			U8 io_IsoFlags;
			U8 io_IsoReserved;
		};
	};

	// Optional isochronous packet lengths. One entry per service interval.
	// Slot stride is the maximum packet size times the transaction count.
	// SuperSpeed burst endpoints instead use wBytesPerInterval for the stride.
	// Single-packet SuperSpeed endpoints can transfer fewer bytes per slot.
	// For writes, supply each packet length before submitting. xHCI supports
	// zero-length intervals.
	// io_Length includes the full stride of every packet slot for such writes.
	// On EHCI and OHCI writes, io_Offset can report a scheduling gap in
	// microseconds between this request and the preceding batch.
	// For reads, the array receives the lengths on successful completion.
	// A failed interval is reported as USB2_ISO_PACKET_ERROR where supported.
	// Keep the array valid until the request returns.
	U16 * io_IsoPacketLengths;
	U32	  io_IsoPacketCount;

	/* Private Data Follows */
};

#define USB2_ISO_PACKET_ERROR 0xffffU
// Set in io_IsoFlags with an io_IsoPacketLengths array. The batch must start
// at the active batch's next service interval on this endpoint.
#define USB2_ISO_CONTINUE 0x01U
// Start an explicitly scheduled xHCI stream. Use USB2_ISO_CONTINUE for its
// following batches. Check USB2Tag_Attr_ISOContinuation before streaming.
#define USB2_ISO_STREAM_START 0x02U

enum USB2Error
{
	USB2Err_NoError = 0,

	USB2Err_Host_Stall		   = -10,
	USB2Err_Host_CRCError	   = -11,
	USB2Err_Host_HostError	   = -12,
	USB2Err_Host_Timeout	   = -13,
	USB2Err_Host_Overflow	   = -14,
	USB2Err_Host_RuntPacket	   = -15,
	USB2Err_Host_UnknownError  = -16,
	USB2Err_Host_NoBandWidth   = -17,
	USB2Err_Host_IllegalSpeed  = -18, // Internal Error
	USB2Err_Host_IllegalEPType = -19, // Internal Error

	USB2Err_Stack_DirectionError   = -20,
	USB2Err_Stack_UnknownCommand   = -21,
	USB2Err_Stack_NoMemory		   = -22,
	USB2Err_Stack_InvalidStructure = -23,
	USB2Err_Stack_FunctionNotFound = -24,
	USB2Err_Stack_EndPointNotFound = -25,
	USB2Err_Host_IsoDiscontinuity = -26,

	USB2Err_Device_Detached		   = -30,
	USB2Err_Device_OwnershipChange = -31, // Not an error
	USB2Err_Device_Nak			   = -32, // Not an error
};

/***************************************************************************/

struct USB2_Function
{
	// Stack Version 1.1

	USB2_ID HCD_ID; // ID of the Host Controller
	USB2_ID FKT_ID; // ID of the Device
};

struct USB2_Interface
{
	// Stack Version 1.1

	USB2_ID FKT_ID;	 // ID of the Device
	USB2_ID IFC_ID;	 // ID of the Interface
	U32		IFC_Num; // Interface Number
};

struct USB2_EndPoint
{
	U32 Private;
};

struct USB2_FDriver
{
	U32 Private;
};

/***************************************************************************/

struct USB2_DriverMessage
{
	U16							 VendorID;
	U16							 DeviceID;
	U32							 DriverQuirks;
	struct USB2IFace *			 IUSB2;
	struct USB2_Function *		 Function;
	struct USB2_Interface *		 Interface;
	struct USB2_Descriptor *	 ConfigDescriptors;
	struct USB2_Interface_Desc * InterfaceDescriptor;
	const char *				 ClassTitle;  // Class TITLE, borrowed during driver entry
	const char *				 ClassDriver; // Class DRIVER, borrowed during driver entry
	const char *				 ClassAlias;  // Optional class ALIAS, borrowed during driver entry
};

enum USB2_DriverStat
{
	// No error driver tells the stack to try next driver
	USB2_DStat_Unsupported,

	// General error during startup
	//	USBStartup_BindingError,

	// The driver ended normaly
	//	USBStartup_NormalShutdown,

	// The driver encountered one or more errors
	// and had to shutdown
	//	USBStartup_EmerhencyShutdown,

	// Task being promoted to a Process
	//	USBStartup_PromoteShutdown,
};

/***************************************************************************/

enum USB2_IORequestState
{
	USB2IO_Completed,
	USB2IO_Pending,
	USB2IO_Queued,
	USB2IO_Processing,
	USB2IO_Active
};

struct USB2_IORequestInfo
{
	U32 nm_Sequence;
	U32 nm_HCD_Index;
	U32 nm_Length;
	U32 nm_Actual;
	U16 nm_VendorID;
	U16 nm_ProductID;
	U16 nm_IOCommand;
	S8	nm_Error;
	U8	nm_Address;
	U8	nm_EndPoint;
	U8	nm_EndPointType;
	U16 nm_Interface; // 0xffff for device-level requests
	U16 nm_State;	  // enum USB2_IORequestState
};

struct USB2_ActiveIORequest
{
	USB2_ID					  FunctionID;
	struct USB2_IORequestInfo Info;
};

struct USB2_NotifyMessage
{
	struct Message nm_Message;
	U16			   nm_Type;
	U16			   nm_Command;
	USB2_ID		   nm_ID;

	union
	{
		struct
		{
			U32 nm_Type;
			U32 nm_Index;
		} nm_HCD;

		struct
		{
			USB2_ID nm_HCD_ID;
			U32		nm_PortNr;
			USB2_ID nm_Parent_ID;
		} nm_Function;

		struct
		{
			U32		nm_Config_Nr;
			USB2_ID nm_Config_StringID;
			USB2_ID nm_Function_ID;
			U32		nm_Interface_Nr;
			U32		nm_Interface_AltNr;
			USB2_ID nm_Interface_StringID;
		} nm_Interface;

		struct
		{
			PTR nm_Data;
		} nm_Promote;

		struct USB2_IORequestInfo nm_IORequest;
	} nm_Data;
};

enum USBNotifyTypes
{
	USBNT_Stack = 0,
	USBNT_HCD,
	USBNT_Function,
	USBNT_Interface,
	USBNT_IORequest,
	USBNT_Last
};

enum USBNotifyCommand
{
	USBNC_Adding = 0,
	USBNC_Updating,
	USBNC_Removing,
	USBNC_FullBooted,
	USBNC_Detached,
	USBNC_Promote,
	USBNC_Completed,
	USBNC_Last
};

/***************************************************************************/

struct USB2_EPResource // EndPoint Resource
{
	struct Node				 Node;	  // Node is not used by the USB Stack
	U16						 NodePad; // Unused Longword align
	struct USB2_EndPoint *	 EndPoint;
	struct USB2_IORequest ** IORequests;
	struct MsgPort *		 MsgPort;
	U32						 MsgPortBit;
	PTR *					 Buffers;
	U32						 BufferSize;
	struct USB2_SetupData *	 SetupData;
	U32						 EndPointMax; // EndPoint Max Packet size
};

/***************************************************************************/

struct USB2_Register
{
	// Stack Version 1.1

	struct MsgPort * Stack_MsgPort;
	U32				 Stack_MsgPortBit;

	struct USB2_EPResource * Res_Control;

	USB2_ID HCD_ID; // ID of the Host Controller
	USB2_ID FKT_ID; // ID of the Device

	// Struct may gow for future version
};

/***************************************************************************/

struct USB2_DeviceStatus
{
	U16 Stat;
};

#define USBSTATUS_Device_SelfPowered  0x01
#define USBSTATUS_Device_RemoteWakeup 0x02

struct USB2_InterfaceStatus
{
	U16 Stat;
};

// No flags for USBSTATUS_Interface_

struct USB2_EndPointStatus
{
	U16 Stat;
};

#define USBFEATURE_EndPoint_Halt 0x00

#define USBSTATUS_EndPoint_Halt	 0x01

/***************************************************************************/

#define USB2Tag_Dummy			 ( 0x84140000 )

#define USB2Tag_Stack_StartupTime ( USB2Tag_Dummy + 0 ) // [G.] struct TimeVal (ID 0)

#if 0
#define USB2Tag_Stack_Status	  ( USB2Tag_Dummy + 1 ) // v1.1  - U32

enum
{
	USB2Tag_Stat_Starting = 0,
	USB2Tag_Stat_Stopped,
	USB2Tag_Stat_Running,
	USB2Tag_Stat_Stopping,
	USB2Tag_Stat_Restarting,
};

#define USB2Tag_HCD_Type		  ( USB2Tag_Dummy + 2 ) // v1.1  - U32

#endif

enum USB2HCDType
{
	HCDTYPE_UHCI,	// PCI - USB 1.1
	HCDTYPE_OHCI,	// PCI - USB 1.1
	HCDTYPE_EHCI,	// PCI - USB 2.0
	HCDTYPE_XHCI,	// PCI - USB 3.x
	HCDTYPE_SAM440, // Onboard OHCI controller
	HCDTYPE_SAM460, // Onboard OHCI controller
	HCDTYPE_P5020,	// Onboard EHCI controller
	HCDTYPE_P5040,	// Onboard EHCI controller
	HCDTYPE_TABOR,	// Onboard EHCI controller
	HCDTYPE_Last
};

// -- + --
// -- Find Tags ( Function / Interface )

// -- FKT (v1.1), IFC (v1.1)
#define USB2Tag_Find_VendorID				 ( USB2Tag_Dummy + 1 ) // v1.1  - U32

// -- FKT (v1.1), IFC (v1.1)
#define USB2Tag_Find_DeviceID				 ( USB2Tag_Dummy + 2 ) // v1.1  - U32

// -- FKT (v1.1), IFC (v1.1)
#define USB2Tag_Find_SeeClaimed				 ( USB2Tag_Dummy + 3 ) // v1.1  - S32

// -- FKT (v1.1), IFC (v1.1)
#define USB2Tag_Find_Index					 ( USB2Tag_Dummy + 4 ) // v1.1  - U32

// -- IFC (v1.1), IFC (v1.1)
#define USB2Tag_Find_Class					 ( USB2Tag_Dummy + 6 ) // v1.1  - U32

// -- IFC (v1.1), IFC (v1.1)
#define USB2Tag_Find_SubClass				 ( USB2Tag_Dummy + 7 ) // v1.1  - U32

// A Find call can copy the public result into caller-owned storage and return that pointer.
#define USB2Tag_Find_Copy					 ( USB2Tag_Dummy + 8 )	// struct USB2_Function * or struct USB2_Interface *
#define USB2Tag_Find_FunctionID				 ( USB2Tag_Dummy + 9 )	// const USB2_ID *
#define USB2Tag_Find_InterfaceNumber		 ( USB2Tag_Dummy + 10 ) // U32, interface lookup only

// -- + --
// -- Function Driver

#define USB2Tag_FDriver_Type				 ( USB2Tag_Dummy + 51 ) // v1.1  - U32
#define USB2Val_FDriver_Device				 0
#define USB2Val_FDriver_Function			 1
#define USB2Val_FDriver_Interface			 2

#define USB2Tag_FDriver_Title				 ( USB2Tag_Dummy + 52 ) // v1.1  - STR

#define USB2Tag_FDriver_Class_Filename		 ( USB2Tag_Dummy + 53 ) // v1.1  - STR

#define USB2Tag_FDriver_Driver_Filename		 ( USB2Tag_Dummy + 54 ) // v1.1  - STR

#define USB2Tag_FDriver_Entry				 ( USB2Tag_Dummy + 55 ) // v1.1  - PTR

#define USB2Tag_FDriver_Priority			 ( USB2Tag_Dummy + 56 ) // v1.1  - U32

#define USB2Tag_FDriver_Class				 ( USB2Tag_Dummy + 57 ) // v1.1  - U32

#define USB2Tag_FDriver_SubClass			 ( USB2Tag_Dummy + 58 ) // v1.1  - U32

#define USB2Tag_FDriver_Protocol			 ( USB2Tag_Dummy + 59 ) // v1.1  - U32

#define USB2Tag_FDriver_VendorID			 ( USB2Tag_Dummy + 60 ) // U16, zero matches any vendor
#define USB2Tag_FDriver_DeviceID			 ( USB2Tag_Dummy + 61 ) // U16, zero matches any product
#define USB2Tag_FDriver_Alias				 ( USB2Tag_Dummy + 62 ) // STR, optional adapter selector

// -- + --
// -- Register

#define USB2Tag_Reg_DriverMessage			 ( USB2Tag_Dummy + 101 ) // v1.1  - struct USB2_DriverMessage *

#define USB2Tag_Reg_Function				 ( USB2Tag_Dummy + 102 ) // v1.1  - struct USB2_Function *

#define USB2Tag_Reg_Interface				 ( USB2Tag_Dummy + 103 ) // v1.1  - struct USB2_Interface *

#define USB2Tag_Reg_Title					 ( USB2Tag_Dummy + 104 ) // v1.1  - STR

#define USB2Tag_Reg_TimeOut					 ( USB2Tag_Dummy + 105 ) // U32, control timeout in microseconds

#define USB2Tag_Reg_InterfaceID				 ( USB2Tag_Dummy + 106 ) // const USB2_ID *

#define USB2Tag_Reg_FunctionID				 ( USB2Tag_Dummy + 107 ) // const USB2_ID * from USB2_Function.FKT_ID

// -- + --
// -- IORequest

#define USB2Tag_IOReq_TimeOut				 ( USB2Tag_Dummy + 151 ) // v1.1  - U32

#define USB2Tag_IOReq_MsgPort				 ( USB2Tag_Dummy + 152 ) // v1.1  - struct MsgPort *

#define USB2Tag_IOReq_EndPoint				 ( USB2Tag_Dummy + 153 ) // v1.1  - struct USB2_EndPoint *

#define USB2Tag_IOReq_AddZeroPacket			 ( USB2Tag_Dummy + 154 ) // v1.1  - U32 (TRUE/FALSE)

#define USB2Tag_IOReq_AllowShortPackets		 ( USB2Tag_Dummy + 155 ) // v1.1  - U32 (TRUE/FALSE)

// -- + --
// -- EndPoint Resource

#define USB2Tag_EPRes_TimeOut				 ( USB2Tag_Dummy + 201 ) // v1.1  - U32

#define USB2Tag_EPRes_MsgPort				 ( USB2Tag_Dummy + 202 ) // v1.1  - struct MsgPort *

#define USB2Tag_EPRes_EPType				 ( USB2Tag_Dummy + 203 ) // v1.1  - EPATT_Type_xxx

#define USB2Tag_EPRes_EPDirection			 ( USB2Tag_Dummy + 204 ) // v1.1  - EPADR_Dir_xxx

#define USB2Tag_EPRes_EndPointNr			 ( USB2Tag_Dummy + 205 ) // v1.1  - U32

#define USB2Tag_EPRes_InterfaceNr			 ( USB2Tag_Dummy + 206 ) // v1.1  - U32

#define USB2Tag_EPRes_BufferSize			 ( USB2Tag_Dummy + 207 ) // v1.1  - U32
#define USB2Val_BufferSize_MaxPacketSize	 -1
#define USB2Val_BufferSize_MaxPacketSize_2	 -2
#define USB2Val_BufferSize_MaxPacketSize_4	 -3
#define USB2Val_BufferSize_MaxPacketSize_8	 -4
#define USB2Val_BufferSize_MaxPacketSize_16	 -5
#define USB2Val_BufferSize_MaxPacketSize_32	 -6
#define USB2Val_BufferSize_MaxPacketSize_64	 -7
#define USB2Val_BufferSize_MaxPacketSize_128 -8
#define USB2Val_BufferSize_MaxPacketSize_256 -9

#define USB2Tag_EPRes_NrOfIORequest			 ( USB2Tag_Dummy + 208 ) // v1.1  - U32

#define USB2Tag_EPRes_AddZeroPacket			 ( USB2Tag_Dummy + 209 ) // v1.1  - U32 (TRUE/FALSE)

#define USB2Tag_EPRes_AllowShortPackets		 ( USB2Tag_Dummy + 210 ) // v1.1  - U32 (TRUE/FALSE)

// -- + --
// -- Attribute

#define USB2Tag_Attr_DeviceSize				 ( USB2Tag_Dummy + 251 ) // v1.1  - [G.] U32
#define USB2Tag_Attr_DeviceDesc				 ( USB2Tag_Dummy + 252 ) // v1.1  - [G.] struct USB2_Device_Desc

#define USB2Tag_Attr_HUBSize				 ( USB2Tag_Dummy + 253 ) // v1.1  - [G.] U32
#define USB2Tag_Attr_HUBDesc				 ( USB2Tag_Dummy + 254 ) // v1.1  - [G.] struct USB2_HUB_Desc

#define USB2Tag_Attr_ConfigSize				 ( USB2Tag_Dummy + 255 ) // v1.1  - [G.] U32
#define USB2Tag_Attr_ConfigDesc				 ( USB2Tag_Dummy + 256 ) // v1.1  - [G.] struct USB2_Config_Desc
#define USB2Tag_Attr_HUBPorts				 ( USB2Tag_Dummy + 257 ) // v1.1  - [G.] U32
#define USB2Tag_Attr_Speed					 ( USB2Tag_Dummy + 258 ) // [G.] U32, enum USBSPEED
#define USB2Tag_Attr_ManufacturerStr		 ( USB2Tag_Dummy + 259 ) // [G.] Raw USB string descriptor
#define USB2Tag_Attr_ProductStr				 ( USB2Tag_Dummy + 260 ) // [G.] Raw USB string descriptor
#define USB2Tag_Attr_SerialStr				 ( USB2Tag_Dummy + 261 ) // [G.] Raw USB string descriptor
#define USB2Tag_Attr_HCDType				 ( USB2Tag_Dummy + 262 ) // [G.] U32, enum USB2HCDType
#define USB2Tag_Attr_PortPath				 ( USB2Tag_Dummy + 263 ) // [G.] struct USB2_PortPath
// Function ID. Returns required bytes including NUL, or 0 if unavailable.
// A sufficiently large buffer receives comma-separated driver names.
#define USB2Tag_Attr_DriverMatches			 ( USB2Tag_Dummy + 264 ) // [G.] char[]
// Same buffer contract as DriverMatches. Function IDs report device-wide
// titles, interface IDs report titles for that interface's active setting.
#define USB2Tag_Attr_DriverTitles			 ( USB2Tag_Dummy + 265 ) // [G.] char[]
// Function ID. Same buffer contract, with titles for all matching driver types.
#define USB2Tag_Attr_DriverTitleSummary		 ( USB2Tag_Dummy + 266 ) // [G.] char[]

// For a USBNT_IORequest subscription. Interface rules override function rules,
// and function rules override HCD rules.
// With no matching rule, capture is disabled. The stack copies the target list.
#define USB2Tag_Attr_IOCaptureFilter		 ( USB2Tag_Dummy + 267 ) // [S.] struct USB2_IOCaptureFilter
// Stack-wide snapshot (ID 0). Returns required bytes and copies only whole records.
#define USB2Tag_Attr_ActiveIORequests		 ( USB2Tag_Dummy + 268 ) // [G.] struct USB2_ActiveIORequest[]
#define USB2Tag_Attr_StackInfo				 ( USB2Tag_Dummy + 269 ) // [G.] struct USB2_StackInfo (ID 0)

// Snapshot for all gamepads (ID 0) or one interface. Copies only whole records.
#define USB2Tag_Attr_HIDGamepads			 ( USB2Tag_Dummy + 270 )

// Stack-wide Num Lock mode (ID 0). [S.] U32, enum USB2NumLockMode.
#define USB2Tag_Attr_NumLockMode			 ( USB2Tag_Dummy + 271 )

enum USB2NumLockMode
{
	USB2_NUMLOCK_TOGGLE,
	USB2_NUMLOCK_ON,
	USB2_NUMLOCK_OFF,
	USB2_NUMLOCK_COUNT
};

// Stack-wide Caps Lock mode (ID 0). [S.] U32, enum USB2CapsLockMode.
#define USB2Tag_Attr_CapsLockMode ( USB2Tag_Dummy + 272 )

enum USB2CapsLockMode
{
	USB2_CAPSLOCK_TOGGLE,
	USB2_CAPSLOCK_IGNORE,
	USB2_CAPSLOCK_DOUBLE_TAP,
	USB2_CAPSLOCK_COUNT
};

// Current USB2 keyboard lock state (ID 0). [G.] U32, USB2_KEYLOCK_* flags.
#define USB2Tag_Attr_KeyboardLocks ( USB2Tag_Dummy + 273 )
#define USB2Tag_Attr_DevicePrefs ( USB2Tag_Dummy + 274 ) // [GS] struct USB2_DevicePrefs, ID 0
// Stack-wide snapshot (ID 0). Returns required bytes and copies only whole records.
#define USB2Tag_Attr_DriverClassRules ( USB2Tag_Dummy + 275 ) // [G.] struct USB2_DriverClassRule[]
#define USB2Tag_Attr_MemoryUsage ( USB2Tag_Dummy + 276 ) // [G.] struct USB2_MemoryUsage, ID 0
// Stack-wide snapshot (ID 0). Returns required bytes and copies only whole records.
#define USB2Tag_Attr_MemoryPools ( USB2Tag_Dummy + 277 ) // [G.] struct USB2_MemoryPoolStats[]
#define USB2Tag_Attr_Notifications ( USB2Tag_Dummy + 278 ) // [GS] U32 flags, ID 0
#define USB2Tag_Attr_NotificationPrefs ( USB2Tag_Dummy + 279 ) // [GS] struct USB2_NotificationPrefs, ID 0
#define USB2Tag_Attr_MSDQuirks ( USB2Tag_Dummy + 280 ) // [GS] ID 0, Get rules, Set session overrides
// Billboard snapshots. A NULL buffer queries the available byte count.
#define USB2Tag_Attr_BOSDesc ( USB2Tag_Dummy + 281 ) // [G.] Raw BOS descriptor set
#define USB2Tag_Attr_BillboardStrings ( USB2Tag_Dummy + 282 ) // [G.] String index byte, then raw string descriptor, repeated
#define USB2Tag_Attr_HIDGamepadCaps ( USB2Tag_Dummy + 283 ) // [G.] struct USB2_GamepadCaps[], ID 0 or interface ID
// [G.] struct USB2_PIDReport[], ID 0 or interface ID. Copies whole records.
#define USB2Tag_Attr_PIDReports ( USB2Tag_Dummy + 284 )
// [S.] Synchronous struct USB2_PIDTransfer, by interface ID. Reads update Data in place.
#define USB2Tag_Attr_PIDTransfer ( USB2Tag_Dummy + 285 )
// [S.] Synchronous struct USB2_DFUDetach, by claimed runtime interface ID.
// Attr_Set returns the struct size when recognized. Check Result for the outcome.
#define USB2Tag_Attr_DFUDetach ( USB2Tag_Dummy + 286 )
// [G.] struct USB2_PIDPool[], filtered by interface ID. Copies whole records.
#define USB2Tag_Attr_PIDPools ( USB2Tag_Dummy + 287 )
// [S.] Synchronous selective USB power request on a claimed interface.
#define USB2Tag_Attr_PortPower ( USB2Tag_Dummy + 295 )
// [G.] struct USB2_GamepadCollection[], ID zero or interface ID.
#define USB2Tag_Attr_HIDGamepadCollections ( USB2Tag_Dummy + 296 )
// [G.] struct USB2_HIDTouchFrame[], ID zero or interface ID.
#define USB2Tag_Attr_HIDTouchFrames ( USB2Tag_Dummy + 297 )
// [GS] struct USB2_HIDTouchCalibration, by touchscreen interface ID.
#define USB2Tag_Attr_HIDTouchCalibration ( USB2Tag_Dummy + 298 )
// [G.] struct USB2_HIDReport[], ID zero or interface ID.
#define USB2Tag_Attr_HIDReports ( USB2Tag_Dummy + 299 )
// [S.] Synchronous struct USB2_HIDReportTransfer, by interface ID.
#define USB2Tag_Attr_HIDReportTransfer ( USB2Tag_Dummy + 300 )
// [G.] Oldest to newest completed frames per collection, ID zero or interface ID.
#define USB2Tag_Attr_HIDTouchHistory ( USB2Tag_Dummy + 301 )
// [S.] struct USB2_HIDPointerButtons, by claimed interface ID, from the registration's task.
#define USB2Tag_Attr_HIDPointerButtons ( USB2Tag_Dummy + 302 )
// [G.] Raw HID report descriptor. ID is the interface. Size query or full copy.
#define USB2Tag_Attr_HIDReportDescriptor ( USB2Tag_Dummy + 303 )
// [G.] struct USB2_PIDState[], ID zero or interface ID. Copies whole records.
#define USB2Tag_Attr_PIDStates ( USB2Tag_Dummy + 304 )
// [G.] struct USB2_PIDReportInfo[], ID zero or interface ID.
#define USB2Tag_Attr_PIDReportInfo ( USB2Tag_Dummy + 305 )
// [S.] Paired Create New Effect and Block Load Feature transfers by interface ID.
// Returns the full buffer size if both transfers succeed. Decode the Block Load status separately.
#define USB2Tag_Attr_PIDAllocate ( USB2Tag_Dummy + 306 )
// [G.] struct USB2_PIDPoolInfo[], filtered by interface ID. Copies whole records.
#define USB2Tag_Attr_PIDPoolInfo ( USB2Tag_Dummy + 307 )
#define USB2Tag_Attr_USBAddress ( USB2Tag_Dummy + 308 ) // [G.] U32, assigned device address
#define USB2Tag_Attr_ActiveAlternate ( USB2Tag_Dummy + 309 ) // [G.] U32, interface ID
// [GS] AHI peak by unit. Capture IDs start at USB2_AHI_UNIT_COUNT.
// Set takes 0..32768. Get returns the peak in the low word and a change counter above it.
#define USB2Tag_Attr_AHIUnitPeak ( USB2Tag_Dummy + 310 )
// [GS] Master PCM playback peak before per-output gain and mute, ID zero. Same format as AHIUnitPeak.
#define USB2Tag_Attr_AudioPlaybackPeak ( USB2Tag_Dummy + 311 )
// [GS] Peak of completed USB Audio PCM capture reads, ID zero. Same value format as AHIUnitPeak.
#define USB2Tag_Attr_AudioCapturePeak ( USB2Tag_Dummy + 312 )
// [G.] Highest recent master playback peak across outputs, ID zero.
#define USB2Tag_Attr_AudioPlaybackPeakWindow ( USB2Tag_Dummy + 313 )

struct USB2_AudioPeakWindow
{
	U32 Previous; // Prior packed result, or zero when opening a meter.
	U32 Peak; // Low word holds the peak. High word holds the latest sequence.
};

struct USB2_HIDPointerButtons
{
	struct USB2_Register *Registration;
	U32 Buttons; // Bits 0 to 4, complete current state.
};

enum USB2PortPowerOperation
{
	USB2_PORT_POWER_STATUS,
	USB2_PORT_POWER_SUSPEND,
	USB2_PORT_POWER_RESUME,
};

#define USB2_PORT_POWER_ARM_WAKE 0x0001U
#define USB2_PORT_POWER_SUSPENDED 0x0001U
#define USB2_PORT_POWER_WAKE_ARMED 0x0002U
#define USB2_PORT_POWER_REMOTE_RESUME 0x0004U
#define USB2_PORT_POWER_UNKNOWN 0x0008U // Port transition could not be verified.
#define USB2_PORT_POWER_WAKE_UNKNOWN 0x0010U // Device wake setting could not be verified.
#define USB2_PORT_POWER_TRANSITION 0x0020U // Attr_Get only, while a request holds the I/O fence.
#define USB2_PORT_POWER_BLOCKED ( USB2_PORT_POWER_SUSPENDED | USB2_PORT_POWER_UNKNOWN )
#define USB2_PORT_POWER_WAKE_PENDING ( USB2_PORT_POWER_WAKE_ARMED | USB2_PORT_POWER_WAKE_UNKNOWN )

struct USB2_PortPower
{
	struct USB2_Register *Registration;
	U32 Operation;
	U32 Flags;
	U32 State;
	S32 Result;
};
// [S.] Synchronous struct USB2_PIDGain, by interface ID. Returns the struct size on success.
#define USB2Tag_Attr_PIDGain ( USB2Tag_Dummy + 288 )
// Stack-wide USB2 AHI playback trim. Get returns a U32 percentage. Set takes USB2_AHIPlaybackVolume.
#define USB2Tag_Attr_AHIPlaybackVolume ( USB2Tag_Dummy + 289 )
#define USB2_AHI_PLAYBACK_VOLUME_FULL 100U
#define USB2_AHI_PLAYBACK_VOLUME_CURRENT (~0U) // With Save, persist the current gain.

struct USB2_AHIPlaybackVolume
{
	U32 Percent;
	U32 Save;
};

// Get returns the volume percentage with the mute bit. Set takes USB2_AHIPlaybackControl.
#define USB2Tag_Attr_AHIPlaybackControl ( USB2Tag_Dummy + 290 )
// The same control can address any USB2 AHI unit.
#define USB2Tag_Attr_AHIUnitControl USB2Tag_Attr_AHIPlaybackControl
#define USB2_AHI_PLAYBACK_MUTED 0x80U
#define USB2_AHI_PLAYBACK_UNCONDITIONAL (~0U)

struct USB2_AHIPlaybackControl
{
	U32 Level;
	U32 Save; // Save persists the percentage. Mute applies for the current boot.
	U32 Expected; // If supplied, skip the update when the live level differs.
};

#define USB2Tag_Attr_AHIPlaybackRoute ( USB2Tag_Dummy + 291 )
#define USB2_AHI_ROUTE_TEXT_SIZE 64

enum USB2AHIRouteState
{
	USB2_AHI_ROUTE_IDLE,
	USB2_AHI_ROUTE_STARTING,
	USB2_AHI_ROUTE_PLAYING,
	USB2_AHI_ROUTE_PENDING,
	USB2_AHI_ROUTE_SWITCHING,
	USB2_AHI_ROUTE_FAILED
};

struct USB2_AHIPlaybackRoute
{
	U32 Workers;
	U32 State;
	U32 ActiveUnit;
	U32 Generation;
	char Target[USB2_AHI_ROUTE_TEXT_SIZE]; // Endpoint ID as listed by usb2audio.device.
	char TargetName[USB2_AHI_ROUTE_TEXT_SIZE]; // Concrete Bluetooth peer as listed.
	char Active[USB2_AHI_ROUTE_TEXT_SIZE]; // Opened endpoint name, or empty.
	U32 TargetPreset;
};

#define USB2Tag_Attr_AHIUnitLevel ( USB2Tag_Dummy + 292 )
// Function ID. USB2HCDType giving the controller implementation, independent of board model.
#define USB2Tag_Attr_HCDController ( USB2Tag_Dummy + 293 )
struct USB2_ISOContinuation
{
	U32 MaxPairUsecs; // Allowance for two batches, each using count * service interval.
	U16 MaxInCapacity;
	U16 MaxOutCapacity;
	U16 MaxBatchPackets; // Zero if the controller imposes no additional packet limit.
	U16 MinBatchUsecs; // Minimum duration for a batch in a two-batch stream.
};

// Function ID. USB2_ISOContinuation limits for this device and its controller.
// Returns zero bytes if the controller does not support continuity for this device.
#define USB2Tag_Attr_ISOContinuation ( USB2Tag_Dummy + 294 )
#define USB2_AHI_UNIT_COUNT 5
// ID selects unit 0–4. Get returns a U32 percentage, Set takes USB2_AHIPlaybackControl.

enum USB2AHIRouteAction
{
	USB2_AHI_ROUTE_REGISTER,
	USB2_AHI_ROUTE_REPORT,
	USB2_AHI_ROUTE_REQUEST,
	USB2_AHI_ROUTE_CLAIM,
	USB2_AHI_ROUTE_UNREGISTER
};

struct USB2_AHIPlaybackRouteUpdate
{
	U32 Action;
	U32 State;
	U32 Unit;
	U32 Generation;
	char Endpoint[USB2_AHI_ROUTE_TEXT_SIZE];
	char Name[USB2_AHI_ROUTE_TEXT_SIZE];
};

enum USB2DFUDetachResult
{
	USB2_DFU_DETACH_OK,
	USB2_DFU_DETACH_UNSUPPORTED,
	USB2_DFU_DETACH_BUSY,
	USB2_DFU_DETACH_GONE,
	USB2_DFU_DETACH_REQUEST_FAILED,
	USB2_DFU_DETACH_DEADLINE,
	USB2_DFU_DETACH_RESET_FAILED,
	USB2_DFU_DETACH_ENUM_FAILED
};

struct USB2_DFUDetach
{
	struct USB2_Register *Registration;
	USB2_ID FunctionID; // Valid on OK. ID of the function re-enumerated on the same port.
	U32 Result;
};

#define USB2_HID_REPORT_INPUT 1
#define USB2_HID_REPORT_OUTPUT 2
#define USB2_HID_REPORT_FEATURE 3
#define USB2_HID_REPORT_WRITABLE ( 1U << 0 )
#define USB2_HID_REPORT_PID_STATE ( 1U << 1 ) // Read returns the latest interrupt sample.

struct USB2_HIDReport
{
	USB2_ID InterfaceID;
	U32 Collection;
	U32 Usage;
	U16 Length; // Includes the report ID prefix when present.
	U8 ReportID;
	U8 ReportType;
	U32 Flags;
};

struct USB2_HIDReportTransfer
{
	U8 ReportID;
	U8 ReportType;
	U8 Read;
	U8 Reserved;
	U8 Data[];
};

enum USB2PIDStateField
{
	USB2_PID_STATE_PLAYING,
	USB2_PID_STATE_PAUSED,
	USB2_PID_STATE_ENABLED,
	USB2_PID_STATE_SAFETY,
	USB2_PID_STATE_OVERRIDE,
	USB2_PID_STATE_POWER,
	USB2_PID_STATE_EFFECT,
	USB2_PID_STATE_FIELD_COUNT
};

struct USB2_PIDState
{
	USB2_ID InterfaceID;
	U32 Sequence; // Zero until the first sample.
	U32 Seconds; // Timestamp in system uptime.
	U32 Microseconds;
	U32 Fields; // Bit per USB2PIDStateField decoded in this sample.
	U32 Flags; // Boolean values, indexed by USB2PIDStateField.
	U32 Effect; // Effect index or handle when its field bit is set.
	U8 ReportID;
	U8 Valid; // Cleared on interrupt recovery.
	U8 Reserved[2];
};

#define USB2_PID_OUTPUT  2
#define USB2_PID_FEATURE 3

struct USB2_PIDReport
{
	USB2_ID InterfaceID;
	U16 Length;
	U8 ReportID;
	U8 ReportType;
};

struct USB2_PIDReportInfo
{
	USB2_ID InterfaceID;
	U32 Usage; // Full PID logical collection usage, or zero when unknown or ambiguous.
	U16 Length;
	U8 ReportID;
	U8 ReportType;
};

#define USB2_PID_ROLE_BLOCK_LOAD 0x000f0089U
#define USB2_PID_ROLE_CREATE_EFFECT 0x000f00abU

struct USB2_PIDAllocate
{
	U16 CreateLength;
	U16 LoadLength;
	U8 CreateID;
	U8 LoadID;
	U8 Created; // Set on confirmed Create transfer, even if Load fails.
	U8 Reserved;
	U8 Data[]; // Complete Create Feature bytes followed by space for complete Block Load Feature.
};

struct USB2_PIDTransfer
{
	U8 ReportID;
	U8 ReportType;
	U8 Read;
	U8 Reserved;
	U8 Data[];
};
#define USB2_PID_GAIN_READ_FEATURE 0
#define USB2_PID_GAIN_VERIFY_FEATURE 1
#define USB2_PID_GAIN_WRITE_OUTPUT 2

// Output writes confirm transfer only. Minimum and Maximum are outputs.
struct USB2_PIDGain
{
	U32 Value;
	U32 Minimum;
	U32 Maximum;
	U8 ReportID;
	U8 Write;
	U8 Reserved[2];
};

enum USB2PIDPoolField
{
	USB2_PID_POOL_RAM_SIZE,
	USB2_PID_POOL_MAX_EFFECTS,
	USB2_PID_POOL_DEVICE_MANAGED,
	USB2_PID_POOL_SHARED_BLOCKS,
	USB2_PID_POOL_FIELD_COUNT
};

struct USB2_PIDPool
{
	U32 BitOffset[USB2_PID_POOL_FIELD_COUNT]; // LSB-first from byte 0, including any report ID byte.
	U8 BitSize[USB2_PID_POOL_FIELD_COUNT]; // Zero means the field is absent.
	U16 Length; // Includes the report ID byte when ReportID is nonzero.
	U8 ReportID;
	U8 Reserved;
};

enum USB2PIDPoolInfoField
{
	USB2_PID_POOL_ROM_SIZE = USB2_PID_POOL_FIELD_COUNT,
	USB2_PID_POOL_ROM_EFFECT_COUNT,
	USB2_PID_POOL_ALIGNMENT,
	USB2_PID_POOL_EFFECT_SIZE,
	USB2_PID_POOL_ENVELOPE_SIZE,
	USB2_PID_POOL_CONDITION_SIZE,
	USB2_PID_POOL_CUSTOM_SIZE,
	USB2_PID_POOL_PERIODIC_SIZE,
	USB2_PID_POOL_CONSTANT_SIZE,
	USB2_PID_POOL_RAMP_SIZE,
	USB2_PID_POOL_INFO_FIELD_COUNT
};

struct USB2_PIDPoolInfo
{
	U32 BitOffset[USB2_PID_POOL_INFO_FIELD_COUNT];
	U8 BitSize[USB2_PID_POOL_INFO_FIELD_COUNT];
	U16 Length;
	U8 ReportID;
	U8 Reserved;
};

#define USB2_MSD_QUIRK_PREFER_BOT   ( 1U << 0 )
#define USB2_MSD_QUIRK_SINGLE_LUN   ( 1U << 1 )
#define USB2_MSD_QUIRK_FIX_CAPACITY ( 1U << 2 )
#define USB2_MSD_QUIRK_READ_RESIDUE ( 1U << 3 )
#define USB2_MSD_QUIRK_MASK ( USB2_MSD_QUIRK_PREFER_BOT | USB2_MSD_QUIRK_SINGLE_LUN | USB2_MSD_QUIRK_FIX_CAPACITY | USB2_MSD_QUIRK_READ_RESIDUE )

// Set an array of model overrides. Mask selects forced bits; Flags turns them on.
// Zero Mask restores built-in behavior for that model. Changes last until reboot.
struct USB2_MSDQuirkOverride
{
	U16 VendorID;
	U16 ProductID;
	U16 Mask;
	U16 Flags;
};

// Get returns required bytes and copies only whole records.
struct USB2_MSDQuirkRule
{
	struct USB2_MSDQuirkOverride Override;
	U16 FirstVersion;
	U16 LastVersion;
	U16 BuiltIn;
	U16 Reserved;
};

#define USB2_NOTIFY_SOUND ( 1U << 0 )
#define USB2_NOTIFY_DESKTOP ( 1U << 1 )
#define USB2_NOTIFY_MASK ( USB2_NOTIFY_SOUND | USB2_NOTIFY_DESKTOP )
#define USB2_NOTIFY_PATH_SIZE 512

enum USB2_NotificationEvent
{
	USB2_NOTIFY_ADDED,
	USB2_NOTIFY_REMOVED,
	USB2_NOTIFY_EVENTS
};

struct USB2_NotificationPrefs
{
	U32 Mode[USB2_NOTIFY_EVENTS];
	char SoundPath[USB2_NOTIFY_EVENTS][USB2_NOTIFY_PATH_SIZE];
};

#define USB2_KEYLOCK_NUM  ( 1U << 0 )
#define USB2_KEYLOCK_CAPS ( 1U << 1 )

struct USB2_DriverClassRule
{
	S32 Priority;
	S16 Class; // -1 matches any class.
	S16 SubClass;
	S16 Protocol;
	U16 VendorID; // Zero matches any vendor.
	U16 ProductID; // Zero matches any product.
	U16 Reserved;
	char Title[256];
};

struct USB2_MemoryBytes
{
	U64 InUse;    // Bytes occupied by live objects or requested I/O buffers.
	U64 Reserved; // Bytes retained in pool objects or DMA backing allocations.
};

struct USB2_MemoryUsage
{
	struct USB2_MemoryBytes ObjectPools;
	struct USB2_MemoryBytes DMAPools;
	struct USB2_MemoryBytes DMAIOBuffers;
};

struct USB2_MemoryPoolStats
{
	char Name[32];
	struct USB2_MemoryBytes Bytes;
	U32 Allocated; // Includes cached objects or free chunks.
	U32 InUse;
};

#define USB2_GAMEPAD_AXES 6

struct USB2_GamepadState
{
	USB2_ID InterfaceID;
	U32 Sequence; // Zero until the first input report.
	U32 Buttons; // HID Button usages 1 through 32.
	U32 AxisMask;
	S16 Axes[USB2_GAMEPAD_AXES]; // X, Y, Z, Rx, Ry, Rz. -32768 to 32767.
	S8 Hat; // -1 neutral, 0 north, then clockwise through 7.
	U8 Reserved;
};

#define USB2_GAMEPAD_HAS_HAT     ( 1U << 0 )
#define USB2_GAMEPAD_PID_OUTPUT  ( 1U << 1 )
#define USB2_GAMEPAD_PID_FEATURE ( 1U << 2 )

struct USB2_GamepadCaps
{
	USB2_ID InterfaceID;
	U32 Usage;      // HID application usage, including its usage page.
	U32 AxisMask;   // Same axis order as USB2_GamepadState.
	U32 ButtonMask; // HID Button usages 1 through 32.
	U32 Flags;      // USB2_GAMEPAD_* capabilities advertised by the descriptor.
};

struct USB2_GamepadCollection
{
	U32 Collection; // One-based application collection ordinal on the interface.
	struct USB2_GamepadCaps Caps;
	struct USB2_GamepadState State;
};

#define USB2_HID_TOUCH_MAX_CONTACTS 32
#define USB2_HID_TOUCH_TRUNCATED ( 1U << 0 )
#define USB2_HID_TOUCH_HAS_SCAN_TIME ( 1U << 1 )
#define USB2_HID_TOUCH_DOWN ( 1U << 0 )
#define USB2_HID_TOUCH_CONFIDENT ( 1U << 1 )

struct USB2_HIDTouchContact
{
	U32 ID;
	U32 X;
	U32 Y;
	U32 RangeX;
	U32 RangeY;
	U32 Flags;
};

struct USB2_HIDTouchFrame
{
	USB2_ID InterfaceID;
	U32 Collection; // One-based application collection ordinal.
	U32 Sequence; // Zero until the first complete frame.
	U32 ScanTime;
	U32 Count;
	U32 Flags;
	struct USB2_HIDTouchContact Contacts[USB2_HID_TOUCH_MAX_CONTACTS];
};

struct USB2_HIDTouchCalibration
{
	U32 MinimumX; // Normalized crop bounds, 0 to 65535.
	U32 MaximumX;
	U32 MinimumY;
	U32 MaximumY;
	U32 Rotation; // Clockwise quarter turns, 0 to 3.
};

enum USB2_StackState
{
	USB2_STACK_STARTING,
	USB2_STACK_READY,
	USB2_STACK_FAILED
};

struct USB2_StackInfo
{
	U32 State;		   // enum USB2_StackState
	U32 UptimeSeconds; //
};

struct USB2_IOCaptureTarget
{
	USB2_ID ID;		 //
	U32		Enabled; //
};

struct USB2_IOCaptureFilter
{
	PTR									Subscription;
	U32									Count;
	const struct USB2_IOCaptureTarget * Targets;
};

#define USB2_PORT_PATH_DEPTH 7

struct USB2_PortPath
{
	U32 Controller;
	U8	IsPCI;
	U8	Depth;
	U8	Ports[USB2_PORT_PATH_DEPTH]; // Root port first.
};

// -- + --
// --

#define USB2Tag_FDriver_DeviceList ( USB2Tag_Dummy + 50 ) // struct List * of owned USB2_DeviceNode entries to move

struct USB2_DeviceNode
{
	struct Node Node;
	U16			VendorID;
	U16			DeviceID;
	U32			Quirk;
};

/***************************************************************************/

#pragma pack()

#endif /* DEVICES_USB2_H */
