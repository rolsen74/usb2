
#ifndef USB2_AUDIO_TEST_WAV_FILE_H
#define USB2_AUDIO_TEST_WAV_FILE_H

#define AUDIO_TEST_WAV_LIMIT ( 32U * 1024U * 1024U )

struct AudioWav;
struct AudioWavLayout;

S32 Audio_TestReadWav( BPTR file, U8 *data, U32 size );
BPTR Audio_TestOpenWav( const char *name, struct AudioWavLayout *wav );
U8 *Audio_TestLoadWav( const char *name, struct AudioWav *wav );

#endif
