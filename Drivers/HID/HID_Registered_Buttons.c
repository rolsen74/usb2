
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

SEC_CODE void
HID_Registered_Buttons( struct USBBase *usbbase, struct RealRegister *reg, U32 buttons )
{
	struct IOStdReq input;
	struct InputEvent event;

	U32 index;

	if ( reg->reg_HIDButtons == buttons )
	{
		return;
	}

	MEM_COPY( usbbase->usb_InputIORequest, &input, sizeof( input ) );

	input.io_Message.mn_ReplyPort = &reg->reg_MsgPort.ump_MsgPort;

	MEM_SET( &event, 0, sizeof( event ) );

	for ( index = 0; index < 5; index++ )
	{
		HID_Mouse_Update_Button( usbbase, &input, &event, &reg->reg_HIDButtons, index, buttons & ( 1U << index ) );
	}
}

// --

SEC_CODE U32
HID_Set_Registered_Buttons( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size )
{
	struct USB2_HIDPointerButtons update;
	struct USB2_InterfaceHeader *ih;
	struct RealRegister *reg;

	U32 result;

	if ( ( ! id ) || ( ! buffer ) || ( size != sizeof( update ) ) || ( ! usbbase->usb_InputIORequest ) )
	{
		return ( 0 );
	}

	MEM_COPY( buffer, &update, sizeof( update ) );

	if ( ( ! update.Registration ) || ( update.Buttons & ~31U ) )
	{
		return ( 0 );
	}

	ih = Interface_LockPublished( usbbase, NULL, &id );

	if ( ! ih )
	{
		return ( 0 );
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	reg = ih->ih_Owner;

	if ( ( ! reg ) || ( &reg->reg_Public != update.Registration ) ||
		( reg->reg_MsgPort.ump_MsgPort.mp_SigTask != TASK_FIND() ) || ( REGISTER_LOCK( reg ) != LSTAT_Okay ) )
	{
		reg = NULL;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	INTERFACE_UNLOCKHEADER( ih );

	result = 0;

	if ( reg )
	{
		HID_Registered_Buttons( usbbase, reg, update.Buttons );

		REGISTER_UNLOCK( reg );

		result = size;
	}

	return ( result );
}

// --
