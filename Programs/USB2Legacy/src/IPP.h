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
#define IPP_KEYWORD_MAX 255U
#define IPP_OUTPUT_BIN_MAX 255U
#define IPP_LANGUAGE_MAX 63U
#define IPP_TAG_LOCALIZED_NAME 0x36
#define IPP_TAG_NAME 0x42
#define IPP_TAG_ENUM 0x23
#define IPP_PRIORITY_MAX 100U
#define IPP_FINISHINGS_MAX 8U
#define IPP_PAGE_RANGES_MAX 16U
#define IPP_TAG_RANGE 0x33
#define IPP_FINISHINGS_NONE 3U
#define IPP_TAG_KEYWORD 0x44
#define IPP_ORIENTATION_FIRST 3U
#define IPP_ORIENTATION_COUNT 4U

#define IPP_READ_SIZE 4096U

struct IPPReader
{
	struct USB2_EPResource *Endpoint;
	U8 Data[IPP_READ_SIZE];
	U32 Start;
	U32 End;
	U64 Deadline;
	S32 Framed;
	S32 Pending;
	S32 Touched;
	S32 Interrupted;
};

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

struct IPPPageRange
{
	U32 First;
	U32 Last;
};

struct IPPRequest
{
	enum IPPOperation Operation;
	U32 RequestID;
	U32 JobID;
	U32 Copies;
	U32 Priority;
	U32 Quality;
	U32 NumberUp;
	U32 Finishings[IPP_FINISHINGS_MAX];
	U32 FinishingsCount;
	struct IPPPageRange PageRanges[IPP_PAGE_RANGES_MAX];
	U32 PageRangeCount;
	U8 Orientation;
	U32 Resolution[2];
	U8 ResolutionUnit;
	U8 OutputBinTag;
	S32 CompletedJobs;
	S32 Supplies;
	FILE *File;
	U32 FileSize;
	const char *Format;
	const char *JobName;
	const char *HoldUntil;
	const char *Sides;
	const char *Media;
	const char *ColorMode;
	const char *OutputBin;
	const char *OutputBinLanguage;
	char OutputBinName[IPP_OUTPUT_BIN_MAX + 1];
};

S32 IPP_JobOptions( const struct IPPRequest *request );
S32 IPP_Language( const U8 *text, U32 length );
S32 IPP_ValidJobName( const U8 *text, size_t length );
S32 IPP_Keyword( const U8 *text, size_t length );
S32 IPP_ReadResponse( struct IPPReader *reader, U8 *body, U32 capacity, U32 request_id );
const char *IPP_JobAction( enum IPPOperation operation );
enum IPPReply IPP_Describe( const U8 *data, U32 size, const struct IPPRequest *request );

#endif
