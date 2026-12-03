/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_AV_TOOL_H
#define USB2_AV_TOOL_H

#include <interfaces/usb2av.h>

S32 AV_Number( const char *text, U32 limit, U32 *value );
S32 AV_Save( const char *path, const U8 *data, U32 length );
U8 *AV_Load( const char *path, U32 *size, U32 limit );
S32 AV_Report( S32 result );
S32 AV_InspectXml( const U8 *xml, U32 size );
S32 AV_AudioFile( int argc, char **argv );
S32 AV_VideoFiles( int argc, char **argv );
S32 AV_BulkSend( struct USB2AVIFace *av, const struct USB2_AVInfo *target, U16 entity, const char *path );
S32 AV_Watch( struct USB2AVIFace *av, const struct USB2_AVInfo *target, U32 seconds, U16 entity, const char *path );

#endif
