
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INC_PRIVATE_USB2_ALL_H
#error Include "usb2_all.h" first
#endif

#ifndef DRIVERS_HID_HID_H
#define DRIVERS_HID_HID_H

/***************************************************************************/

#define HID_DEBUG(x)

#define HID_MAX_REPORT_BYTES		65535U

#define HID_IOReqCount				3
#define HID_LED_NumLock				1
#define HID_LED_CapsLock			2
#define HID_LED_ScrollLock			4
#define HID_LED_Compose				8
#define HID_LED_Kana				16

// --

enum HID_Driver_Mode
{
	HID_DMode_Unset,
	HID_DMode_Boot,
	HID_DMode_Report
};


// --

#pragma pack(1)

struct USB2_BootMouse		// 3 bytes
{
	U8		Buttons;
	S8		X;
	S8		Y;
//	S8		Wheel;			// non standard, can really be anything
};

#define BOOTMOUSE_BUTTONS_LEFT			0x01U
#define BOOTMOUSE_BUTTONS_RIGHT			0x02U
#define BOOTMOUSE_BUTTONS_MIDDLE		0x04U
#define BOOTMOUSE_BUTTONS_4TH			0x08U
#define BOOTMOUSE_BUTTONS_5TH			0x10U
#define BOOTMOUSE_BUTTONS_MASK			0x1FU

struct USB2_BootKeyboard	// 8 bytes
{
	U8		Modifier;
	U8		Reserved;
	U8		Keycode[6];
};

#pragma pack(0)

// --

struct HID_GlobalNode
{
	struct HID_GlobalNode *		Parent;
	U32							UsagePage;
	S32							MinLogical;
	S64							MaxLogical;
	S32							MinPhysical;
	S32							MaxPhysical;
	U32							Unit;
	U32							UnitExponent;
	U32							ReportID;
	U32							ReportSize;
	U32							ReportCount;
	U8								LogicalBounds;
};

struct HID_CollectionNode
{
	U32							Type;
	struct CollectionNode *		Parent;
//	struct USB2_Header			Items;
};

#define HID_USAGE_DIGITIZER	0x000d0001
#define HID_USAGE_PEN		0x000d0002
#define HID_USAGE_TOUCH_SCREEN	0x000d0004
#define HID_USAGE_TOUCH_PAD	0x000d0005
#define HID_USAGE_CONFIGURATION	0x000d000e
#define HID_USAGE_FINGER	0x000d0022

enum HID_ReportType
{
	HID_Report_Input,
	HID_Report_Output,
	HID_Report_Feature,
	HID_Report_TypeCount
};

#define HID_PID_POOL_FIELDS USB2_PID_POOL_INFO_FIELD_COUNT

struct HID_PIDGainField
{
	U32 Offset;
	U32 Minimum;
	U32 Maximum;
	U8 Size;
	U8 Ambiguous;
	U8 DataFields;
};

struct HID_ReportLayout
{
	struct HID_ReportNode *Owner[HID_Report_TypeCount];

	U32 Bits[HID_Report_TypeCount];
	U8 *PIDStateSample;
	struct USB2_PIDState PIDState;
	U32 PIDStateOffset[USB2_PID_STATE_FIELD_COUNT];
	U32 PIDStateAmbiguous;
	U8 PIDStateSize[USB2_PID_STATE_FIELD_COUNT];
	U32 PIDPoolOffset[HID_PID_POOL_FIELDS];
	U32 PIDPoolCollection;
	struct HID_PIDGainField PIDGain[2];
	U32 TouchModeOffset;
	U32 TouchMaximumOffset;
	U8 TouchModeSize;
	U8 TouchMaximumSize;
	U8 TouchFeatureAmbiguous;
	U8 TouchModeStandalone;
	U8 PIDPoolSize[HID_PID_POOL_FIELDS];
	U32 PIDPoolAmbiguousFields;
	U8 PIDPoolAmbiguous;
	U8 Keys[32];
	U16 Media;
	U8 HasMedia;
	U32 PIDRole[HID_Report_TypeCount];
	U32 PIDRoleCollection[HID_Report_TypeCount];
	U8 PIDRoleSeen;
	U8 PIDRoleAmbiguous;
	U8 PIDTypes;
	U8 HasPIDState;
	U8 PIDSampleDefinition;
};

struct HID_TouchContact
{
	U32 ID;
	U32 X;
	U32 Y;
	U32 RangeX;
	U32 RangeY;
	U8 HasTip;
	U8 Down;
	U8 Confident;
};

#define HID_TOUCH_HISTORY 8

struct HID_TouchFrame
{
	struct HID_TouchContact Primary;
	struct USB2_HIDTouchContact Contacts[USB2_HID_TOUCH_MAX_CONTACTS];
	U32 Count;
	U32 Truncated;
	U32 Remaining;
	U32 ReportID;
	U32 ScanTime;
	U8 HasScanTime;
	U8 Active;
};

struct HID_ReportNode
{
	struct USB2_Node				Node;
	struct HIDData *				HIDData;

	// ---

	struct USB2_MsgPort				IOReq_MsgPort;

	struct USB2_MsgPort				Input_MsgPort;
	struct IOStdReq					Input_IOReq;
	struct InputEvent				Input_Event;
	void (*Pointer_Data)( struct USBBase *, struct HID_ReportNode *, struct RealRequest * );

	U32								Timer_Added;
	struct TimeRequest				Timer_IOReq;
	struct USB2_MsgPort				Timer_MsgPort;
	struct TimeVal					Time_Repeat;
	struct TimeVal					Time_Thresh;
	struct TimeVal					CapsLockTap;

	struct Preferences				Prefs_Buffer;

	STR								TaskName;
	struct Task *					TaskAdr;

	// ---

	U32								UsageID;
	struct USB2_Header				BitHeader;
	struct USB2_Header				OutputHeader;

	S16								Keyboard_Repeat;
	U16								Keyboard_LEDs;
	U8 LED_TimerAdded;
	U8 LED_Tries;
	U8 LED_Dirty;
	U8 LED_Initialized;
	U16 LED_LastWanted;
	struct TimeRequest LED_Timer;
	U8								CapsLockTapped;
	U8								Keys[32];
	U16								Media;
	S16								RawKeys[256];

	U32								Pointer_X;
	U32								Pointer_Y;
	U32								Pointer_RangeX;
	U32								Pointer_RangeY;
	U32								Tablet_Pressure;
	S32 TabletAngles[3];
	U8 TabletAngleMask;
	U8 TabletEraser;
	U8								Tablet_Switches;
	U8								Tablet_InRange;
	U8								Tablet_HasPressure;
	U8								Tablet_HasProximity;
	struct HID_TouchFrame		Touch_Frame;
	struct USB2_HIDTouchFrame TouchSnapshot;
	struct USB2_HIDTouchFrame *TouchHistory;
	U8 TouchHistoryNext;
	U8 TouchHistoryCount;
	struct USB2_Node TouchNode;
	U32								Touch_ID;
	U8								Touch_Blocked;
	U8 TouchHybrid;
	U8 TouchPadCount;
	U8 TouchPadButtons;
	U32 TouchPadID[2];
	U32 TouchContactMaximum;
	S32 TouchPadX;
	S32 TouchPadY;
	S32 TouchPadCarryX;
	S32 TouchPadCarryY;

	U32 Collection;
	U8 Ignored;
	U8 LegacyGamepad;
	U8 GamepadPID;
	S8 GamepadHat;
	struct USB2_Node GamepadNode;
	struct USB2_GamepadState Gamepad;
	struct USB2_GamepadCaps GamepadCaps;
	struct USB2_Node KeyboardNode;

	volatile U32					Running;
	U8								Buttons;
};

struct HID_BitNode
{
	struct USB2_Node			Node;

	U32							BitOffset;			// Start bit offset
	U32							BitCount;			// Number of Entries (Values) in Node
	U32							BitSize;			// Number of bits (Value size in bits)

	U32							Flags;
	U32							ReportID;
	S32							MinLogical;
	S64							MaxLogical;
	U32							Touch_Finger;
	U8 Keys[32];
	U32 PointerButtons;
	U8 GamepadDPad;

	struct USB2_Header			UsageHeader;
};

struct HID_UsageNode
{
	struct USB2_Node			Node;
	U32							Min;
	U32							Max;
	U8							Extended;
};

struct pintern
{
	struct HID_GlobalNode *gn;
	struct HID_ReportNode *rn;
	struct USB2_Header reports;
	struct USB2_Header usages;			// For outside Start/End Collection

	//U32 mindesign;
	//U32 maxdesign;
	//U32 minstring;
	//U32 maxstring;

	U32 minusage;
	U32 maxusage;
	U32 bSize;
	U32 bType;
	U32 level;
	U32 finger_depth;
	U32 ignored_depth;
	U32 used_report_id;
	U32 pid_depth;
	U32 pid_role_depth;
	U32 pid_role_collection;
	U32 pid_role;
	U32 pid_sample_depth;
	U32 pid_state_depth;
	U32 pool_depth;
	U32 gain_depth;
	U32 pool_sizes_depth;
	U32 pool_collection;
	U8 pool_delimiter;
	U8 delimiter_open;
	U8 delimiter_branch;
	U32 finger_count;
	U32 collection_count;
	U32 bTag;
	U32 size;
	U32 len;
	U32 uval;
	U32 mask;
	S32 sval;
	U8 *data;
	U8 *end;
	U8 usageflag;
	U8 usage_extended;
	U8 stringflag;
	U8 designflag;
};

/***************************************************************************/

struct HIDTransferState
{
	U32 Errors;
	S32 Recovery;
	U8 Cancelling;
	U8 Active[HID_IOReqCount];
	U8 Forwarded[HID_IOReqCount];
};

struct HID_PIDCommand;
struct MsgPort;

struct HIDData
{
	#ifdef DO_DEBUG
	U32								StructID;
	#endif

	struct USB2_Semaphore			Semaphore;

	enum HID_Driver_Mode			Driver_Mode;

	struct TimeRequest				Timer_IOReq;
	struct USB2_MsgPort				Timer_MsgPort;
	struct USB2_MsgPort				Return_MsgPort;
	struct USB2_MsgPort				PID_MsgPort;
	struct USB2_Node				PID_Node;
	USB2_ID							PID_Interface;
	U32								Timer_Added;
	struct HIDTransferState			Transfer;

	struct USB2_EPResource *		Res_Interrupt;
	struct USB2_EPResource *		Res_Output;
	struct USB2_HIDTouchCalibration TouchCalibration;
	struct USB2_EPResource *		Res_Control;
	struct USB2_DriverMessage *		StartMsg;
	struct RealRegister *			Register;

	// --
	struct USB2_Header				Reports;
	struct USB2_ASync				ASync_Drivers;
	U32								InputBufferSize;
	struct HID_ReportLayout *		Layouts[256];
	U32								NumberedInput;
	U32								GamepadPID;
	U32								AllocationFailed;
	U32								ReportSize;
	U8 *							ReportBuffer;
	struct Task *					TaskAdr;
};

SEC_CODE U32 HID_Raw_Length( struct HIDData *hd, U8 id, U8 type, U32 write );
SEC_CODE S32 HID_Write_Output( struct USBBase *usbbase, struct HIDData *hd, struct MsgPort *worker, U8 id, U8 *report, U16 length );
SEC_CODE void HID_PID_Publish( struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE void HID_PID_Unpublish( struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE void HID_PID_Process( struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE U32 HID_PID_Transfer( struct USBBase *usbbase, struct HIDData *hd, struct HID_PIDCommand *request );
SEC_CODE U32 HID_PID_Length( const struct HIDData *hd, U8 id, U8 type );

SEC_CODE void HID_Gamepad_Data( struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void HID_Gamepad_Register( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE void HID_Gamepad_Release( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE U32 HID_Gamepad_Snapshot( struct USBBase *usbbase, USB2_ID id, U32 tag, PTR buffer, U32 capacity );
SEC_CODE void HID_Media_Volume( struct USBBase *usbbase, U32 pressed );
SEC_CODE void HID_Media_Data( struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void HID_Media_Release( struct USBBase *usbbase, struct HID_ReportNode *rn );

extern const S16 USBKeyMap1[256];
extern const S16 USBKeyMap2[256];


SEC_CODE S32	HID_Init(				struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE void	HID_Free(				struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE U32	HID_Main(				struct USBBase *usbbase, struct HIDData *hd, S32 *promoted );
SEC_CODE void	Report_Free(			struct USBBase *usbbase, struct HIDData *hd );

SEC_CODE void	USB_Send_LED(			struct USBBase *usbbase, struct HID_ReportNode *rn, U32 LEDStat );
SEC_CODE void HID_Keyboard_NotifyLocks( struct USBBase *usbbase, struct HID_ReportNode *source );
SEC_CODE void HID_Keyboard_LockLEDs( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE S32 HID_CapsLock_Press( struct USBBase *usbbase, struct HID_ReportNode *rn );

SEC_CODE S32	Report_Add_Usage(		struct USBBase *usbbase, struct HIDData *hd, struct USB2_Header *list, U32 minusage, U32 maxusage, U8 extended );
SEC_CODE S32	Report_Read_Item(		struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi );
SEC_CODE S32	Report_Read_Report(		struct USBBase *usbbase, struct HIDData *hd, U32 ifcnr );
SEC_CODE S32	Report_Bind_Drivers(	struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE S32	Report_Parse(			struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE S32	Report_Parse_Global(	struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi );
SEC_CODE S32	Report_Parse_Local(		struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi );
SEC_CODE S32	Report_Parse_Main(		struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi );
SEC_CODE U32	Report_Get_Usage(		struct HID_BitNode *bn, U32 index, U32 repeatLast );
SEC_CODE S32	Report_Read_Value(		struct USBBase *usbbase, struct RealRequest *ioreq, struct HID_BitNode *bn, U32 index, U32 Signed );


SEC_CODE void	__Boot_Keyboard_Data(	struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );



SEC_CODE S32	__Boot_Mouse_Init(		struct USBBase *usbbase, PTR userdata, PTR in_ptr );

SEC_CODE void	__Boot_Mouse_Free(		struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	__Boot_Mouse_Data(		struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );


SEC_CODE S32	HID_Pointer_Init(			struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	HID_Pointer_Main(			struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	HID_Pointer_Free(			struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	__Mouse_Data(			struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void	Tablet_Data(			struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void HID_Touch_Setup( struct USBBase *usbbase, struct HIDData *hd );
SEC_CODE void HID_TouchPad_Frame( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE void HID_Touch_Register( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE void HID_Touch_Release( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE U32 HID_Touch_Calibration( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, S32 write );
SEC_CODE void HID_Touch_Adjust( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE void HID_Touch_Publish( struct USBBase *usbbase, struct HID_ReportNode *rn );
SEC_CODE U32 HID_Touch_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 history );
SEC_CODE void	Touch_Data(				struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void	__Mouse_Scroll(			struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq, struct HID_BitNode *bn, U32 idx, U32 id );
SEC_CODE void	HID_Mouse_Button(		struct USBBase *usbbase, struct HID_ReportNode *rn, U32 index, U32 down );
SEC_CODE U32	HID_Hold_Input(			struct USBBase *usbbase, U32 slot, U32 qualifier, U32 down );
SEC_CODE void	Input_Pointer_Position(	struct USBBase *usbbase, struct HID_ReportNode *rn, U32 tablet, U32 buttons );
SEC_CODE U32	Report_Read_Axis(		struct USBBase *usbbase, struct RealRequest *ioreq, struct HID_BitNode *bn, U32 index, U32 *range );


SEC_CODE S32	__Keyboard_Init(		struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	__Keyboard_Main(		struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	__Keyboard_Free(		struct USBBase *usbbase, PTR userdata, PTR in_ptr );
SEC_CODE void	__Keyboard_Data(		struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq );
SEC_CODE void	__Keyboard_Keys(		struct USBBase *usbbase, struct HID_ReportNode *rn, const U8 *keys );
SEC_CODE void	__Keyboard_Timer(		struct USBBase *usbbase, struct HID_ReportNode *rn );


SEC_CODE void	Input_Mouse_Button(		struct USBBase *usbbase, struct IOStdReq *ioreq, struct InputEvent *event, U16 code );
SEC_CODE void HID_Mouse_Update_Button( struct USBBase *usbbase, struct IOStdReq *ioreq, struct InputEvent *event, U8 *buttons, U32 index, U32 down );
SEC_CODE void	Input_Mouse_Move(		struct USBBase *usbbase, struct HID_ReportNode *rn, S32 x, S32 y );
SEC_CODE void	Input_Mouse_Scroll(		struct USBBase *usbbase, struct HID_ReportNode *rn, S32 v, S32 horizontal );
SEC_CODE void	Input_Raw_Key(			struct USBBase *usbbase, struct HID_ReportNode *rn, U16 rawkey, U16 qualifiers );


struct HID_BitNode *		Node_Bit_Alloc(			struct USBBase *usbbase );
void						Node_Bit_Free(			struct USBBase *usbbase, struct HID_BitNode *node );
struct HID_CollectionNode *	Node_Collection_Alloc(	struct USBBase *usbbase );
void						Node_Collection_Free(	struct USBBase *usbbase, struct HID_CollectionNode *node );
struct HID_GlobalNode *		Node_Global_Alloc(		struct USBBase *usbbase );
void						Node_Global_Free(		struct USBBase *usbbase, struct HID_GlobalNode *node );
struct HID_ReportNode *		Node_Report_Alloc(		struct USBBase *usbbase, struct HIDData *hd );
void						Node_Report_Free(		struct USBBase *usbbase, struct HID_ReportNode *node );
struct HID_UsageNode *		Node_Usage_Alloc(		struct USBBase *usbbase );
void						Node_Usage_Free(		struct USBBase *usbbase, struct HID_UsageNode *node );

/***************************************************************************/

#endif // DRIVERS_HUB_HUB_H
