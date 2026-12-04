
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include "inc/DescriptorFields.h"

// --

static const struct ClassDescriptor CDCDescriptors[] =
{
	[0x00] = { "CDC header", DESC_FIELDS( DESC_VERSION(bcdCDC) ), NULL },
	[0x01] = { "CDC call management",
		DESC_FIELDS( DESC_BITS(bmCapabilities, 1), DESC_BYTE(bDataInterface) ), NULL },
	[0x02] = { "CDC abstract control management", DESC_FIELDS( DESC_BITS(bmCapabilities, 1) ), NULL },
	[0x03] = { "CDC direct line management", DESC_FIELDS( DESC_BITS(bmCapabilities, 1) ), NULL },
	[0x09] = { "CDC ISDN USB terminal", DESC_FIELDS( DESC_BYTE(bEntityId), DESC_BYTE(bInInterface),
		DESC_BYTE(bOutInterface), DESC_BITS(bmOptions, 1) ), NULL },
	[0x0a] = { "CDC ISDN network terminal", DESC_FIELDS( DESC_BYTE(bEntityId), DESC_BYTE(iName),
		DESC_BYTE(bChannel), DESC_BYTE(bPhysicalInterface) ), NULL },
	[0x0b] = { "CDC ISDN protocol unit", DESC_FIELDS( DESC_BYTE(bEntityId), DESC_BITS(bProtocol, 1) ), NULL },
	[0x0c] = { "CDC ISDN extension unit", DESC_FIELDS( DESC_BYTE(bEntityId),
		DESC_BITS(bExtensionCode, 1), DESC_BYTE(iName) ), NULL },
	[0x0d] = { "CDC ISDN multichannel management", DESC_FIELDS( DESC_BITS(bmCapabilities, 1) ), NULL },
	[0x0e] = { "CDC CAPI management", DESC_FIELDS( DESC_BITS(bmCapabilities, 1) ), NULL },
	[0x0f] = { "CDC Ethernet networking",
		DESC_FIELDS( DESC_BYTE(iMACAddress), DESC_BITS(bmEthernetStatistics, 4),
			DESC_WORD(wMaxSegmentSize), DESC_BITS(wNumberMCFilters, 2), DESC_BYTE(bNumberPowerFilters) ), NULL },
	[0x10] = { "CDC ATM networking", DESC_FIELDS( DESC_BYTE(iEndSystemIdentifier),
		DESC_BITS(bmDataCapabilities, 1), DESC_BITS(bmATMDeviceStatistics, 1), DESC_WORD(wType2MaxSegmentSize),
		DESC_WORD(wType3MaxSegmentSize), DESC_WORD(wMaxVC) ), NULL },
	[0x12] = { "CDC Mobile Direct Line Model", DESC_FIELDS( DESC_VERSION(bcdVersion), DESC_UUID(bGUID) ), NULL },
	[0x13] = { "CDC Mobile Direct Line Model detail", DESC_FIELDS( DESC_BITS(bGuidDescriptorType, 1) ), NULL },
	[0x15] = { "CDC OBEX", DESC_FIELDS( DESC_VERSION(bcdVersion) ), NULL },
	[0x19] = { "CDC OBEX service", DESC_FIELDS( DESC_BITS(bmRole, 1), DESC_UUID(bServiceUUID), DESC_VERSION(bcdServiceVersion) ), NULL },
	[0x1a] = { "CDC network control model",
		DESC_FIELDS( DESC_VERSION(bcdNcmVersion), DESC_BITS(bmNetworkCapabilities, 1) ), NULL },
	[0x1b] = { "CDC mobile broadband interface model",
		DESC_FIELDS( DESC_VERSION(bcdMBIMVersion), DESC_WORD(wMaxControlMessage), DESC_BYTE(bNumberFilters),
			DESC_BYTE(bMaxFilterSize), DESC_WORD(wMaxSegmentSize), DESC_BITS(bmNetworkCapabilities, 1) ), NULL },
	[0x1c] = { "CDC MBIM extended",
		DESC_FIELDS( DESC_VERSION(bcdMBIMExtendedVersion), DESC_BYTE(bMaxOutstandingCommandMessages),
			DESC_WORD(wMTU) ), NULL }
};

static const struct DescriptorField *const SmartCardFields =
	DESC_FIELDS( DESC_VERSION(bcdCCID), DESC_BYTE(bMaxSlotIndex), DESC_BITS(bVoltageSupport, 1),
		DESC_BITS(dwProtocols, 4), DESC_LONG(dwDefaultClock), DESC_LONG(dwMaximumClock),
		DESC_BYTE(bNumClockSupported), DESC_LONG(dwDataRate), DESC_LONG(dwMaxDataRate),
		DESC_BYTE(bNumDataRatesSupported), DESC_LONG(dwMaxIFSD), DESC_BITS(dwSynchProtocols, 4),
		DESC_BITS(dwMechanical, 4), DESC_BITS(dwFeatures, 4), DESC_LONG(dwMaxCCIDMessageLength),
		DESC_BITS(bClassGetResponse, 1), DESC_BITS(bClassEnvelope, 1), DESC_WORD(wLcdLayout),
		DESC_BITS(bPINSupport, 1), DESC_BYTE(bMaxCCIDBusySlots) );

static const struct ClassDescriptor CCIDDescriptor = { "CCID class descriptor", SmartCardFields, NULL };
static const struct ClassDescriptor ICCDDescriptor = { "ICCD class descriptor", SmartCardFields, NULL };

static const struct ClassDescriptor WireAdapterDescriptor =
{
	"Wireless USB wire adapter descriptor",
	DESC_FIELDS( DESC_VERSION(bcdWAVersion), DESC_BYTE(bNumPorts), DESC_BITS(bmAttributes, 1),
		DESC_WORD(wNumRPipes), DESC_WORD(wRPipeMaxBlock), DESC_BYTE(bRPipeBlockSize),
		DESC_BYTE(bPwrOn2PwrGood), DESC_BYTE(bNumMMCIEs) ),
	NULL
};

static const struct ClassDescriptor I3CDescriptor =
{
	"USB I3C class descriptor",
	DESC_FIELDS( DESC_VERSION(bcdUSBI3CVersion), DESC_BITS(bmAttributes, 2) ), NULL
};

static const struct ClassDescriptor TypeCBridge =
{
	"USB Type-C Bridge capability",
	DESC_FIELDS( DESC_VERSION(bcdVersion), DESC_BITS(bmConnectorMask, 2), DESC_BITS(bmAttributes, 1) ), NULL
};

static const struct ClassDescriptor PHDCFunction =
{
	"Personal Healthcare class function",
	DESC_FIELDS( DESC_BYTE(bPHDCDataCode), DESC_BITS(bmCapability, 1) ), NULL
};

static const struct ClassDescriptor PHDCQoS =
{
	"Personal Healthcare quality of service",
	DESC_FIELDS( DESC_BYTE(bQoSEncodingVersion), DESC_BITS(bmLatencyReliability, 1) ), NULL
};

static const struct ClassDescriptor PHDCUnknownQoS =
{
	"Personal Healthcare quality of service",
	DESC_FIELDS( DESC_BYTE(bQoSEncodingVersion) ), NULL
};

static const struct DescriptorField PHDCNoFields[] = { { NULL, 0, DESC_HEX } };

static const struct ClassDescriptor PHDCMetadata =
{
	"Personal Healthcare endpoint metadata", PHDCNoFields, NULL
};

static U32
PHDC_Specializations( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset )
{
	return ( Descriptor_List( out, data, length, offset,
		DESC_FIELDS( DESC_BITS(wDevSpecialization, 2) ), data[3] ) );
}

static const struct ClassDescriptor PHDCExtension =
{
	"Personal Healthcare IEEE 11073 function extension",
	DESC_FIELDS( DESC_BYTE(bReserved), DESC_BYTE(bNumDevSpecs) ), PHDC_Specializations
};

// --

const struct ClassDescriptor *
PHDC_Descriptor( const U8 *data, U32 length, S32 ieee_extension )
{
	switch ( data[1] )
	{
		case 0x20: return ( &PHDCFunction );
		case 0x21: return ( ( ( length >= 3 ) && ( data[2] == 1 ) ) ? &PHDCQoS : &PHDCUnknownQoS );
		case 0x22: return ( &PHDCMetadata );
		case 0x30: return ( ieee_extension ? &PHDCExtension : NULL );
	}

	return ( NULL );
}

// --

static const struct ClassDescriptor DFUDescriptor =
{
	"DFU functional descriptor",
	DESC_FIELDS( DESC_BITS(bmAttributes, 1), DESC_WORD(wDetachTimeOut), DESC_WORD(wTransferSize),
		DESC_VERSION(bcdDFUVersion) ),
	NULL
};

// --

static U32
CDC_Union_Interfaces( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset )
{
	return ( Descriptor_List( out, data, length, offset, DESC_FIELDS( DESC_BYTE(bSubordinateInterface) ),
		length - offset ) );
}

static const struct ClassDescriptor CDCUnion =
{
	"CDC union", DESC_FIELDS( DESC_BYTE(bControlInterface) ), CDC_Union_Interfaces
};

// --

static U32
CS_Channel_Methods( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset )
{
	while ( length - offset >= 2 )
	{
		offset = Descriptor_Fields( out, data, length, offset,
			DESC_FIELDS( DESC_BYTE(bMethod), DESC_BITS(bReserved, 1) ) );
	}

	return ( offset );
}

// --

static U32
CS_AVData_Methods( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset )
{
	while ( offset < length )
	{
		offset = Descriptor_Fields( out, data, length, offset, DESC_FIELDS( DESC_BYTE(bMethod) ) );

		if ( length - offset >= 2 )
		{
			offset = Descriptor_Fields( out, data, length, offset, DESC_FIELDS( DESC_BITS(Padding, 1) ) );
		}
		else
		{
			break;
		}
	}

	return ( offset );
}

// --

static const struct ClassDescriptor CSGeneral =
{
	"Content Security general descriptor", DESC_FIELDS( DESC_VERSION(bcdVersion) ), NULL
};

static const struct ClassDescriptor CSMethod =
{
	"Content Security method descriptor",
	DESC_FIELDS( DESC_BYTE(bMethodID), DESC_BYTE(iCSMDescriptor), DESC_VERSION(bcdVersion) ), NULL
};

static const struct ClassDescriptor CSChannel =
{
	"Content Security channel", DESC_FIELDS( DESC_BYTE(bChannelID), DESC_BITS(bResourceType, 1) ), NULL
};

static const struct ClassDescriptor CSInterfaceChannel =
{
	"Content Security interface channel",
	DESC_FIELDS( DESC_BYTE(bChannelID), DESC_BITS(bResourceType, 1), DESC_BYTE(bInterfaceNumber),
		DESC_BYTE(bAlternateSetting), DESC_BYTE(bLogicalUnit) ), CS_Channel_Methods
};

static const struct ClassDescriptor CSEndpointChannel =
{
	"Content Security endpoint channel",
	DESC_FIELDS( DESC_BYTE(bChannelID), DESC_BITS(bResourceType, 1), DESC_BITS(bEndpointAddress, 1),
		DESC_BITS(bReserved1, 1), DESC_BITS(bReserved2, 1) ), CS_Channel_Methods
};

static const struct ClassDescriptor CSAVDataChannel =
{
	"Content Security AVData channel",
	DESC_FIELDS( DESC_BYTE(bChannelID), DESC_BITS(bResourceType, 1), DESC_BYTE(bInterfaceNumber),
		DESC_BYTE(bAlternateSetting), DESC_WORD(wEntityID), DESC_BYTE(bAVDataAltSetting) ), CS_AVData_Methods
};

// --

static const struct ClassDescriptor *
CS_Descriptor( const U8 *data, U32 length )
{
	switch ( data[1] )
	{
		case 0x21:
			return ( &CSGeneral );

		case 0x22:
			if ( length >= 4 )
			{
				switch ( data[3] )
				{
					case 0x01: return ( &CSInterfaceChannel );
					case 0x02: return ( &CSEndpointChannel );
					case 0x80: return ( &CSAVDataChannel );
				}
			}

			return ( &CSChannel );

		case 0x23:
			return ( &CSMethod );
	}

	return ( NULL );
}

// --

static const struct ClassDescriptor BDPDescriptor =
{
	"Bulk Display interface descriptor",
	DESC_FIELDS( DESC_VERSION(bcdVersion), DESC_BYTE(bNumStreamSinks), DESC_BITS(bReserved, 3) ),
	NULL
};

// --

const struct ClassDescriptor *
Descriptor_Lookup( const struct ClassDescriptor *table, U32 count, U32 index )
{
	if ( ( index < count ) && ( table[index].Name ) )
	{
		return ( & table[index] );
	}

	return ( NULL );
}

// --

const struct ClassDescriptor *
Class_Descriptor( const U8 *interface, const U8 *data, U32 length )
{
	if ( ! interface )
	{
		return ( NULL );
	}

	switch ( interface[5] )
	{
		case USBCLASS_AV_Device:
			return ( AV_Descriptor( interface, data, length ) );

		case USBCLASS_Audio:
			return ( Audio_Descriptor( interface, data, length ) );

		case USBCLASS_Video:
			return ( Video_Descriptor( interface, data, length ) );

		case USBCLASS_TypeC_Bridge:
			if ( ( length == 7 ) && ( data[1] == 0x21 ) && ( ! interface[6] ) && ( ! interface[7] ) )
			{
				return ( &TypeCBridge );
			}
			break;

		case USBCLASS_I3C:
			if ( ( data[1] == USBCLASS_I3C ) && ( length == 6 ) && ( ! interface[6] ) && ( ! interface[7] ) )
			{
				return ( &I3CDescriptor );
			}
			break;

		case USBCLASS_Bulk_Display:
			if ( ( data[1] == 0x21 ) && ( interface[6] == 0 ) && ( interface[7] == 0 ) )
			{
				return ( & BDPDescriptor );
			}
			break;

		case USBCLASS_CDC_Control:
		case USBCLASS_CDC_Data:
			if ( ( data[1] == DESC_CLASS_INTERFACE ) && ( length >= 3 ) )
			{
				if ( data[2] == 0x06 )
				{
					return ( & CDCUnion );
				}

				return ( DESC_LOOKUP( CDCDescriptors, data[2] ) );
			}
			break;

		case USBCLASS_Smart_Card:
			if ( ( data[1] == 0x21 ) && ( interface[6] == 0 ) && ( interface[7] <= 2 ) )
			{
				return ( interface[7] ? & ICCDDescriptor : & CCIDDescriptor );
			}
			break;

		case USBCLASS_Content_Security:
			if ( ( ! interface[6] ) && ( ! interface[7] ) )
			{
				return ( CS_Descriptor( data, length ) );
			}
			break;

		case USBCLASS_Wireless_Controller:
			if ( ( data[1] == 0x21 ) && ( interface[6] == 2 ) &&
				( ( interface[7] == 1 ) || ( interface[7] == 2 ) ) )
			{
				return ( & WireAdapterDescriptor );
			}
			break;

		case USBCLASS_Application_Specific:
			if ( ( data[1] == 0x21 ) && ( interface[6] == 1 ) &&
				( ( interface[7] == 1 ) || ( interface[7] == 2 ) ) )
			{
				return ( & DFUDescriptor );
			}
			break;
	}

	return ( NULL );
}
