
#ifndef USB2_DFU_H
#define USB2_DFU_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>

#define DFU_SUBCLASS 1
#define DFU_RUNTIME 1
#define DFU_MODE 2
#define DFU_CAN_DOWNLOAD 1
#define DFU_CAN_UPLOAD 2
#define DFU_MANIFEST_TOLERANT 4
#define DFU_WILL_DETACH 8

enum DFURequest
{
	DFU_DETACH,
	DFU_DNLOAD,
	DFU_UPLOAD,
	DFU_GETSTATUS,
	DFU_CLRSTATUS,
	DFU_GETSTATE,
	DFU_ABORT
};

enum DFUState
{
	DFU_IDLE = 2,
	DFU_DNLOAD_SYNC,
	DFU_DNBUSY,
	DFU_DNLOAD_IDLE,
	DFU_MANIFEST_SYNC,
	DFU_MANIFEST,
	DFU_MANIFEST_WAIT_RESET,
	DFU_UPLOAD_IDLE,
	DFU_ERROR
};

struct DFUTarget
{
	struct USB2_Interface Interface;
	struct USB2_Device_Desc Device;
	struct USB2_Register *Reg;

	U16 TransferSize;
	U16 DetachTimeout;
	U8 Alternate;
	U8 Attributes;
};

BOOL DFU_Find( U32 index, U8 alternate, U8 protocol, struct DFUTarget *target );
S32 DFU_Control( struct DFUTarget *target, BOOL read, U8 request, U16 value, U8 *data, U16 size, BOOL shortOK );
BOOL DFU_Detach( struct DFUTarget *target );
BOOL DFU_Ready( struct DFUTarget *target );
BOOL DFU_Upload( struct DFUTarget *target, const char *path );
BOOL DFU_Download( struct DFUTarget *target, const char *path );
U8 *DFU_LoadImage( struct DFUTarget *target, const char *path, U32 *size );
BOOL DFU_CheckImage( const U8 *image, U32 size, U16 vendor, U16 product, U32 *payload );
#endif
