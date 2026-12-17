
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INLINE4_USB2_H
#define INLINE4_USB2_H

/****************************************************************************/

#ifndef DEVICES_USB2_H
#include <devices/usb2.h>
#endif

/****************************************************************************/

#define USB2_Attr_Get( x, y, z, q )	  IUSB2->USB2_Attr_Get ( ( x ), ( y ), ( z ), ( q ) )
#define USB2_Attr_Set( x, y, z, q )	  IUSB2->USB2_Attr_Set ( ( x ), ( y ), ( z ), ( q ) )

#define USB2_Fkt_FindTags( ... )	  IUSB2->USB2_Fkt_FindTags ( __VA_ARGS__ )
#define USB2_Fkt_FindList( x )		  IUSB2->USB2_Fkt_FindList ( ( x ) )

#define USB2_Ifc_FindTags( ... )	  IUSB2->USB2_Ifc_FindTags ( __VA_ARGS__ )
#define USB2_Ifc_FindList( x )		  IUSB2->USB2_Ifc_FindList ( ( x ) )
#define USB2_Ifc_Claim( x, y )		  IUSB2->USB2_Ifc_Claim ( ( x ), ( y ) )
#define USB2_Ifc_Declaim( x, y )	  IUSB2->USB2_Ifc_Declaim ( ( x ), ( y ) )
#define USB2_Ifc_SetAlt( x, y, z )	  IUSB2->USB2_Ifc_SetAlt ( ( x ), ( y ), ( z ) )

#define USB2_Reg_RegisterTags( ... )  IUSB2->USB2_Reg_RegisterTags ( __VA_ARGS__ )
#define USB2_Reg_RegisterList( x )	  IUSB2->USB2_Reg_RegisterList ( ( x ) )
#define USB2_Reg_Unregister( x )	  IUSB2->USB2_Reg_Unregister ( ( x ) )

#define USB2_EPRes_ObtainTags( ... )  IUSB2->USB2_EPRes_ObtainTags ( __VA_ARGS__ )
#define USB2_EPRes_ObtainList( x, y ) IUSB2->USB2_EPRes_ObtainList ( ( x ), ( y ) )
#define USB2_EPRes_Release( x )		  IUSB2->USB2_EPRes_Release ( ( x ) )
#define USB2_EPRes_Destall( x )		  IUSB2->USB2_EPRes_Destall ( ( x ) )

#define USB2_Notify_Add( x, y )		  IUSB2->USB2_Notify_Add ( ( x ), ( y ) )
#define USB2_Notify_Remove( x )		  IUSB2->USB2_Notify_Remove ( ( x ) )

#define USB2_IO_AllocBuffer( x )	  IUSB2->USB2_IO_AllocBuffer ( ( x ) )
#define USB2_IO_FreeBuffer( x )		  IUSB2->USB2_IO_FreeBuffer ( ( x ) )

#endif /* INLINE4_USB2_H */
