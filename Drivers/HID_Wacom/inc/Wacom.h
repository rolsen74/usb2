#ifndef DRIVERS_WACOM_H
#define DRIVERS_WACOM_H

#include <proto/exec.h>
#include <interfaces/input.h>
#include <interfaces/usb2.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>

#define WACOM_DRIVER      "misc_Wacom.Driver"
#define WACOM_REPORT_ID   2
#define WACOM_REPORT_SIZE 7
#define WACOM_MAX_X       5040U
#define WACOM_MAX_Y       3780U

struct WacomTablet
{
	struct USB2IFace *USB;
	struct USB2_Register *Registration;
	struct USB2_EPResource *Interrupt;
	struct MsgPort *InputPort;
	struct IOStdReq *Input;
	struct InputIFace *InputIFace;
	USB2_ID InterfaceID;
	U8 StackButtons;
	U8 Buttons;
};

struct WacomSample
{
	U32 X;
	U32 Y;
	U32 Pressure;
	U8 Buttons;
};

U32 Wacom_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
S32 Wacom_Probe( struct USB2_DriverMessage *msg );
S32 Wacom_Init( struct WacomTablet *tablet );
S32 Wacom_Data( const U8 *data, U32 size, struct WacomSample *sample );
void Wacom_Run( struct WacomTablet *tablet );
void Wacom_Position( struct WacomTablet *tablet, const struct WacomSample *sample );
void Wacom_Buttons( struct WacomTablet *tablet, U8 buttons );

#endif
