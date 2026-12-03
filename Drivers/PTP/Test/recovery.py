#!/usr/bin/env python3
"""Exercise MTP setup, binding, recovery and staging with a host C compiler."""

import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HEADER = r"""
#pragma once
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

typedef void *PTR;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
typedef int64_t S64;
typedef int32_t LONG;
typedef char *STR;

#define FALSE 0
#define TRUE 1
#define CMD_READ 2
#define CMD_WRITE 3
#define REQTYPE_Read 0x80
#define REQTYPE_Write 0
#define REQTYPE_Class 0x20
#define REQTYPE_Interface 1
#define REQTYPE_Device 0
#define REQTYPE_Standard 0
#define REQTYPE_Vendor 0x40
#define REQCODE_Get_Descriptor 6
#define DSCTYPE_String 3
#define TAG_END 0
#define USB2Err_Device_Detached -30
#define USB2Err_Host_Stall -31
#define PTP_Open_Session 0x1002
#define PTP_Close_Session 0x1003
#define PTP_Response_SessionNotOpen 0x2003
#define PTP_Response_SessionAlreadyOpen 0x201e
#define PTP_USB_DeviceReset 0x66
#define PTP_USB_GetDeviceStatus 0x67
#define LE_SWAP16(value) (value)
#define PTP_MAX_UPLOAD 0xfffffff3U
#define PTP_CAP_SEND_PROP_LIST 8U
#define PTP_CAP_PARTIAL (1U << 12)
#define PTP_CAP_PARTIAL64 (1U << 13)
#define PTP_Get_Partial_Object 0x101b
#define PTP_MTP_GetPartialObject64 0x95c1
#define PTP_Response_Unsupported 0x2005
#define PTP_CAP_ANDROID_LARGE_UPLOAD (1U << 14)
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define ERROR_REQUIRED_ARG_MISSING 1
#define ERROR_WRITE_PROTECTED 2
#define ERROR_DEVICE_NOT_MOUNTED 3
#define ERROR_OBJECT_TOO_LARGE 4
#define ERROR_SEEK_ERROR 5
#define ERROR_DISK_FULL 6
#define OFFSET_BEGINNING 0
#define MIN(a,b) ((a) < (b) ? (a) : (b))

struct USB2_SetupData {
    U8 RequestType, RequestCode;
    U16 Value, Index, Length;
};
struct USB2_IORequest {
    struct USB2_SetupData *io_SetupData;
    U32 io_SetupLength, io_Command, io_Length, io_Actual, io_TimeOut;
    S32 io_Error;
    void *io_Data;
    U8 io_AllowShortPackets;
};
struct USB2_EPResource {
    struct USB2_IORequest **IORequests;
    struct USB2_SetupData *SetupData;
};
struct USB2_Register { struct USB2_EPResource *Res_Control; };
struct USB2_Interface_Desc { U8 InterfaceNumber, InterfaceStrNr; };
struct USB2IFace { S32 (*USB2_EPRes_Destall)(struct USB2_EPResource *); };
struct USB2_DriverMessage {
    struct USB2_Interface_Desc *InterfaceDescriptor;
    struct USB2IFace *IUSB2;
};
struct CommandMessage {
    U32 cm_Operation, cm_ParameterCount, cm_Parameters[5];
    U32 cm_Response, cm_ReplyCount, cm_Reply[5];
    S32 cm_Error, cm_WantData;
    U32 cm_Requires;
    U64 cm_Limit, cm_Actual;
    PTR cm_Data;
};
struct USB_Struct {
    struct USB2_Register *us_Register;
    struct USB2_DriverMessage *us_StartMsg;
    S32 us_Detached, us_Session, us_SessionLost, us_TransportFailed;
    U32 us_TransactionID;
    struct { S32 cin_MTP; } us_CameraNode;
    struct USB2_EPResource *us_Res_BulkIn, *us_Res_BulkOut;
};

static U32 control_count;
static S32 control_error;
static U32 transactions;
static U32 session_id;
static U32 close_reply_count;
static U32 halt_clears;
static U32 descriptor_mode;
static U8 compatible_interface;
static S32 truncate_descriptor;

static U32 _fs_Storage_Time(void) { return 1; }
static PTR AllocVecTags(U32 size, U32 end) { (void)end; return malloc(size); }
static void FreeVec(PTR allocation) { free(allocation); }

static void ReadDescriptor(struct USB2_IORequest *io)
{
    const struct USB2_SetupData *setup = io->io_SetupData;
    static const U8 languages[] = {6, 3, 0x09, 0x04, 0x07, 0x04};
    static const U8 other[] = {8, 3, 'P', 0, 'T', 0, 'P', 0};
    static const U8 mtp[] = {8, 3, 'M', 0, 'T', 0, 'P', 0};
    static const U8 os_string[] = {
        18, 3, 'M', 0, 'S', 0, 'F', 0, 'T', 0, '1', 0, '0', 0, '0', 0, 0x42, 0
    };
    U8 compatible_id[40] = {
        [0] = 40, [5] = 1, [6] = 4, [8] = 1, [17] = 1,
        [18] = 'M', [19] = 'T', [20] = 'P'
    };
    const U8 *data = NULL;
    U32 actual = 0;

    assert(io->io_Command == CMD_READ && io->io_AllowShortPackets);
    if (setup->RequestType == 0x80) {
        assert(setup->RequestCode == REQCODE_Get_Descriptor);
        switch (setup->Value) {
            case 0x0300:
                data = languages;
                actual = sizeof(languages);
                break;
            case 0x0305:
                assert(setup->Index == 0x0409 || setup->Index == 0x0407);
                data = setup->Index == 0x0409 ? other : mtp;
                actual = sizeof(mtp);
                break;
            case 0x03ee:
                assert(setup->Index == 0);
                data = os_string;
                actual = sizeof(os_string);
                break;
        }
    } else {
        assert(setup->RequestType == 0xc0 && setup->RequestCode == 0x42);
        assert(setup->Value == 0 && setup->Index == 4);
        compatible_id[16] = compatible_interface;
        data = compatible_id;
        actual = setup->Length == 16 ? 16 : sizeof(compatible_id) - truncate_descriptor;
    }
    assert(data && actual <= io->io_Length);
    memcpy(io->io_Data, data, actual);
    io->io_Actual = actual;
    io->io_Error = 0;
}

static void _usb_Loop_Stack(struct USB_Struct *us) { (void)us; }
static S32 Destall(struct USB2_EPResource *ep)
{
    assert(ep);
    halt_clears++;
    return TRUE;
}

static void _usb_Transaction(struct USB_Struct *us, struct CommandMessage *request)
{
    assert(!us->us_TransportFailed);
    if (transactions == 1) {
        assert(request->cm_Operation == PTP_Close_Session);
        assert(!request->cm_ParameterCount && us->us_TransactionID == 17);
        assert(us->us_Session);
        request->cm_ReplyCount = close_reply_count;
    } else {
        assert(request->cm_Operation == PTP_Open_Session);
        assert(request->cm_ParameterCount == 1 && request->cm_Parameters[0] == 1);
        assert(!us->us_Session && !us->us_TransactionID);
        if (!transactions) {
            request->cm_Error = ERROR_DEVICE_NOT_MOUNTED;
            request->cm_Response = PTP_Response_SessionAlreadyOpen;
            request->cm_ReplyCount = 1;
            request->cm_Reply[0] = session_id;
        }
    }
    transactions++;
}
static void DoIO(struct USB2_IORequest *io)
{
    assert(io->io_SetupData);
    assert(io->io_SetupLength == sizeof(*io->io_SetupData));
    assert(io->io_SetupData->Length == io->io_Length);
    if (descriptor_mode) {
        ReadDescriptor(io);
        return;
    }
    assert(io->io_SetupData->Index == 2);
    assert(io->io_SetupData->RequestType == (io->io_Command == CMD_READ ? 0xa1 : 0x21));
    assert(io->io_SetupData->RequestCode == (io->io_Command == CMD_READ ? PTP_USB_GetDeviceStatus : PTP_USB_DeviceReset));
    assert(io->io_AllowShortPackets == (io->io_Command == CMD_READ));
    io->io_Actual = io->io_Command == CMD_READ ? 4 : 0;
    io->io_Error = control_error;
    control_count++;
}

struct CameraInfoNode { U32 cin_Capabilities; };
struct FS_ObjNode {
    struct FS_ObjNode *on_CameraRoot;
    struct CameraInfoNode *on_Camera;
    S32 on_Pending;
    S64 on_File_Size;
    S32 on_SizeUnknown;
    U32 on_Handle;
};
struct FS_ObjLock {
    struct FS_ObjNode *Node;
    U64 Position;
    S32 WriteError;
    U32 Cache;
};
struct FileHandle { PTR fh_Arg2; };
struct FS_Struct { U32 fs_Semaphore; };
struct FSVP { struct { struct FS_Struct *FSPrivate; } FSV; };
static U32 local_writes;
static void ObtainSemaphore(U32 *lock) { (void)lock; }
static void ReleaseSemaphore(U32 *lock) { (void)lock; }
static int _fs_Node_Online(struct FS_ObjNode *node) { return node != NULL; }
static int ChangeFilePosition(U32 file, U64 offset, int mode)
{
    (void)file;
    (void)offset;
    (void)mode;
    return TRUE;
}
static S32 Write(U32 file, STR bytes, LONG count)
{
    (void)file;
    (void)bytes;
    local_writes++;
    return count;
}
static LONG IoErr(void) { return 0; }
static S32 _fs_Storage_Load(struct FS_Struct *fs, struct FS_ObjNode *node)
{
    (void)fs;
    (void)node;
    return 0;
}
static S32 _fs_Object_Refresh(struct FS_Struct *fs, struct FS_ObjNode *node)
{
    return _fs_Storage_Load(fs, node);
}
static S32 _fs_Camera_Fence(struct FS_ObjNode *node) { (void)node; return 0; }
static S32 _fs_FileCache(struct FS_ObjLock *lock) { (void)lock; abort(); }
static S32 Read(U32 file, STR bytes, LONG count)
{
    (void)file;
    (void)bytes;
    (void)count;
    abort();
}
static S32 bad_count;
static S32 _fs_Camera_Request_Node(struct FS_ObjNode *node, struct CommandMessage *request)
{
    assert(request->cm_Operation == PTP_MTP_GetPartialObject64);
    assert(request->cm_Requires == PTP_CAP_PARTIAL64 && request->cm_ParameterCount == 4);
    assert(request->cm_Parameters[0] == node->on_Handle);
    assert(request->cm_Parameters[1] == 17 && request->cm_Parameters[2] == 1);
    assert(request->cm_Parameters[3] == 1 && request->cm_Limit == 1);
    assert(request->cm_WantData);
    *(U8 *)request->cm_Data = 42;
    request->cm_Actual = 1;
    request->cm_ReplyCount = 1;
    request->cm_Reply[0] = bad_count ? 2 : 1;
    return 0;
}
"""

CHECKS = r"""
int main(void)
{
    struct USB2_IORequest control_io = {0};
    struct USB2_IORequest *requests[] = { &control_io };
    struct USB2_SetupData setup;
    struct USB2_EPResource control = { requests, &setup };
    struct USB2_Register registration = { &control };
    struct USB2_Interface_Desc interface = { .InterfaceNumber = 2 };
    struct USB2IFace usb_iface = { Destall };
    struct USB2_DriverMessage start = { &interface, &usb_iface };
    struct USB_Struct usb = {
        .us_Register = &registration, .us_StartMsg = &start,
        .us_Res_BulkIn = &control, .us_Res_BulkOut = &control,
    };
    U8 status[12];
    assert(_usb_Class_Request(&usb, PTP_USB_DeviceReset, FALSE, NULL, 0) == 0);
    assert(_usb_Class_Request(&usb, PTP_USB_GetDeviceStatus, TRUE, status, sizeof(status)) == 4);
    assert(control_count == 2 && !control_io.io_Data);

    control_error = USB2Err_Host_Stall;
    usb.us_TransportFailed = TRUE;
    usb.us_Session = TRUE;
    usb.us_TransactionID = 17;
    assert(!_usb_Recover(&usb));
    assert(!halt_clears && !transactions);

    usb.us_CameraNode.cin_MTP = TRUE;
    session_id = 2;
    assert(!_usb_Recover(&usb));
    assert(halt_clears == 2 && transactions == 1);

    transactions = 0;
    session_id = 1;
    usb.us_Session = TRUE;
    usb.us_TransportFailed = TRUE;
    usb.us_TransactionID = 17;
    assert(_usb_Recover(&usb));
    assert(halt_clears == 4 && transactions == 3);
    assert(usb.us_Session && !usb.us_TransportFailed && usb.us_TransactionID == 1);

    transactions = 0;
    close_reply_count = 1;
    usb.us_TransportFailed = TRUE;
    usb.us_TransactionID = 17;
    assert(!_usb_Recover(&usb));
    assert(transactions == 2 && !usb.us_Session);

    descriptor_mode = 1;
    interface.InterfaceStrNr = 5;
    assert(_usb_MTP_Interface(&usb));
    interface.InterfaceStrNr = 0;
    compatible_interface = 2;
    assert(_usb_MTP_Interface(&usb));
    compatible_interface = 1;
    assert(!_usb_MTP_Interface(&usb));
    compatible_interface = 2;
    truncate_descriptor = 1;
    assert(!_usb_MTP_Interface(&usb));
    assert(!control_io.io_Data && !control_io.io_Length);

    struct CameraInfoNode camera = {0};
    struct FS_ObjNode node = {
        .on_CameraRoot = &node, .on_Camera = &camera,
        .on_Pending = TRUE, .on_File_Size = PTP_MAX_UPLOAD,
    };
    struct FS_ObjLock lock = { &node, PTP_MAX_UPLOAD, 0, 0 };
    struct FileHandle file = { &lock };
    struct FS_Struct fs = {0};
    struct FSVP vp = {{ &fs }};
    LONG error;
    char byte = 0;
    assert(_fs__FSWrite(&vp, &error, &file, &byte, 1) == -1);
    assert(error == ERROR_OBJECT_TOO_LARGE && lock.WriteError == error && local_writes == 0);

    camera.cin_Capabilities = PTP_CAP_SEND_PROP_LIST;
    lock.WriteError = 0;
    assert(_fs__FSWrite(&vp, &error, &file, &byte, 1) == 1);
    assert(!error && node.on_File_Size == (S64) PTP_MAX_UPLOAD + 1 && local_writes == 1);

    camera.cin_Capabilities = PTP_CAP_ANDROID_LARGE_UPLOAD;
    assert(_fs__FSWrite(&vp, &error, &file, &byte, 1) == 1);
    assert(!error && node.on_File_Size == (S64) PTP_MAX_UPLOAD + 2 && local_writes == 2);

    camera.cin_Capabilities = PTP_CAP_PARTIAL | PTP_CAP_PARTIAL64;
    node.on_Pending = FALSE;
    node.on_Handle = 0x1234;
    node.on_File_Size = (1ULL << 32) + 32;
    lock.Position = (1ULL << 32) + 17;
    assert(_fs__FSRead(&vp, &error, &file, &byte, 1) == 1);
    assert(!error && byte == 42 && lock.Position == (1ULL << 32) + 18);

    bad_count = TRUE;
    lock.Position--;
    assert(_fs__FSRead(&vp, &error, &file, &byte, 1) == -1);
    assert(error == ERROR_SEEK_ERROR && lock.Position == (1ULL << 32) + 17);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as directory:
    temp = Path(directory)
    (temp / "inc").mkdir()
    (temp / "inc" / "All.h").write_text(HEADER)
    source = temp / "recovery.c"
    source.write_text(
        '\n'.join(f'#include "{ROOT / "src" / name}"' for name in
                  ("_usb_Class_Request.c", "_usb_Recover.c", "_usb_MTP_Interface.c", "_fs__FSWrite.c",
                   "_fs__FSRead.c")) + "\n" + CHECKS
    )
    subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(temp), str(source), "-o", str(temp / "recovery")], check=True)
    subprocess.run([str(temp / "recovery")], check=True)

print("PTP control setup, MTP binding, session recovery, staging failure, and 64-bit transfer checks passed.")
