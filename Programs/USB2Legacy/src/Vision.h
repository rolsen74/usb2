/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_VISION_H
#define USB2_LEGACY_VISION_H

#define VISION_HEADER_SIZE 12U
#define VISION_PAYLOAD_MAX 65535U
#define VISION_PACKET_MAX ( VISION_HEADER_SIZE + VISION_PAYLOAD_MAX )
#define VISION_VECTOR_SIZE 12U
#define VISION_READ_COMMAND 0x0800
#define VISION_WRITE_COMMAND 0x0802
#define VISION_READ_STACKED 0x0806
#define VISION_WRITE_STACKED 0x0808
#define VISION_CAP_WRITTEN_LENGTH ( 1U << 11 )
#define VISION_CAP_STACKED ( 1U << 13 )

struct VisionControl
{
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U64 Bootstrap;
	U64 Capabilities;
	U32 Version;
	U32 CommandMax;
	U32 AckMax;
	U32 Timeout;
	U16 RequestID;
};

void Legacy_VisionPutLE( U8 *bytes, U32 count, U64 value );
S32 Legacy_VisionAddress( const char *text, U64 *address );
S32 Legacy_VisionStatus( const char *operation, U16 status );
void Legacy_VisionInit( struct VisionControl *control, struct USB2_EPResource *in, struct USB2_EPResource *out );
S32 Legacy_VisionOpen( struct VisionControl *control, struct USB2_EPResource *in, struct USB2_EPResource *out, S32 configure );
S32 Legacy_VisionBootstrap( struct VisionControl *control );
S32 Legacy_VisionRead( struct VisionControl *control, U64 address, U16 length, U8 *data );
S32 Legacy_VisionReadFile( struct VisionControl *control, char **args );
S32 Legacy_VisionReadStack( struct VisionControl *control, U32 count, const char *path, char **args );
S32 Legacy_VisionWrite( struct VisionControl *control, U32 count, char **args, S32 stacked );
S32 Legacy_VisionExchange( struct VisionControl *control, U16 command, U8 *request, U32 size, U8 *reply, U32 limit, U16 *status );

#endif
