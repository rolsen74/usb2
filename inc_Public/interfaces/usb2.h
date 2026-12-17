
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2_H
#define INTERFACES_USB2_H

/****************************************************************************/

#ifndef DEVICES_USB2_H
#include <devices/usb2.h>
#endif

/****************************************************************************/

// Buffer methods are available in the main interface starting with usb2.device 1.128.
#define USB2_IOBUFFER_DEVICE_VERSION  1
#define USB2_IOBUFFER_DEVICE_REVISION 128

// OR with an alternate number to send SET_INTERFACE even if it is active.
#define USB2_IFC_ALT_FORCE			  ( 1UL << 31 )

struct USB2IFace
{
	struct InterfaceData Data;

	U32				   APICALL ( *Obtain ) ( struct USB2IFace * Self );
	U32				   APICALL ( *Release ) ( struct USB2IFace * Self );
	void			   APICALL ( *Expunge ) ( struct USB2IFace * Self );
	struct Interface * APICALL ( *Clone ) ( struct USB2IFace * Self );

	U32 APICALL ( *USB2_Attr_Get ) ( struct USB2IFace * Self, USB2_ID id, U32 tag, PTR buffer, U32 buffsersize );
	U32 APICALL ( *USB2_Attr_Set ) ( struct USB2IFace * Self, USB2_ID id, U32 tag, PTR buffer, U32 buffsersize );

	struct USB2_Function * APICALL ( *USB2_Fkt_FindTags ) ( struct USB2IFace * Self, ... );
	struct USB2_Function * APICALL ( *USB2_Fkt_FindList ) ( struct USB2IFace * Self, struct TagItem * taglist );

	struct USB2_Interface * APICALL ( *USB2_Ifc_FindTags ) ( struct USB2IFace * Self, ... );
	struct USB2_Interface * APICALL ( *USB2_Ifc_FindList ) ( struct USB2IFace * Self, struct TagItem * taglist );
	S32 APICALL ( *USB2_Ifc_Claim ) ( struct USB2IFace * Self, struct USB2_Register * reg, struct USB2_Interface * ih );
	// The last claim stays held while the registration has outstanding control I/O.
	S32 APICALL ( *USB2_Ifc_Declaim ) ( struct USB2IFace * Self, struct USB2_Register * reg, struct USB2_Interface * ih );

	struct USB2_Register * APICALL ( *USB2_Reg_RegisterTags ) ( struct USB2IFace * Self, ... );
	struct USB2_Register * APICALL ( *USB2_Reg_RegisterList ) ( struct USB2IFace * Self, struct TagItem * taglist );
	// Stop other tasks from using the registration before unregistering on its owner task.
	// Other tasks must release resources with their own stack-allocated reply ports first.
	void APICALL ( *USB2_Reg_Unregister ) ( struct USB2IFace * Self, struct USB2_Register * reg );

	struct USB2_EPResource * APICALL ( *USB2_EPRes_ObtainTags ) ( struct USB2IFace * Self, struct USB2_Register * reg, ... );
	struct USB2_EPResource * APICALL ( *USB2_EPRes_ObtainList ) ( struct USB2IFace * Self, struct USB2_Register * reg,
																  struct TagItem * taglist );
	// Release a resource with a stack-allocated reply port on the task that obtained it.
	void APICALL ( *USB2_EPRes_Release ) ( struct USB2IFace * Self, struct USB2_EPResource * epr );
	U32	 APICALL ( *USB2_EPRes_Destall ) ( struct USB2IFace * Self, struct USB2_EPResource * epr );

	PTR	 APICALL ( *USB2_Notify_Add ) ( struct USB2IFace * Self, U32 type, struct MsgPort * mp );
	void APICALL ( *USB2_Notify_Remove ) ( struct USB2IFace * Self, PTR notify );
	// Select an owned interface's alternate setting and update its active endpoints.
	S32 APICALL ( *USB2_Ifc_SetAlt ) ( struct USB2IFace * Self, struct USB2_Register * reg, struct USB2_Interface * ifc,
									   U32 alt );

	// Allocates contiguous DMA memory for USB I/O. Free it with USB2_IO_FreeBuffer.
	// Wait for pending I/O before accessing or freeing the buffer.
	PTR	 APICALL ( *USB2_IO_AllocBuffer ) ( struct USB2IFace * Self, U32 size );
	void APICALL ( *USB2_IO_FreeBuffer ) ( struct USB2IFace * Self, PTR buffer );
};

// Source compatibility with callers using the original names.
#define USB2_AllocIOBuffer USB2_IO_AllocBuffer
#define USB2_FreeIOBuffer  USB2_IO_FreeBuffer

/***************************************************************************/

struct USB2DriverIFace
{
	struct InterfaceData Data;

	U32				   APICALL ( *Obtain ) ( struct USB2DriverIFace * Self );
	U32				   APICALL ( *Release ) ( struct USB2DriverIFace * Self );
	void			   APICALL ( *Expunge ) ( struct USB2DriverIFace * Self );
	struct Interface * APICALL ( *Clone ) ( struct USB2DriverIFace * Self );
	U32				   APICALL ( *Entry ) ( struct USB2DriverIFace * Self, struct USB2_DriverMessage * msg );
};

/***************************************************************************/

#if 0
#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_EXEC_H
#include <exec/exec.h>
#endif
#ifndef EXEC_INTERFACES_H
#include <exec/interfaces.h>
#endif

#ifndef DEVICES_USB2_H
#include <devices/usb2.h>
#endif

#ifdef __cplusplus
#ifdef __USE_AMIGAOS_NAMESPACE__
namespace AmigaOS {
#endif
extern "C" {
#endif

struct USB2IFace
{
	struct InterfaceData Data;

	U32								APICALL (*Obtain)(struct USB2IFace *Self);
	U32								APICALL (*Release)(struct USB2IFace *Self);
	void							APICALL (*Expunge)(struct USB2IFace *Self);
	struct Interface *				APICALL (*Clone)(struct USB2IFace *Self);
	struct USB2_IORequest *			APICALL (*AllocRequestList)(struct USB2IFace *Self, struct TagItem * tags);
	struct USB2_IORequest *			APICALL (*AllocRequestTags)(struct USB2IFace *Self, ...);
	void							APICALL (*FreeRequest)(struct USB2IFace *Self, struct USB2_IORequest * ioreq);
	U32								APICALL (*DestallEndPoint)(struct USB2IFace *Self, struct USB2_EPResource * epr);
	U32								APICALL (*GetEndPointNr)(struct USB2IFace *Self, struct USB2_EPResource * epr);
	struct USB2_Descriptor *			APICALL (*GetNextDescriptor)(struct USB2IFace *Self, struct USB2_Descriptor * desc);
	U32 APICALL (*GetMemoryInfoList)(struct USB2IFace *Self, U32 nr, struct TagItem * tags);
	U32 APICALL (*GetMemoryInfoTags)(struct USB2IFace *Self, U32 nr, ...);
	U32 APICALL (*Stack_GetAttribute)(struct USB2IFace *Self, uint64 id, U32 tag, PTR buffer, U32 buffsersize);
	U32 APICALL (*Stack_SetAttribute)(struct USB2IFace *Self, uint64 id, PTR storage);
	U32 APICALL (*Status_GetGlobalInfoList)(struct USB2IFace *Self, struct TagItem * tags);
	U32 APICALL (*Status_GetGlobalInfoTags)(struct USB2IFace *Self, ...);
	struct USB2_Interface_Desc * APICALL (*GetNextInterfaceDescriptor)(struct USB2IFace *Self, struct USB2_Register *reg, struct USB2_Interface_Desc * desc);
	U32 APICALL (*ActivateAltInterface)(struct USB2IFace *Self, struct USB2_Register *reg, U32 ifcnr, U32 altnr);
	U32 APICALL (*ReloadSettingsList)(struct USB2IFace *Self, struct TagItem * tags);
	U32 APICALL (*ReloadSettingsTags)(struct USB2IFace *Self, ...);
	U32 APICALL (*SaveSettingsList)(struct USB2IFace *Self, struct TagItem * tags);
	U32 APICALL (*SaveSettingsTags)(struct USB2IFace *Self, ...);
	U32 APICALL (*Shutdown)(struct USB2IFace *Self, U32 flags);
	PTR APICALL (*AllocIOBuffer)(struct USB2IFace *Self, U32 size);
	void APICALL (*FreeIOBuffer)(struct USB2IFace *Self, PTR buf);
};

#ifdef __cplusplus
}
#ifdef __USE_AMIGAOS_NAMESPACE__
}
#endif
#endif

#endif

#endif
