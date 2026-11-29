#ifndef USB2_SDR_OUTPUT_FILE_H
#define USB2_SDR_OUTPUT_FILE_H

#include <dos/dos.h>
#include <devices/usb2.h>

BPTR SDR_OpenOutput( const char *path, const char **failure );
const char *SDR_AppendOutput( BPTR file, const U8 *data, U32 bytes, U64 completeBytes );

#endif
