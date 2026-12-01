/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_IPP_H
#define USB2_LEGACY_IPP_H

#include "Legacy.h"

#define IPP_PATH "/ipp/print"
#define IPP_TIMEOUT 30000000U
#define IPP_RESPONSE_MAX ( 256U * 1024 )
#define IPP_JOB_ID_MAX 0x7fffffffU
#define IPP_COPIES_MAX 0x7fffffffU
#define IPP_NUMBER_UP_MAX 0x7fffffffU
#define IPP_JOB_LIST_MAX 64U
#define IPP_JOB_NAME_MAX 255U
#define IPP_ORIENTATION_FIRST 3U
#define IPP_ORIENTATION_COUNT 4U

extern const char *const IPP_OrientationNames[IPP_ORIENTATION_COUNT];

enum IPPOperation
{
	IPP_PRINT_JOB = 0x02,
	IPP_VALIDATE_JOB = 0x04,
	IPP_CANCEL_JOB = 0x08,
	IPP_GET_JOB_ATTRIBUTES = 0x09,
	IPP_GET_JOBS = 0x0a,
	IPP_GET_PRINTER_ATTRIBUTES = 0x0b,
	IPP_HOLD_JOB = 0x0c,
	IPP_RELEASE_JOB = 0x0d,
	IPP_IDENTIFY_PRINTER = 0x3c
};

enum IPPReply
{
	IPP_REPLY_INVALID,
	IPP_REPLY_OK,
	IPP_REPLY_REJECTED,
	IPP_REPLY_ACCEPTED_WITH_CHANGES
};

struct IPPRequest
{
	enum IPPOperation Operation;
	U32 RequestID;
	U32 JobID;
	U32 Copies;
	U32 Quality;
	U32 NumberUp;
	U8 Orientation;
	U32 Resolution[2];
	U8 ResolutionUnit;
	S32 CompletedJobs;
	S32 Supplies;
	FILE *File;
	U32 FileSize;
	const char *Format;
	const char *JobName;
	const char *Sides;
	const char *Media;
	const char *ColorMode;
};

S32 IPP_ValidJobName( const U8 *text, size_t length );
S32 IPP_Keyword( const U8 *text, size_t length );
S32 IPP_ReadResponse( struct USB2_EPResource *in, U8 *body, U32 capacity, U32 request_id );
const char *IPP_JobAction( enum IPPOperation operation );
enum IPPReply IPP_Describe( const U8 *data, U32 size, const struct IPPRequest *request );

#endif
