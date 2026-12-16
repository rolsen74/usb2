
#ifndef USB2_AUDIO_TEST_ENDPOINT_LIST_H
#define USB2_AUDIO_TEST_ENDPOINT_LIST_H

S32 Audio_TestQueryEndpoints( struct IOStdReq *io, struct AudioEndpoint *entries, U32 capacity, U32 *count, BOOL *usbComplete );
struct AudioEndpoint *Audio_TestGetEndpoints( U32 *count, BOOL *usbComplete );

#endif
