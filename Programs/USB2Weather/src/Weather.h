
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef USB2_WEATHER_H
#define USB2_WEATHER_H

#include <proto/usb2.h>

#define WEATHER_VENDOR 0x1941
#define WEATHER_PRODUCT 0x8021
#define WEATHER_BLOCK_SIZE 32U
#define WEATHER_RECORD_SIZE 16U
#define WEATHER_SOLAR_SIZE 20U

struct WeatherDevice
{
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
};

BOOL Weather_Open( struct WeatherDevice *device, U32 index );
void Weather_Close( struct WeatherDevice *device );
BOOL Weather_Read( struct WeatherDevice *device, BOOL solar, U8 *record );
void Weather_Print( const U8 *record, BOOL solar );
U16 Weather_Word( const U8 *bytes );

#endif
