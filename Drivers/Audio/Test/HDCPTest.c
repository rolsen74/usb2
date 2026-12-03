
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <devices/usb2.h>
#include <stddef.h>
#include <string.h>

// --

#define AMISSL_V331 35
#define AMISSL_V41X 47
#define AMISSL_GET_INTERFACE ( TAG_USER + 0x0f )
#define AMISSL_USES_OPENSSL_STRUCTS ( TAG_USER + 0x0c )
#define UAC4_HDCP_SUBHEADER_SIZE 18
#define UAC4_HDCP_SUBHEADER_ID 1

typedef struct evp_cipher_ctx_st EVP_CIPHER_CTX;
typedef struct evp_cipher_st EVP_CIPHER;
typedef struct evp_md_st EVP_MD;
typedef struct engine_st ENGINE;

struct HDCPMasterIFace
{
	struct InterfaceData Data;
	APTR BeforeClose[6];
	void APICALL (*CloseAmiSSL)( struct HDCPMasterIFace * );
	APTR BeforeOpen[2];
	LONG APICALL (*OpenAmiSSLTagList)( struct HDCPMasterIFace *, LONG, struct TagItem * );
};

// Vector indices count Obtain as zero. Only opaque handles cross the ABI.
#define HDCP_SSL_PREFIX(name, cipher, mac, random, sha) \
	struct name \
	{ \
		struct InterfaceData Data; \
		APTR BeforeCipher[cipher]; \
		int APICALL (*EVP_CipherInit_ex)( struct name *, EVP_CIPHER_CTX *, const EVP_CIPHER *, \
			ENGINE *, const U8 *, const U8 *, int ); \
		int APICALL (*EVP_CipherUpdate)( struct name *, EVP_CIPHER_CTX *, U8 *, int *, const U8 *, int ); \
		APTR BeforeFinal[1]; \
		int APICALL (*EVP_CipherFinal_ex)( struct name *, EVP_CIPHER_CTX *, U8 *, int * ); \
		APTR BeforeHMAC[mac - ( cipher + 4 )]; \
		U8 * APICALL (*HMAC)( struct name *, const EVP_MD *, const void *, int, \
			const U8 *, size_t, U8 *, unsigned int * ); \
		APTR BeforeRand[random - mac - 1]; \
		int APICALL (*RAND_bytes)( struct name *, U8 *, int ); \
		APTR BeforeSHA[sha - random - 1]; \
	}

HDCP_SSL_PREFIX( HDCPSSL5Prefix, 722, 873, 1347, 2536 );
HDCP_SSL_PREFIX( HDCPSSL6Prefix, 495, 615, 995, 1825 );

#undef HDCP_SSL_PREFIX

struct HDCPSSL5IFace
{
	struct HDCPSSL5Prefix Prefix;
	const EVP_MD * APICALL (*EVP_sha256)( struct HDCPSSL5IFace * );
	APTR BeforeCTR[3201 - 2536 - 1];
	const EVP_CIPHER * APICALL (*EVP_aes_128_ctr)( struct HDCPSSL5IFace * );
	APTR BeforeContext[3405 - 3201 - 1];
	EVP_CIPHER_CTX * APICALL (*EVP_CIPHER_CTX_new)( struct HDCPSSL5IFace * );
	void APICALL (*EVP_CIPHER_CTX_free)( struct HDCPSSL5IFace *, EVP_CIPHER_CTX * );
};

struct HDCPSSL6IFace
{
	struct HDCPSSL6Prefix Prefix;
	const EVP_MD * APICALL (*EVP_sha256)( struct HDCPSSL6IFace * );
	APTR BeforeCTR[2077 - 1825 - 1];
	const EVP_CIPHER * APICALL (*EVP_aes_128_ctr)( struct HDCPSSL6IFace * );
	APTR BeforeContext[2203 - 2077 - 1];
	EVP_CIPHER_CTX * APICALL (*EVP_CIPHER_CTX_new)( struct HDCPSSL6IFace * );
	void APICALL (*EVP_CIPHER_CTX_free)( struct HDCPSSL6IFace *, EVP_CIPHER_CTX * );
};

#define HDCP_CHECK_VECTOR(type, field, slot) \
	_Static_assert( offsetof( struct type, field ) == sizeof( struct InterfaceData ) + ( slot ) * sizeof( APTR ), #field )

HDCP_CHECK_VECTOR( HDCPMasterIFace, OpenAmiSSLTagList, 9 );
HDCP_CHECK_VECTOR( HDCPSSL5IFace, Prefix.EVP_CipherInit_ex, 722 );
HDCP_CHECK_VECTOR( HDCPSSL5IFace, Prefix.RAND_bytes, 1347 );
HDCP_CHECK_VECTOR( HDCPSSL5IFace, EVP_sha256, 2536 );
HDCP_CHECK_VECTOR( HDCPSSL5IFace, EVP_aes_128_ctr, 3201 );
HDCP_CHECK_VECTOR( HDCPSSL5IFace, EVP_CIPHER_CTX_new, 3405 );
HDCP_CHECK_VECTOR( HDCPSSL6IFace, Prefix.EVP_CipherInit_ex, 495 );
HDCP_CHECK_VECTOR( HDCPSSL6IFace, Prefix.RAND_bytes, 995 );
HDCP_CHECK_VECTOR( HDCPSSL6IFace, EVP_sha256, 1825 );
HDCP_CHECK_VECTOR( HDCPSSL6IFace, EVP_aes_128_ctr, 2077 );
HDCP_CHECK_VECTOR( HDCPSSL6IFace, EVP_CIPHER_CTX_new, 2203 );

#undef HDCP_CHECK_VECTOR

#define HDCP_SSL_CALL( crypto, member, ... ) \
	( ( crypto )->Version6 ? \
		( (struct HDCPSSL6IFace *) ( crypto )->Interface )->member( __VA_ARGS__ ) : \
		( (struct HDCPSSL5IFace *) ( crypto )->Interface )->member( __VA_ARGS__ ) )

struct HDCPCrypto
{
	struct Library *Library;
	struct HDCPMasterIFace *Master;
	struct Interface *Interface;
	U8 Version6;
};

struct HDCPSubheader
{
	U64 InputCounter;
	U32 StreamCounter;
	U16 Offset;
};

// --

static S32
OpenVersion( struct HDCPCrypto *crypto, LONG version )
{
	struct TagItem tags[3];

	crypto->Interface = NULL;
	tags[0].ti_Tag = AMISSL_USES_OPENSSL_STRUCTS;
	tags[0].ti_Data = TRUE;
	tags[1].ti_Tag = AMISSL_GET_INTERFACE;
	tags[1].ti_Data = (Tag) &crypto->Interface;
	tags[2].ti_Tag = TAG_END;
	tags[2].ti_Data = 0;

	if ( crypto->Master->OpenAmiSSLTagList( version, tags ) )
	{
		crypto->Interface = NULL;

		return ( FALSE );
	}

	if ( ! crypto->Interface )
	{
		crypto->Master->CloseAmiSSL();

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
OpenCrypto( struct HDCPCrypto *crypto )
{
	crypto->Library = OpenLibrary( "amisslmaster.library", 5 );

	if ( ! crypto->Library )
	{
		return ( FALSE );
	}

	crypto->Master = (PTR) GetInterface( crypto->Library, "main", 1, NULL );

	if ( ! crypto->Master )
	{
		return ( FALSE );
	}

	if ( OpenVersion( crypto, AMISSL_V41X ) )
	{
		crypto->Version6 = TRUE;

		return ( TRUE );
	}

	return ( OpenVersion( crypto, AMISSL_V331 ) );
}

// --

static void
CloseCrypto( struct HDCPCrypto *crypto )
{
	if ( crypto->Interface )
	{
		crypto->Master->CloseAmiSSL();
	}

	if ( crypto->Master )
	{
		DropInterface( (PTR) crypto->Master );
	}

	if ( crypto->Library )
	{
		CloseLibrary( crypto->Library );
	}
}

// --

static U64
ReadLE( const U8 *data, U32 size )
{
	U64 value;
	U32 index;

	value = 0;

	for( index = 0; index < size; index++ )
	{
		value |= (U64) data[index] << ( 8 * index );
	}

	return ( value );
}

// --

static S32
ReadSubheader( const U8 *data, U32 length, struct HDCPSubheader *header )
{
	U16 offset;

	if ( ( length != UAC4_HDCP_SUBHEADER_SIZE ) || ( ReadLE( data, 2 ) != UAC4_HDCP_SUBHEADER_SIZE ) ||
		( ReadLE( data + 2, 2 ) != UAC4_HDCP_SUBHEADER_ID ) )
	{
		return ( FALSE );
	}

	offset = ReadLE( data + 4, 2 );

	if ( offset > 15 )
	{
		return ( FALSE );
	}

	header->Offset = offset;

	header->StreamCounter = ReadLE( data + 6, 4 );

	header->InputCounter = ReadLE( data + 10, 8 );

	return ( TRUE );
}

// --

static void
BuildCounter( U64 riv, const struct HDCPSubheader *header, U8 *counter )
{
	U64 upper;
	U32 index;

	upper = riv ^ header->StreamCounter;

	for( index = 0; index < 8; index++ )
	{
		counter[index] = upper >> ( 56 - 8 * index );
		counter[8 + index] = header->InputCounter >> ( 56 - 8 * index );
	}
}

// --

static S32
CheckCipher( struct HDCPCrypto *crypto, const struct HDCPSubheader *header )
{
	// Synthetic HDCP inputs that produce the SP 800-38A F.5.1 AES-128-CTR key and counter.
	static const U8 session[] =
	{
		0x8e, 0xdb, 0xb0, 0xb3, 0x8d, 0x0b, 0x77, 0x03,
		0x0e, 0x52, 0xb0, 0x2d, 0xac, 0x6a, 0xea, 0x99
	};
	static const U8 plain[] =
	{
		0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96, 0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a,
		0xae, 0x2d, 0x8a, 0x57, 0x1e, 0x03, 0xac, 0x9c, 0x9e, 0xb7, 0x6f, 0xac, 0x45, 0xaf, 0x8e, 0x51
	};
	static const U8 expected[] =
	{
		0x87, 0x4d, 0x61, 0x91, 0xb6, 0x20, 0xe3, 0x26, 0x1b, 0xef, 0x68, 0x64, 0x99, 0x0d, 0xb6, 0xce,
		0x98, 0x06, 0xf6, 0x6b, 0x79, 0x70, 0xfd, 0xff, 0x86, 0x17, 0x18, 0x7b, 0xb9, 0xff, 0xfd, 0xff
	};

	EVP_CIPHER_CTX *context;
	const EVP_CIPHER *algorithm;

	U8 output[sizeof( plain ) + 16];
	U8 key[16];
	U8 counter[16];
	U32 index;
	int produced;
	int final;
	S32 ok;

	for( index = 0; index < sizeof( key ); index++ )
	{
		key[index] = session[index] ^ 0xa5;
	}

	BuildCounter( 0xf0f1f2f3e5d7c5b2ULL, header, counter );

	context = HDCP_SSL_CALL( crypto, EVP_CIPHER_CTX_new );

	if ( ! context )
	{
		return ( FALSE );
	}

	algorithm = HDCP_SSL_CALL( crypto, EVP_aes_128_ctr );

	produced = 0;
	final = 0;
	ok = ( algorithm ) &&
		( HDCP_SSL_CALL( crypto, Prefix.EVP_CipherInit_ex, context, algorithm, NULL, key, counter, 1 ) == 1 ) &&
		( HDCP_SSL_CALL( crypto, Prefix.EVP_CipherUpdate, context, output, &produced, plain, sizeof( plain ) ) == 1 ) &&
		( produced == sizeof( plain ) ) &&
		( HDCP_SSL_CALL( crypto, Prefix.EVP_CipherFinal_ex, context, output + produced, &final ) == 1 ) &&
		( ! final ) && ( ! memcmp( output, expected, sizeof( expected ) ) );

	HDCP_SSL_CALL( crypto, EVP_CIPHER_CTX_free, context );

	return ( ok );
}

// --

static S32
CheckAuthenticationPrimitives( struct HDCPCrypto *crypto )
{
	// RFC 4231 HMAC-SHA-256 test case 1 with a 20-byte 0x0b key.
	static const U8 expected[] =
	{
		0xb0, 0x34, 0x4c, 0x61, 0xd8, 0xdb, 0x38, 0x53, 0x5c, 0xa8, 0xaf, 0xce, 0xaf, 0x0b, 0xf1, 0x2b,
		0x88, 0x1d, 0xc2, 0x00, 0xc9, 0x83, 0x3d, 0xa7, 0x26, 0xe9, 0x37, 0x6c, 0x2e, 0x32, 0xcf, 0xf7
	};

	const EVP_MD *sha;

	U8 key[20];
	U8 output[sizeof( expected )];
	U8 random[16];
	unsigned int length;

	memset( key, 0x0b, sizeof( key ) );

	sha = HDCP_SSL_CALL( crypto, EVP_sha256 );

	length = 0;

	return ( ( sha ) && ( HDCP_SSL_CALL( crypto, Prefix.HMAC, sha, key, sizeof( key ),
		(const U8 *) "Hi There", 8, output, &length ) == output ) &&
		( length == sizeof( output ) ) && ( ! memcmp( output, expected, sizeof( expected ) ) ) &&
		( HDCP_SSL_CALL( crypto, Prefix.RAND_bytes, random, sizeof( random ) ) == 1 ) );
}

// --

S32
Audio_TestHDCP( const char *path )
{
	static const U8 sample[] =
	{
		18, 0, 1, 0, 15, 0, 0x45, 0x33, 0x22, 0x11,
		0xff, 0xfe, 0xfd, 0xfc, 0xfb, 0xfa, 0xf9, 0xf8
	};

	struct HDCPCrypto crypto;
	struct HDCPSubheader header;

	U8 data[UAC4_HDCP_SUBHEADER_SIZE + 1];
	BPTR file;
	LONG length;
	S32 ok;

	if ( path )
	{
		file = Open( path, MODE_OLDFILE );

		if ( ! file )
		{
			Printf( "Could not open HDCP subheader file (DOS error %ld).\n", IoErr() );

			return ( RETURN_FAIL );
		}

		length = Read( file, data, sizeof( data ) );

		Close( file );

		if ( ( length != UAC4_HDCP_SUBHEADER_SIZE ) || ( ! ReadSubheader( data, length, &header ) ) )
		{
			Printf( "Expected one valid 18-byte UAC4 HDCP subheader.\n" );

			return ( RETURN_FAIL );
		}

		Printf( "Audio offset %lu, stream counter $%08lx, input counter $%08lx%08lx.\n",
			(U32) header.Offset, header.StreamCounter, (U32) ( header.InputCounter >> 32 ), (U32) header.InputCounter );

		return ( RETURN_OK );
	}

	if ( ( ! ReadSubheader( sample, sizeof( sample ), &header ) ) || ( header.Offset != 15 ) ||
		( header.StreamCounter != 0x11223345 ) ||
		( header.InputCounter != 0xf8f9fafbfcfdfeffULL ) )
	{
		Printf( "UAC4 HDCP subheader test failed.\n" );

		return ( RETURN_FAIL );
	}

	memset( &crypto, 0, sizeof( crypto ) );

	if ( ! OpenCrypto( &crypto ) )
	{
		CloseCrypto( &crypto );

		Printf( "Could not open a supported AmiSSL crypto interface.\n" );

		return ( RETURN_FAIL );
	}

	ok = ( CheckCipher( &crypto, &header ) ) && ( CheckAuthenticationPrimitives( &crypto ) );

	CloseCrypto( &crypto );

	Printf( "UAC4 HDCP subheader and AmiSSL AES-CTR, HMAC-SHA-256 and random source checks %s.\n",
		ok ? "passed" : "failed" );

	return ( ok ? RETURN_OK : RETURN_FAIL );
}

// --
