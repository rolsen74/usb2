#ifndef USB2_LEGACY_BULK_DISPLAY_H
#define USB2_LEGACY_BULK_DISPLAY_H

#include "Legacy.h"

#define BDP_PACKET_SIZE 64U
#define BDP_NOTIFICATION_MAX 255U
#define BDP_SINK_SLOTS 16U
#define BDP_RESPONSE_READY 1U
#define BDP_EVENT 2U
#define BDP_DETACHED (-1)
#define BDP_IMMEDIATE_MAX 60U
#define BDP_CONTROL_LIMIT 4096U

struct BDPMap
{
	U8 Primary[BDP_SINK_SLOTS];
	U8 Secondary;
	U8 Notification;
};

struct BDPNotice
{
	U32 Type;
	U32 Sink;
	U32 InlineLength;
	U32 PendingLength;
	U8 Bytes[BDP_NOTIFICATION_MAX];
};

S32 BDP_ReadNotice( struct USB2_EPResource *endpoint, const struct BDPMap *map, struct BDPNotice *notice );
void BDP_ShowNotice( const struct BDPNotice *notice );
S32 BDP_GetResponse( struct USB2_Register *reg, U16 index, U32 pending );
S32 BDP_Transfer( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map, U32 sink, int argc, char **argv );

#endif
