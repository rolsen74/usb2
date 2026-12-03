#!/usr/bin/env python3
"""Exercise the setup packet and failed-staging regression paths on a host C compiler."""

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
#define USB2Err_Device_Detached -30
#define PTP_USB_DeviceReset 0x66
#define PTP_USB_GetDeviceStatus 0x67
#define LE_SWAP16(value) (value)
#define PTP_MAX_UPLOAD 0xfffffff3U
#define PTP_CAP_SEND_PROP_LIST 8U
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define ERROR_REQUIRED_ARG_MISSING 1
#define ERROR_WRITE_PROTECTED 2
#define ERROR_DEVICE_NOT_MOUNTED 3
#define ERROR_OBJECT_TOO_LARGE 4
#define ERROR_SEEK_ERROR 5
#define ERROR_DISK_FULL 6
#define OFFSET_BEGINNING 0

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
struct USB2_Interface_Desc { U8 InterfaceNumber; };
struct USB2_DriverMessage { struct USB2_Interface_Desc *InterfaceDescriptor; };
struct USB_Struct {
    struct USB2_Register *us_Register;
    struct USB2_DriverMessage *us_StartMsg;
    S32 us_Detached;
};

static U32 control_count;
static void DoIO(struct USB2_IORequest *io)
{
    assert(io->io_SetupData);
    assert(io->io_SetupLength == sizeof(*io->io_SetupData));
    assert(io->io_SetupData->Index == 2);
    assert(io->io_SetupData->Length == io->io_Length);
    assert(io->io_SetupData->RequestType == (io->io_Command == CMD_READ ? 0xa1 : 0x21));
    assert(io->io_SetupData->RequestCode == (control_count ? PTP_USB_GetDeviceStatus : PTP_USB_DeviceReset));
    assert(io->io_AllowShortPackets == (control_count != 0));
    io->io_Actual = control_count ? 4 : 0;
    control_count++;
}

struct CameraInfo { U32 cin_Capabilities; };
struct FS_ObjNode {
    struct FS_ObjNode *on_CameraRoot;
    struct CameraInfo *on_Camera;
    S32 on_Pending;
    S64 on_File_Size;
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
"""

CHECKS = r"""
int main(void)
{
    struct USB2_IORequest control_io = {0};
    struct USB2_IORequest *requests[] = { &control_io };
    struct USB2_SetupData setup;
    struct USB2_EPResource control = { requests, &setup };
    struct USB2_Register registration = { &control };
    struct USB2_Interface_Desc interface = { 2 };
    struct USB2_DriverMessage start = { &interface };
    struct USB_Struct usb = { &registration, &start, 0 };
    U8 status[12];
    assert(_usb_Class_Request(&usb, PTP_USB_DeviceReset, FALSE, NULL, 0) == 0);
    assert(_usb_Class_Request(&usb, PTP_USB_GetDeviceStatus, TRUE, status, sizeof(status)) == 4);
    assert(control_count == 2 && !control_io.io_Data);

    struct CameraInfo camera = {0};
    struct FS_ObjNode node = { &node, &camera, TRUE, PTP_MAX_UPLOAD };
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
                  ("_usb_Class_Request.c", "_fs__FSWrite.c")) + "\n" + CHECKS
    )
    subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(temp), str(source), "-o", str(temp / "recovery")], check=True)
    subprocess.run([str(temp / "recovery")], check=True)

print("PTP control setup, staging write failure, and large-write selection checks passed.")
