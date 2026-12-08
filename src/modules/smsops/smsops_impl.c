/*
 * Copyright (C) 2015 Carsten Bock, ng-voice GmbH
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Kamailio is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 * Kamailio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

/*! \file
 * \brief Support for transformations
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/types.h>
#include <unistd.h>

#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/ut.h"
#include "../../core/trim.h"
#include "../../core/pvapi.h"
#include "../../core/dset.h"
#include "../../core/basex.h"

#include "../../core/strutils.h"
#include "../../core/parser/parse_content.h"


#include "smsops_impl.h"
#include "smsops_codec.h"

// Types of RP-DATA
typedef enum _rp_message_type
{
	RP_DATA_MS_TO_NETWORK = 0x00,
	RP_DATA_NETWORK_TO_MS = 0x01,
	RP_ACK_MS_TO_NETWORK = 0x02,
	RP_ACK_NETWORK_TO_MS = 0x03,
	RP_ERROR_MS_TO_NETWORK = 0x04,
	RP_ERROR_NETWORK_TO_MS = 0x05,
	RP_SMMA_MS_TO_NETWORK = 0x06,
} rp_message_type_t;

enum SMS_DATA
{
	SMS_ALL,
	SMS_RPDATA_TYPE,
	SMS_RPDATA_REFERENCE,
	SMS_RPDATA_ORIGINATOR,
	SMS_RPDATA_DESTINATION,
	SMS_TPDU_TYPE,
	SMS_TPDU_FLAGS,
	SMS_TPDU_CODING,
	SMS_TPDU_PAYLOAD,
	SMS_TPDU_PROTOCOL,
	SMS_TPDU_VALIDITY,
	SMS_TPDU_REFERENCE,
	SMS_TPDU_ORIGINATING_ADDRESS,
	SMS_TPDU_DESTINATION,
	SMS_UDH_CONCATSM_REF,
	SMS_UDH_CONCATSM_MAX_NUM_SM,
	SMS_UDH_CONCATSM_SEQ,
	SMS_TPDU_ORIGINATING_ADDRESS_FLAGS,
	SMS_TPDU_DESTINATION_FLAGS,
	SMS_RPDATA_ORIGINATOR_FLAGS,
	SMS_RPDATA_DESTINATION_FLAGS,
	SMS_RPDATA_CAUSE,
	SMS_TPDU_CLASS,
	SMS_TPDU_ALPHABET,
	SMS_TPDU_UD,
	SMS_TPDU_UDL,
	SMS_TPDU_STATUS,
	SMS_TPDU_SCTS,
	SMS_TPDU_DISCHARGE,
	SMS_TPDU_SINGLE_SHIFT,
	SMS_TPDU_LOCKING_SHIFT,
	SMS_TPDU_UDH,
	SMS_TPDU_MMS,
	SMS_TPDU_AUTO_ALPHABET,
	SMS_TPDU_PART,
	SMS_TPDU_COMMAND,
	SMS_TPDU_NUMBER,
	SMS_TPDU_FCS
};

// Types of the PDU-Message
typedef enum _pdu_message_type
{
	DELIVER = 0x00,
	SUBMIT = 0x01,
	COMMAND = 0x02,		  // from the MS
	STATUS_REPORT = 0x02, // to the MS
	ANY = 0x03,
} pdu_message_type_t;

#define TP_RD 0x4;
#define TP_VPF 0x16;
#define TP_SRR 0x32;
#define TP_UDHI 0x64;
#define TP_RP 0x128;

// Information element identifiers and corresponding structs.
// Only the supported ones are listed.
// Defined in TS 23.040, Sec. 9.2.3.24 and 9.2.3.24.1
#define TP_UDH_IE_CONCAT_SM_8BIT_REF 0x00 // 9.2.3.24
#define TP_UDH_IE_CONCAT_SM_16BIT_REF 0x08		   // 9.2.3.24.8
#define TP_UDH_IE_NATIONAL_LANG_SINGLE_SHIFT 0x24  // 9.2.3.24.15
#define TP_UDH_IE_NATIONAL_LANG_LOCKING_SHIFT 0x25 // 9.2.3.24.16
struct ie_concat_sm_8bit_ref
{
	unsigned char ref; //Concatenated short message reference number
	unsigned char
			max_num_sm; //Maximum number of short messages in the concatenated short message.
	unsigned char seq; //Sequence number of the current short message
};

// Information element in User Data Header
typedef struct _tp_udh_inf_element tp_udh_inf_element_t;
struct _tp_udh_inf_element
{
	unsigned char identifier;
	union
	{
		str data;
		struct ie_concat_sm_8bit_ref concat_sm_8bit_ref;
	};

	tp_udh_inf_element_t *next;
};

// TS 23.040, Sec. 9.2.3.24
typedef struct _tp_user_data
{
	tp_udh_inf_element_t *header;
	str sm;
} tp_user_data_t;

// PDU (GSM 03.40) of the SMS
typedef struct _sms_pdu
{
	pdu_message_type_t msg_type;
	unsigned char reference;
	unsigned char flags;
	unsigned char pid;
	unsigned char coding;
	unsigned char validity;
	str originating_address;
	str destination;
	tp_user_data_t payload;
	unsigned char originating_address_flags;
	unsigned char destination_flags;
	struct tm time; // Either SCTS (DELIVER) or VP (SUBMIT)
	unsigned char udl;	  // TP-User-Data-Length as on the wire
	str ud;				  // TP-User-Data as on the wire, header included
	time_t scts;		  // TP-SCTS (DELIVER, STATUS-REPORT), 0: now
	time_t discharge;	  // TP-DT (STATUS-REPORT), 0: now
	unsigned char status; // TP-ST (STATUS-REPORT)
	// National language identifiers (3GPP TS 23.038 6.2.1.2.4), 0: none
	unsigned char lang_single;	// single shift table of the text
	unsigned char lang_locking; // locking shift table of the text
	// Concatenated short message (3GPP TS 23.040 9.2.3.24.1, 9.2.3.24.8)
	unsigned char mp_present; // received: the header has the element
	unsigned short mp_ref;	  // reference number, above 255: 16 bit element
	unsigned char mp_max;	  // number of parts
	unsigned char mp_seq;	  // number of this part
	str udh; // received: the header elements; sending: further elements
	unsigned char more_messages; // sending: TP-MMS says more are waiting
	unsigned char
			auto_alphabet; // sending: UCS2 when 7 bit cannot hold the text
	int part; // sending: the part of a long text that $smsbody builds
	unsigned char command_type;	  // TP-CT (COMMAND)
	unsigned char message_number; // TP-MN (COMMAND)
	unsigned char fcs; // TP-FCS of the report in an RP-ERROR, 0: none
} sms_pdu_t;

// RP-Data of the message
typedef struct _sms_rp_data
{
	rp_message_type_t msg_type;
	unsigned char reference;
	unsigned char cause; // RP-Cause value (RP-ERROR)
	str originator;
	str destination;
	unsigned char pdu_len;
	sms_pdu_t pdu;
	unsigned char originator_flags;
	unsigned char destination_flags;
} sms_rp_data_t;

// Pointer to current parsed rp_data/tpdu
static sms_rp_data_t *_smsops_rp_data = NULL;
// Pointer to rp_data/tpdu used for sending
static sms_rp_data_t *_smsops_rp_send_data = NULL;

// ID of current message
static unsigned int current_msg_id = 0;

/*******************************************************************
 * Helper Functions
 *******************************************************************/

// Frees internal pointers within the SMS-PDU-Type:
void freeRP_DATA(sms_rp_data_t *rpdata)
{
	if(rpdata) {
		if(rpdata->originator.s)
			pkg_free(rpdata->originator.s);
		if(rpdata->destination.s)
			pkg_free(rpdata->destination.s);
		if(rpdata->pdu.originating_address.s)
			pkg_free(rpdata->pdu.originating_address.s);
		if(rpdata->pdu.destination.s)
			pkg_free(rpdata->pdu.destination.s);
		while(rpdata->pdu.payload.header) {
			tp_udh_inf_element_t *next = rpdata->pdu.payload.header->next;
			if(rpdata->pdu.payload.header->identifier
					!= TP_UDH_IE_CONCAT_SM_8BIT_REF) {
				if(rpdata->pdu.payload.header->data.s)
					pkg_free(rpdata->pdu.payload.header->data.s);
			}
			pkg_free(rpdata->pdu.payload.header);
			rpdata->pdu.payload.header = next;
		}
		if(rpdata->pdu.payload.sm.s)
			pkg_free(rpdata->pdu.payload.sm.s);
		if(rpdata->pdu.ud.s)
			pkg_free(rpdata->pdu.ud.s);
		if(rpdata->pdu.udh.s)
			pkg_free(rpdata->pdu.udh.s);
	}
}

#define BITMASK_7BITS 0x7F
#define BITMASK_8BITS 0xFF
#define BITMASK_HIGH_4BITS 0xF0
#define BITMASK_LOW_4BITS 0x0F
// Type-of-number "alphanumeric" in an address (3GPP TS 23.040 9.1.2.5)
#define SMS_TON_MASK 0x70
#define SMS_TON_ALPHANUMERIC 0x50
#define BITMASK_TP_UDHI 0x40
#define BITMASK_TP_VPF 0x18
#define BITMASK_TP_VPF_RELATIVE 0x10
#define BITMASK_TP_VPF_ENHANCED 0x08
#define BITMASK_TP_VPF_ABSOLUTE 0x18

// Semi-octet digits of an address (3GPP TS 23.040 9.1.2.3)
static const char sms_address_digits[] = "0123456789*#abc";

// Encode a digit based phone number for SMS based format.
static int EncodePhoneNumber(str phone, char *output_buffer, int buffer_size)
{
	int output_buffer_length = 0;
	// Check if the output buffer is big enough.
	if((phone.len + 1) / 2 > buffer_size)
		return -1;

	int i = 0, digit;
	for(; i < phone.len; ++i) {
		for(digit = 0; digit < 15; digit++) {
			if(sms_address_digits[digit] == phone.s[i])
				break;
		}
		if(digit == 15)
			return -1;
		if(i % 2 == 0) {
			output_buffer[output_buffer_length++] = BITMASK_HIGH_4BITS | digit;
		} else {
			output_buffer[output_buffer_length - 1] =
					(output_buffer[output_buffer_length - 1]
							& BITMASK_LOW_4BITS)
					| (digit << 4);
		}
	}

	return output_buffer_length;
}

// Decode a digit based phone number for SMS based format. It ends at the
// filler (1111) of an odd number of digits.
static int DecodePhoneNumber(char *buffer, int len, str phone)
{
	int i = 0, digit;
	for(; i < len; ++i) {
		if(i % 2 == 0)
			digit = buffer[i / 2] & BITMASK_LOW_4BITS;
		else
			digit = (buffer[i / 2] & BITMASK_HIGH_4BITS) >> 4;
		if(digit == 15)
			break;
		phone.s[i] = sms_address_digits[digit];
	}
	return i;
}

// Generate a 7 Byte Long Time for the given time (0: now)
static void EncodeTimeAt(char *buffer, time_t ts)
{
	struct tm now;
	int i = 0;

	if(ts == 0)
		time(&ts);
	/* Get GMT time */
	gmtime_r(&ts, &now);

	i = now.tm_year % 100;
	buffer[0] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	i = now.tm_mon + 1;
	buffer[1] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	i = now.tm_mday;
	buffer[2] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	i = now.tm_hour;
	buffer[3] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	i = now.tm_min;
	buffer[4] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	i = now.tm_sec;
	buffer[5] = (unsigned char)((((i % 10) << 4) | (i / 10)) & 0xff);
	buffer[6] = 0; // Timezone, we use no time offset.
}

// Generate a 7 Byte Long Time for now
static void EncodeTime(char *buffer)
{
	EncodeTimeAt(buffer, 0);
}

// Decode a 7 Byte Long Time (TS 23.040 9.2.3.11) to seconds since the epoch
static time_t DecodeTimestamp(const char *buffer)
{
	static const int days_before[12] = {
			0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const unsigned char *b = (const unsigned char *)buffer;
	int v[6], i, quarters;
	long days;

	for(i = 0; i < 6; i++)
		v[i] = (b[i] & 0x0F) * 10 + (b[i] >> 4);
	if(v[1] < 1 || v[1] > 12)
		return 0;
	// days since 1970-01-01 for a date in 2000..2099
	days = 10957 + v[0] * 365L + (v[0] + 3) / 4 + days_before[v[1] - 1]
		   + (v[2] - 1);
	if(v[0] % 4 == 0 && v[1] > 2)
		days++;
	// time zone: quarters of an hour, bit 3 of the first semi-octet is the sign
	quarters = (b[6] & 0x07) * 10 + (b[6] >> 4);
	if(b[6] & 0x08)
		quarters = -quarters;
	return (time_t)(days * 86400L + v[3] * 3600L + v[4] * 60L + v[5]
					- quarters * 900L);
}

static void DecodeTime(char *buffer, struct tm *decoded_time)
{
	time_t ts;

	time(&ts);
	/* Get GMT time */
	gmtime_r(&ts, decoded_time);

	decoded_time->tm_year =
			100 + ((buffer[0] & 0x0F) * 10) + ((buffer[0] >> 4) & 0x0F);
	decoded_time->tm_mon =
			((buffer[1] & 0x0F) * 10) + ((buffer[1] >> 4) & 0x0F) - 1;
	decoded_time->tm_mday =
			((buffer[2] & 0x0F) * 10) + ((buffer[2] >> 4) & 0x0F);
	decoded_time->tm_hour =
			((buffer[3] & 0x0F) * 10) + ((buffer[3] >> 4) & 0x0F);
	decoded_time->tm_min =
			((buffer[4] & 0x0F) * 10) + ((buffer[4] >> 4) & 0x0F);
	decoded_time->tm_sec =
			((buffer[5] & 0x0F) * 10) + ((buffer[5] >> 4) & 0x0F);
}

// Fail the decoding unless n more octets are left in the body at offset p
#define SMS_BODY_CHECK(n)                                                \
	do {                                                                 \
		if((n) < 0 || (n) > body.len - p) {                              \
			LM_ERR("SMS body too short: %d octets needed at offset %d, " \
				   "body length %d\n",                                   \
					(int)(n), p, body.len);                              \
			return -1;                                                   \
		}                                                                \
	} while(0)

// Decode SMS-Body into the given structure:
// Decodes a TP address field at offset *pp (3GPP TS 23.040 9.1.2.5): the
// number of useful semi-octets, the type octet, the value. An alphanumeric
// address comes out as UTF-8 text, any other as its digits.
static int DecodeTPAddress(str body, int *pp, unsigned char *flags, str *out)
{
	int p = *pp;
	int len, octets, n;

	SMS_BODY_CHECK(2);
	len = (unsigned char)body.s[p++];
	if(len > 20) {
		LM_ERR("address of %d semi-octets is too long\n", len);
		return -1;
	}
	*flags = (unsigned char)body.s[p++];
	octets = (len + 1) / 2;
	SMS_BODY_CHECK(octets);
	if(len > 0) {
		if((*flags & SMS_TON_MASK) == SMS_TON_ALPHANUMERIC) {
			unsigned char septets[12];
			n = sms_unpack7((unsigned char *)&body.s[p], octets, 0, len * 4 / 7,
					septets);
			out->s = pkg_malloc(3 * n + 1);
			if(out->s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			out->len = sms_gsm7_to_utf8(septets, n, out->s, 3 * n + 1);
			if(out->len < 0)
				out->len = 0;
		} else {
			out->s = pkg_malloc(len);
			if(out->s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			out->len = DecodePhoneNumber(&body.s[p], len, *out);
		}
	}
	*pp = p + octets;
	return 0;
}

int decode_3gpp_sms(struct sip_msg *msg)
{
	str body;
	int len, blen, j, p = 0;
	int alphabet = SMS_ALPHABET_GSM7;
	// Parse only the body again, if the message differs from the last call:
	if(msg->id != current_msg_id) {
		// Extract Message-body and length: taken from RTPEngine's code
		body.s = get_body(msg);
		if(body.s == 0) {
			LM_ERR("failed to get the message body\n");
			return -1;
		}

		/*
		 * Better use the content-len value - no need of any explicit
		 * parsing as get_body() parsed all headers and Content-Length
		 * body header is automatically parsed when found.
		 */
		if(msg->content_length == 0) {
			LM_ERR("failed to get the content length in message\n");
			return -1;
		}

		body.len = get_content_length(msg);
		if(body.len == 0) {
			LM_ERR("message body has length zero\n");
			return -1;
		}

		if(body.len + body.s > msg->buf + msg->len) {
			LM_ERR("content-length exceeds packet-length by %d\n",
					(int)((body.len + body.s) - (msg->buf + msg->len)));
			return -1;
		}

		// Get structure for RP-DATA:
		if(_smsops_rp_data) {
			freeRP_DATA(_smsops_rp_data);
		} else {
			_smsops_rp_data =
					(sms_rp_data_t *)pkg_malloc(sizeof(struct _sms_rp_data));
		}
		if(!_smsops_rp_data) {
			LM_ERR("Error allocating %lu bytes!\n",
					(unsigned long)sizeof(struct _sms_rp_data));
			return -1;
		}

		// Initialize structure:
		memset(_smsops_rp_data, 0, sizeof(struct _sms_rp_data));

		////////////////////////////////////////////////
		// RP-Data
		////////////////////////////////////////////////
		SMS_BODY_CHECK(2);
		_smsops_rp_data->msg_type = (unsigned char)body.s[p++];
		_smsops_rp_data->reference = (unsigned char)body.s[p++];
		if((_smsops_rp_data->msg_type == RP_DATA_MS_TO_NETWORK)
				|| (_smsops_rp_data->msg_type == RP_DATA_NETWORK_TO_MS)) {
			SMS_BODY_CHECK(1);
			len = (unsigned char)body.s[p++];
			if(len > 0) {
				SMS_BODY_CHECK(len);
				// Type of number and numbering plan
				_smsops_rp_data->originator_flags = (unsigned char)body.s[p++];
				len--; // Deduct the type of number from the len
				_smsops_rp_data->originator.s = pkg_malloc(len * 2);
				_smsops_rp_data->originator.len = DecodePhoneNumber(
						&body.s[p], len * 2, _smsops_rp_data->originator);
				p += len;
			}
			SMS_BODY_CHECK(1);
			len = (unsigned char)body.s[p++];
			if(len > 0) {
				SMS_BODY_CHECK(len);
				// Type of number and numbering plan
				_smsops_rp_data->destination_flags = (unsigned char)body.s[p++];
				len--; // Deduct the type of number from the len
				_smsops_rp_data->destination.s = pkg_malloc(len * 2);
				_smsops_rp_data->destination.len = DecodePhoneNumber(
						&body.s[p], len * 2, _smsops_rp_data->destination);
				p += len;
			}

			////////////////////////////////////////////////
			// TPDU
			////////////////////////////////////////////////
			SMS_BODY_CHECK(1);
			_smsops_rp_data->pdu_len = body.s[p++];
			if(_smsops_rp_data->pdu_len > 0) {
				SMS_BODY_CHECK(1);
				_smsops_rp_data->pdu.flags = (unsigned char)body.s[p++];
				_smsops_rp_data->pdu.msg_type =
						(unsigned char)_smsops_rp_data->pdu.flags & 0x03;

				// 3GPP TS 23.040 9.2.2.3 SMS-STATUS-REPORT
				if(_smsops_rp_data->msg_type == RP_DATA_NETWORK_TO_MS
						&& _smsops_rp_data->pdu.msg_type == STATUS_REPORT) {
					SMS_BODY_CHECK(1);
					_smsops_rp_data->pdu.reference = (unsigned char)body.s[p++];
					// TP-RA
					if(DecodeTPAddress(body, &p,
							   &_smsops_rp_data->pdu.destination_flags,
							   &_smsops_rp_data->pdu.destination)
							< 0)
						return -1;
					// TP-SCTS, TP-DT, TP-ST
					SMS_BODY_CHECK(7 + 7 + 1);
					_smsops_rp_data->pdu.scts = DecodeTimestamp(&body.s[p]);
					p += 7;
					_smsops_rp_data->pdu.discharge =
							DecodeTimestamp(&body.s[p]);
					p += 7;
					_smsops_rp_data->pdu.status = (unsigned char)body.s[p++];
					return 1;
				}

				// 3GPP TS 23.040 9.2.2.4 SMS-COMMAND
				if(_smsops_rp_data->msg_type == RP_DATA_MS_TO_NETWORK
						&& _smsops_rp_data->pdu.msg_type == COMMAND) {
					// TP-MR, TP-PID, TP-CT, TP-MN
					SMS_BODY_CHECK(4);
					_smsops_rp_data->pdu.reference = (unsigned char)body.s[p++];
					_smsops_rp_data->pdu.pid = (unsigned char)body.s[p++];
					_smsops_rp_data->pdu.command_type =
							(unsigned char)body.s[p++];
					_smsops_rp_data->pdu.message_number =
							(unsigned char)body.s[p++];
					// TP-DA
					if(DecodeTPAddress(body, &p,
							   &_smsops_rp_data->pdu.destination_flags,
							   &_smsops_rp_data->pdu.destination)
							< 0)
						return -1;
					// TP-CDL, TP-CD: kept as user data
					SMS_BODY_CHECK(1);
					len = (unsigned char)body.s[p++];
					_smsops_rp_data->pdu.udl = (unsigned char)len;
					if(len > 0) {
						SMS_BODY_CHECK(len);
						_smsops_rp_data->pdu.ud.s = pkg_malloc(len);
						if(_smsops_rp_data->pdu.ud.s == NULL) {
							LM_ERR("no more pkg\n");
							return -1;
						}
						memcpy(_smsops_rp_data->pdu.ud.s, &body.s[p], len);
						_smsops_rp_data->pdu.ud.len = len;
					}
					return 1;
				}

				if(_smsops_rp_data->pdu.msg_type == SUBMIT) {
					SMS_BODY_CHECK(1);
					_smsops_rp_data->pdu.reference = (unsigned char)body.s[p++];
					// TP-DA
					if(DecodeTPAddress(body, &p,
							   &_smsops_rp_data->pdu.destination_flags,
							   &_smsops_rp_data->pdu.destination)
							< 0)
						return -1;
				} else if(_smsops_rp_data->pdu.msg_type == DELIVER) {
					// TP-OA
					if(DecodeTPAddress(body, &p,
							   &_smsops_rp_data->pdu.originating_address_flags,
							   &_smsops_rp_data->pdu.originating_address)
							< 0)
						return -1;
				}

				SMS_BODY_CHECK(1);
				_smsops_rp_data->pdu.pid = (unsigned char)body.s[p++];

				if(_smsops_rp_data->pdu.msg_type == SUBMIT
						|| _smsops_rp_data->pdu.msg_type == DELIVER) {
					SMS_BODY_CHECK(1);
					_smsops_rp_data->pdu.coding = (unsigned char)body.s[p++];
				}

				// 3GPP TS 03.40 9.2.2.2 SMS SUBMIT type
				// https://en.wikipedia.org/wiki/GSM_03.40
				if(_smsops_rp_data->pdu.msg_type == SUBMIT) {
					// 3GPP TS 03.40 9.2.3.3 TP Validity Period Format (TP VPF)
					switch(_smsops_rp_data->pdu.flags & BITMASK_TP_VPF) {
						case BITMASK_TP_VPF_RELATIVE: // 3GPP TS 03.40 9.2.3.12.1 TP-VP (Relative format)
							SMS_BODY_CHECK(1);
							_smsops_rp_data->pdu.validity =
									(unsigned char)body.s[p++];
							break;
						case BITMASK_TP_VPF_ABSOLUTE: // 3GPP TS 03.40 9.2.3.12.2 TP-VP (Absolute format)
							SMS_BODY_CHECK(7);
							DecodeTime(&body.s[p], &_smsops_rp_data->pdu.time);
							p += 7;
							break;
						case BITMASK_TP_VPF_ENHANCED: // 3GPP TS 03.40 9.2.3.12.3 TP-VP (Enhanced format)
							SMS_BODY_CHECK(7);
							p += 7;
							LM_WARN("3GPP TS 03.40 9.2.3.12.3 TP-VP (Enhanced "
									"format) is not supported\n");
							break;
						default:
							break;
					}
				} else if(_smsops_rp_data->pdu.msg_type == DELIVER) {
					// TP-SCTS
					SMS_BODY_CHECK(7);
					DecodeTime(&body.s[p], &_smsops_rp_data->pdu.time);
					_smsops_rp_data->pdu.scts = DecodeTimestamp(&body.s[p]);
					p += 7;
				}

				if(_smsops_rp_data->pdu.msg_type == SUBMIT
						|| _smsops_rp_data->pdu.msg_type == DELIVER) {
					//TP-User-Data-Length and TP-User-Data
					SMS_BODY_CHECK(1);
					len = (unsigned char)body.s[p++];
					int fill_bits = 0;
					// 3GPP TS 23.038 4: the alphabet comes from TP-DCS
					alphabet = sms_dcs_alphabet(_smsops_rp_data->pdu.coding);
					_smsops_rp_data->pdu.udl = (unsigned char)len;
					if(len > 0) {
						// Keep the user data as received, header included
						blen = (alphabet == SMS_ALPHABET_GSM7)
									   ? (len * 7 + 7) / 8
									   : len;
						SMS_BODY_CHECK(blen);
						_smsops_rp_data->pdu.ud.s = pkg_malloc(blen);
						if(_smsops_rp_data->pdu.ud.s == NULL) {
							LM_ERR("no more pkg\n");
							return -1;
						}
						memcpy(_smsops_rp_data->pdu.ud.s, &body.s[p], blen);
						_smsops_rp_data->pdu.ud.len = blen;
						if((unsigned char)_smsops_rp_data->pdu.flags
								& BITMASK_TP_UDHI) { //TP-UDHI
							SMS_BODY_CHECK(1);
							int udh_len = (unsigned char)body.s[p++];
							int udh_read = 0;

							if(alphabet == SMS_ALPHABET_GSM7) {
								//calcucate padding size for 7bit coding
								//udh_len + 1, because the length field itself should be included
								fill_bits = (7 - (udh_len + 1) % 7)
											% 7; //padding size is in bits!
							}

							// Check for malicious length, which might cause buffer overflow
							if(udh_len > body.len - p) {
								LM_ERR("TP-User-Data-Length is bigger than the "
									   "remaining message buffer!\n");
								return -1;
							}
							// Keep the header elements as received
							if(udh_len > 0) {
								_smsops_rp_data->pdu.udh.s =
										pkg_malloc(udh_len);
								if(_smsops_rp_data->pdu.udh.s == NULL) {
									LM_ERR("no more pkg\n");
									return -1;
								}
								memcpy(_smsops_rp_data->pdu.udh.s, &body.s[p],
										udh_len);
								_smsops_rp_data->pdu.udh.len = udh_len;
							}

							//User-Data-Header
							tp_udh_inf_element_t *prev_ie = NULL;
							// IE 'Concatenated short messages, 8-bit reference number' should not be repeated
							int contains_8bit_refnum = 0;
							while(udh_read < udh_len) {
								// IE identifier and IE length
								if(udh_read + 2 > udh_len) {
									LM_ERR("Truncated IE in "
										   "User-Data-Header\n");
									return -1;
								}
								tp_udh_inf_element_t *ie = pkg_malloc(
										sizeof(tp_udh_inf_element_t));
								if(ie == NULL) {
									LM_ERR("no more pkg\n");
									return -1;
								}
								memset(ie, 0, sizeof(tp_udh_inf_element_t));

								ie->identifier = (unsigned char)body.s[p++];
								ie->data.len = (unsigned char)body.s[p++];

								// Check for malicious length, which might cause buffer overflow
								if(udh_read + ie->data.len
												+ 2 /* two octets are read so far */
										> udh_len) {
									LM_ERR("IE Length for IE id %d is bigger "
										   "than the remaining User-Data "
										   "element!\n",
											ie->identifier);
									pkg_free(ie);
									return -1;
								}

								if(ie->identifier
										== TP_UDH_IE_CONCAT_SM_8BIT_REF) {
									if(contains_8bit_refnum) {
										pkg_free(ie);
										LM_ERR("IE Concatenated Short Message "
											   "8bit Reference occurred more "
											   "than once in UDH\n");
										return -1;
									}

									if(ie->data.len != 3) {
										LM_ERR("IE Concatenated Short Message "
											   "8bit Reference has length %d "
											   "instead of 3\n",
												ie->data.len);
										pkg_free(ie);
										return -1;
									}
									ie->concat_sm_8bit_ref.ref = body.s[p++];
									ie->concat_sm_8bit_ref.max_num_sm =
											body.s[p++];
									ie->concat_sm_8bit_ref.seq = body.s[p++];

									contains_8bit_refnum = 1;
								} else { /* Unsupported IE, save it as binary */
									ie->data.s = pkg_malloc(ie->data.len);
									if(ie->data.s == NULL) {
										pkg_free(ie);
										LM_ERR("no more pkg\n");
										return -1;
									}
									memset(ie->data.s, 0, ie->data.len);
									memcpy(ie->data.s, &body.s[p],
											ie->data.len);
									p += ie->data.len;
								}

								if(prev_ie == NULL) {
									_smsops_rp_data->pdu.payload.header = ie;
								} else {
									prev_ie->next = ie;
								}

								prev_ie = ie;
								udh_read += (1 /* IE ID */ + 1 /* IE Len */
											 + ie->data.len /* IE data */);
							}

							// TS 23.040, Sec. 9.2.3.16
							// Coding: 7 Bit
							if(alphabet == SMS_ALPHABET_GSM7) {
								int udh_bit_len =
										(1 + udh_len)
										* 8; // add 1 octet for the udh length
								if(udh_bit_len % 7)
									udh_bit_len += (7 - (udh_bit_len % 7));
								len -= (udh_bit_len / 7);
							} else {
								len -= (1
										+ udh_len); // add 1 octet for the udh length
							}
						}

						// 3GPP TS 23.038 6.2.1.2.5: national language shift
						// tables named in the header; an element with a
						// reserved or unknown identifier is ignored
						{
							tp_udh_inf_element_t *lang_ie =
									_smsops_rp_data->pdu.payload.header;
							for(; lang_ie; lang_ie = lang_ie->next) {
								unsigned char id;
								// Concatenation, 8 bit or 16 bit reference
								if(lang_ie->identifier
										== TP_UDH_IE_CONCAT_SM_8BIT_REF) {
									_smsops_rp_data->pdu.mp_present = 1;
									_smsops_rp_data->pdu.mp_ref =
											lang_ie->concat_sm_8bit_ref.ref;
									_smsops_rp_data->pdu.mp_max =
											lang_ie->concat_sm_8bit_ref
													.max_num_sm;
									_smsops_rp_data->pdu.mp_seq =
											lang_ie->concat_sm_8bit_ref.seq;
									continue;
								}
								if(lang_ie->identifier
												== TP_UDH_IE_CONCAT_SM_16BIT_REF
										&& lang_ie->data.len == 4
										&& lang_ie->data.s != NULL) {
									unsigned char *v =
											(unsigned char *)lang_ie->data.s;
									_smsops_rp_data->pdu.mp_present = 1;
									_smsops_rp_data->pdu.mp_ref =
											(v[0] << 8) | v[1];
									_smsops_rp_data->pdu.mp_max = v[2];
									_smsops_rp_data->pdu.mp_seq = v[3];
									continue;
								}
								if(lang_ie->data.len != 1
										|| lang_ie->data.s == NULL)
									continue;
								id = (unsigned char)lang_ie->data.s[0];
								if(lang_ie->identifier
												== TP_UDH_IE_NATIONAL_LANG_SINGLE_SHIFT
										&& sms_lang_single_table(id))
									_smsops_rp_data->pdu.lang_single = id;
								else if(lang_ie->identifier
												== TP_UDH_IE_NATIONAL_LANG_LOCKING_SHIFT
										&& id >= 1 && id <= SMS_LANG_MAX)
									_smsops_rp_data->pdu.lang_locking = id;
							}
						}

						// Check for malicious length
						if(len <= 0) {
							LM_ERR("Length of TP-User-Data payload is less "
								   "than or equal to zero!\n");
							return -1;
						}

						// Check for maximum TP-User-Data payload length since SMS concatenation is not supported
						if((alphabet == SMS_ALPHABET_GSM7 && len > 160)
								|| (alphabet != SMS_ALPHABET_GSM7
										&& len > 140)) {
							LM_ERR("Length of TP-User-Data payload exceeds "
								   "maximum length!\n");
							return -1;
						}

						// Octets of TP-User-Data left after the header
						if(alphabet == SMS_ALPHABET_GSM7) {
							SMS_BODY_CHECK((fill_bits + len * 7 + 7) / 8);
						} else {
							SMS_BODY_CHECK(len);
						}

						blen = 4 + len * 4;
						_smsops_rp_data->pdu.payload.sm.s = pkg_malloc(blen);
						if(_smsops_rp_data->pdu.payload.sm.s == NULL) {
							LM_ERR("no more pkg\n");
							return -1;
						}
						memset(_smsops_rp_data->pdu.payload.sm.s, 0, blen);
						if(alphabet == SMS_ALPHABET_GSM7) {
							// GSM 7 bit default alphabet to UTF-8
							unsigned char septets[160];
							j = sms_unpack7((unsigned char *)&body.s[p],
									body.len - p, fill_bits, len, septets);
							j = sms_gsm7_to_utf8_lang(septets, j,
									_smsops_rp_data->pdu.lang_locking,
									_smsops_rp_data->pdu.lang_single,
									_smsops_rp_data->pdu.payload.sm.s, blen);
						} else if(alphabet == SMS_ALPHABET_UCS2) {
							// UCS2 (UTF-16) to UTF-8
							j = sms_ucs2_to_utf8((unsigned char *)&body.s[p],
									len, _smsops_rp_data->pdu.payload.sm.s,
									blen);
						} else {
							// 8 bit data: as received
							memcpy(_smsops_rp_data->pdu.payload.sm.s,
									&body.s[p], len);
							j = len;
						}
						_smsops_rp_data->pdu.payload.sm.len = j < 0 ? 0 : j;
					}
				}
			}
		} else if(_smsops_rp_data->msg_type == RP_ERROR_MS_TO_NETWORK
				  || _smsops_rp_data->msg_type == RP_ERROR_NETWORK_TO_MS) {
			// 3GPP TS 24.011 8.2.5.4 RP-Cause: length, cause value, diagnostic
			SMS_BODY_CHECK(1);
			len = (unsigned char)body.s[p++];
			if(len > 0) {
				SMS_BODY_CHECK(len);
				_smsops_rp_data->cause = (unsigned char)body.s[p] & 0x7F;
				p += len;
			}
			// RP-User Data (IEI 0x41) with an SMS-DELIVER-REPORT or
			// SMS-SUBMIT-REPORT for RP-ERROR: its second octet is TP-FCS
			// (3GPP TS 23.040 9.2.2.1a, 9.2.2.2a)
			if(body.len - p >= 4 && (unsigned char)body.s[p] == 0x41
					&& (unsigned char)body.s[p + 1] >= 2)
				_smsops_rp_data->pdu.fcs = (unsigned char)body.s[p + 3];
		}
	}

	return 1;
}

#undef SMS_BODY_CHECK

int dumpRPData(sms_rp_data_t *rpdata, int level)
{
	if(rpdata) {
		LOG(level, "SMS-Message\n");
		LOG(level, "------------------------\n");
		LOG(level, "RP-Data\n");
		LOG(level, "  Type:                       %x\n", rpdata->msg_type);
		LOG(level, "  Reference:                  %x (%i)\n", rpdata->reference,
				rpdata->reference);
		LOG(level, "  Originator flags:           %x (%i)\n",
				rpdata->originator_flags, rpdata->originator_flags);
		LOG(level, "  Originator:                 %.*s (%i)\n",
				rpdata->originator.len, rpdata->originator.s,
				rpdata->originator.len);
		LOG(level, "  Destination flags:          %x (%i)\n",
				rpdata->destination_flags, rpdata->destination_flags);
		LOG(level, "  Destination:                %.*s (%i)\n",
				rpdata->destination.len, rpdata->destination.s,
				rpdata->destination.len);
		LOG(level, "T-PDU\n");
		LOG(level, "  Type:                       %x\n", rpdata->pdu.msg_type);
		LOG(level, "  Flags:                      %x (%i)\n", rpdata->pdu.flags,
				rpdata->pdu.flags);
		LOG(level, "  Reference:                  %x (%i)\n",
				rpdata->pdu.reference, rpdata->pdu.reference);

		LOG(level, "  Originating-Address flags:  %x (%i)\n",
				rpdata->pdu.originating_address_flags,
				rpdata->pdu.originating_address_flags);
		LOG(level, "  Originating-Address:        %.*s (%i)\n",
				rpdata->pdu.originating_address.len,
				rpdata->pdu.originating_address.s,
				rpdata->pdu.originating_address.len);
		LOG(level, "  Destination flags:          %x (%i)\n",
				rpdata->pdu.destination_flags, rpdata->pdu.destination_flags);
		LOG(level, "  Destination:                %.*s (%i)\n",
				rpdata->pdu.destination.len, rpdata->pdu.destination.s,
				rpdata->pdu.destination.len);

		LOG(level, "  Protocol:                   %x (%i)\n", rpdata->pdu.pid,
				rpdata->pdu.pid);
		LOG(level, "  Coding:                     %x (%i)\n",
				rpdata->pdu.coding, rpdata->pdu.coding);
		LOG(level, "  Validity:                   %x (%i)\n",
				rpdata->pdu.validity, rpdata->pdu.validity);

		LOG(level, "  Payload:                    %.*s (%i)\n",
				rpdata->pdu.payload.sm.len, rpdata->pdu.payload.sm.s,
				rpdata->pdu.payload.sm.len);
	}
	return 1;
}

/*******************************************************************
 * Implementation
 *******************************************************************/

/*
 * Creates the body for SMS-ACK from the current message
 */
int pv_sms_ack(struct sip_msg *msg, pv_param_t *param, pv_value_t *res)
{
	static char ack_buffer[13];
	str rp_data_ack = {ack_buffer, 0};

	// Decode the 3GPP-SMS:
	if(decode_3gpp_sms(msg) != 1) {
		LM_ERR("Error getting/decoding RP-Data from request!\n");
		return -1;
	}

	// RP-Type (1) + RP-Ref (1) + RP-User-Data (Element-ID (1) + Length (9 => Msg-Type (1) + Parameter (1) + Service-Centre-Time (7)) = 13;
	rp_data_ack.len = 13;

	// Encode the data (RP-Data)
	// Always ACK NETWORK to MS
	rp_data_ack.s[0] = RP_ACK_NETWORK_TO_MS;
	// Take the reference from request:
	rp_data_ack.s[1] = _smsops_rp_data->reference;
	// RP-Data-Element-ID
	rp_data_ack.s[2] = 0x41;
	// Length
	rp_data_ack.s[3] = 9;
	// PDU
	// SMS-SUBMIT-Report
	rp_data_ack.s[4] = SUBMIT;
	// Parameters (none)
	rp_data_ack.s[5] = 0x0;

	EncodeTime(&rp_data_ack.s[6]);

	return pv_get_strval(msg, param, res, &rp_data_ack);
}


#define SMS_BODY_SIZE 512
// Octets of user data in a short message, and of the header elements next
// to the length octet of the header (3GPP TS 23.040 9.2.3.24)
#define SMS_UD_MAX 140
#define SMS_UDH_MAX (SMS_UD_MAX - 1)
#define SMS_MAX_ADDRESS_DIGITS 20

// What $smsbody sends as user data when the text is given as $tpdu(payload)
typedef struct sms_send_text
{
	int alphabet;	   // SMS_ALPHABET_*
	unsigned char dcs; // TP-DCS, changed when the alphabet was chosen here
	int lang_locking;  // national language tables in use
	int lang_single;
	unsigned char *units; // septets (7 bit) or octets
	int own;			  // units is pkg memory
	int count;			  // number of units
	int parts;			  // short messages the text needs
	int concat;			  // a concatenation element is written
	int manual;			  // ... with the values the script gave
	int udh_len;		  // octets of the header with its length octet, 0: none
	int start;			  // the units of the part to build
	int len;
} sms_send_text_t;

static void sms_send_text_free(sms_send_text_t *t)
{
	if(t->own && t->units)
		pkg_free(t->units);
	t->units = NULL;
}

// Header elements: identifier, length, data; repeated
static int sms_udh_valid(str *udh)
{
	int i = 0;

	while(i < udh->len) {
		if(i + 2 > udh->len)
			return 0;
		i += 2 + (unsigned char)udh->s[i + 1];
	}
	return i == udh->len;
}

// Units of text a short message holds next to a header of udh_len octets
// (3GPP TS 23.040 9.2.3.24: 140 octets, 7 bit text on a septet boundary)
static int sms_part_capacity(int alphabet, int udh_len)
{
	int octets = SMS_UD_MAX - udh_len;

	if(octets <= 0)
		return 0;
	if(alphabet == SMS_ALPHABET_GSM7)
		return octets * 8 / 7;
	if(alphabet == SMS_ALPHABET_UCS2)
		return octets & ~1;
	return octets;
}

// End of the part that starts at pos and holds up to cap units. An escape
// and its character, and the two halves of a surrogate pair, stay together.
static int sms_part_end(sms_send_text_t *t, int pos, int cap)
{
	int i = pos, step;

	while(i < t->count) {
		if(t->alphabet == SMS_ALPHABET_GSM7)
			step = (t->units[i] == 0x1B && i + 1 < t->count) ? 2 : 1;
		else if(t->alphabet == SMS_ALPHABET_UCS2)
			step = ((t->units[i] & 0xFC) == 0xD8 && i + 3 < t->count) ? 4 : 2;
		else
			step = 1;
		if(i + step - pos > cap)
			break;
		i += step;
	}
	return i;
}

// Converts $tpdu(payload) to the alphabet of the message and works out the
// header and the parts. sms_send_text_free() has to follow a return of 0.
static int sms_send_text_prepare(sms_rp_data_t *d, sms_send_text_t *t)
{
	str *text = &d->pdu.payload.sm;
	int fixed, cap, pos, end, r, size;

	memset(t, 0, sizeof(sms_send_text_t));
	if(d->pdu.udh.len > 0 && !sms_udh_valid(&d->pdu.udh)) {
		LM_ERR("the header elements given are not well formed\n");
		return -1;
	}
	t->dcs = d->pdu.coding;
	t->alphabet = sms_dcs_alphabet(t->dcs);

	if(t->alphabet == SMS_ALPHABET_GSM7) {
		// National language shift tables apply to 7 bit text only; a
		// language without a locking shift table uses the default alphabet
		if(sms_lang_single_table(d->pdu.lang_single))
			t->lang_single = d->pdu.lang_single;
		if(sms_lang_locking_table(d->pdu.lang_locking))
			t->lang_locking = d->pdu.lang_locking;
		size = 2 * text->len + 2;
		t->units = pkg_malloc(size);
		if(t->units == NULL) {
			LM_ERR("no more pkg\n");
			return -1;
		}
		t->own = 1;
		r = sms_utf8_to_gsm7_lang(text->s, text->len, t->lang_locking,
				t->lang_single, t->units, size);
		if(r == -2 && d->pdu.auto_alphabet) {
			// UCS2 instead, the group and message class of TP-DCS kept
			// (3GPP TS 23.038 4)
			sms_send_text_free(t);
			t->alphabet = SMS_ALPHABET_UCS2;
			t->lang_single = 0;
			t->lang_locking = 0;
			if((t->dcs & 0x80) == 0x00)
				t->dcs = (t->dcs & 0xF3) | 0x08;
			else if((t->dcs & 0xF0) == 0xF0)
				t->dcs = 0x18 | (t->dcs & 0x03);
			else if((t->dcs & 0xE0) == 0xC0)
				t->dcs = 0xE0 | (t->dcs & 0x0F);
			else
				t->dcs = 0x08;
		} else if(r < 0) {
			if(r == -2)
				LM_ERR("the text has characters the 7 bit alphabet in use "
					   "does not have (locking shift %d, single shift %d), "
					   "use UCS2 (coding 8) or $tpdu(auto_alphabet)\n",
						t->lang_locking, t->lang_single);
			else
				LM_ERR("the text is not valid UTF-8\n");
			sms_send_text_free(t);
			return -1;
		} else {
			t->count = r;
		}
	}
	if(t->alphabet == SMS_ALPHABET_UCS2) {
		size = 2 * text->len + 4;
		t->units = pkg_malloc(size);
		if(t->units == NULL) {
			LM_ERR("no more pkg\n");
			return -1;
		}
		t->own = 1;
		r = sms_utf8_to_ucs2(text->s, text->len, t->units, size);
		if(r < 0) {
			LM_ERR("the text is not valid UTF-8\n");
			sms_send_text_free(t);
			return -1;
		}
		t->count = r;
	} else if(t->alphabet == SMS_ALPHABET_8BIT) {
		t->units = (unsigned char *)text->s;
		t->count = text->len;
	}

	// Header: shift tables, further elements, concatenation
	fixed = (t->lang_single ? 3 : 0) + (t->lang_locking ? 3 : 0)
			+ d->pdu.udh.len;
	t->manual = (d->pdu.mp_max && d->pdu.mp_seq && d->pdu.part == 0);
	if(t->manual) {
		t->concat = 1;
	} else if(t->count
			  > sms_part_capacity(t->alphabet, fixed ? fixed + 1 : 0)) {
		t->concat = 1;
	}
	if(t->concat)
		fixed += (d->pdu.mp_ref > 255) ? 6 : 5;
	t->udh_len = fixed ? fixed + 1 : 0;
	// The user data of a short message, header included, has 140 octets
	// (3GPP TS 23.040 9.2.3.24). The elements given with $tpdu(udh) and
	// those written here for the shift tables and the concatenation have
	// to fit, whatever the length of the text.
	if(t->udh_len > SMS_UD_MAX) {
		LM_ERR("the header of %d octets does not fit into a short message\n",
				t->udh_len);
		sms_send_text_free(t);
		return -1;
	}
	cap = sms_part_capacity(t->alphabet, t->udh_len);

	if(t->manual || !t->concat) {
		if(t->count > cap) {
			LM_ERR("the text is too long for one short message\n");
			sms_send_text_free(t);
			return -1;
		}
		t->parts = 1;
		t->start = 0;
		t->len = t->count;
		return 0;
	}
	// Parts of a long text (3GPP TS 23.040 9.2.3.24.1)
	pos = 0;
	while(pos < t->count) {
		end = sms_part_end(t, pos, cap);
		if(end == pos || t->parts == 255) {
			LM_ERR("the text does not fit into 255 short messages\n");
			sms_send_text_free(t);
			return -1;
		}
		t->parts++;
		if(t->parts == d->pdu.part) {
			t->start = pos;
			t->len = end - pos;
		}
		pos = end;
	}
	return 0;
}

// Writes an address: the given length octet, the type octet, the digits
static int PutAddress(
		unsigned char *out, str number, unsigned char flags, int rp_layer)
{
	int i;

	if(!rp_layer && (flags & SMS_TON_MASK) == SMS_TON_ALPHANUMERIC) {
		// Text of the GSM 7 bit default alphabet; the length field counts
		// the useful semi-octets (3GPP TS 23.040 9.1.2.5)
		unsigned char septets[11];
		int n = sms_utf8_to_gsm7(number.s, number.len, septets, 11);
		if(n < 0)
			return -1;
		i = sms_pack7(septets, n, 0, &out[2], 10);
		if(i < 0)
			return -1;
		out[0] = (unsigned char)((n * 7 + 3) / 4);
		out[1] = flags;
		return 2 + i;
	}
	if(number.len > SMS_MAX_ADDRESS_DIGITS)
		return -1;
	i = EncodePhoneNumber(
			number, (char *)&out[2], (SMS_MAX_ADDRESS_DIGITS + 1) / 2);
	if(i < 0)
		return -1;
	// RP layer: octets that follow, TP layer: number of digits
	out[0] = rp_layer ? (i + 1) : number.len;
	out[1] = flags;
	return 2 + i;
}

/*
 * Creates the body from the constructed rp data: RP-DATA with SMS-DELIVER
 * or SMS-STATUS-REPORT, RP-ACK, RP-ERROR
 */
int pv_sms_body(struct sip_msg *msg, pv_param_t *param, pv_value_t *res)
{
	static char buffer[SMS_BODY_SIZE];
	static str body = {buffer, 0};
	unsigned char *b = (unsigned char *)buffer;
	sms_rp_data_t *d = _smsops_rp_send_data;
	sms_send_text_t text;
	int n = 0, i, lenpos, udlpos, fill_bits = 0, have_text = 0;

	if(d == NULL) {
		LM_ERR("no short message data was set\n");
		return -1;
	}
	dumpRPData(d, L_DBG);

	b[n++] = d->msg_type;
	b[n++] = d->reference;

	// 3GPP TS 24.011 7.3.3, 7.3.4: RP-ACK and RP-ERROR
	if(d->msg_type == RP_ACK_NETWORK_TO_MS
			|| d->msg_type == RP_ACK_MS_TO_NETWORK) {
		body.len = n;
		return pv_get_strval(msg, param, res, &body);
	}
	if(d->msg_type == RP_ERROR_NETWORK_TO_MS
			|| d->msg_type == RP_ERROR_MS_TO_NETWORK) {
		b[n++] = 1; // RP-Cause: one octet follows
		b[n++] = d->cause & 0x7F;
		if(d->pdu.fcs) {
			// RP-User Data with an SMS-SUBMIT-REPORT for RP-ERROR
			// (3GPP TS 23.040 9.2.2.2a): TP-MTI, TP-FCS, TP-PI, TP-SCTS
			b[n++] = 0x41;
			b[n++] = 10;
			b[n++] = SUBMIT;
			b[n++] = d->pdu.fcs;
			b[n++] = 0x00;
			EncodeTimeAt((char *)&b[n], d->pdu.scts);
			n += 7;
		}
		body.len = n;
		return pv_get_strval(msg, param, res, &body);
	}

	// RP-DATA: originator and destination address
	if(d->originator.len > 0) {
		i = PutAddress(&b[n], d->originator, d->originator_flags, 1);
		if(i < 0) {
			LM_ERR("invalid RP originator address\n");
			return -1;
		}
		n += i;
	} else {
		b[n++] = 0x00;
	}
	if(d->destination.len > 0) {
		i = PutAddress(&b[n], d->destination, d->destination_flags, 1);
		if(i < 0) {
			LM_ERR("invalid RP destination address\n");
			return -1;
		}
		n += i;
	} else {
		b[n++] = 0x00;
	}
	// Store the position of the length for later usage:
	lenpos = n;
	b[n++] = 0x00;

	///////////////////////////////////////////////////
	// T-PDU
	///////////////////////////////////////////////////
	if(d->pdu.msg_type == STATUS_REPORT) {
		// 3GPP TS 23.040 9.2.2.3 SMS-STATUS-REPORT, no more messages to send
		b[n] = STATUS_REPORT | (d->pdu.flags & 0xF8) | 0x4;
		if(d->pdu.more_messages)
			b[n] &= ~0x4;
		n++;
		b[n++] = d->pdu.reference;
		// TP-RA: the recipient of the message the report is about
		i = PutAddress(&b[n], d->pdu.destination, d->pdu.destination_flags, 0);
		if(i < 0) {
			LM_ERR("invalid recipient address\n");
			return -1;
		}
		n += i;
		EncodeTimeAt((char *)&b[n], d->pdu.scts);
		n += 7;
		EncodeTimeAt((char *)&b[n], d->pdu.discharge);
		n += 7;
		b[n++] = d->pdu.status;
		b[lenpos] = (unsigned char)(n - lenpos - 1);
		body.len = n;
		return pv_get_strval(msg, param, res, &body);
	}

	// 3GPP TS 23.040 9.2.2.1 SMS-DELIVER
	if(d->pdu.ud.s == NULL) {
		if(sms_send_text_prepare(d, &text) < 0)
			return -1;
		have_text = 1;
		if(text.parts > 1 && (d->pdu.part < 1 || d->pdu.part > text.parts)) {
			LM_ERR("the text needs %d short messages: set $tpdu(part) to "
				   "the part to build, 1 to $smsparts\n",
					text.parts);
			sms_send_text_free(&text);
			return -1;
		}
	}
	// 3GPP TS 23.040 9.2.3.2: bit 2 set says no more messages are waiting
	b[n] = d->pdu.msg_type | d->pdu.flags | 0x4;
	if(d->pdu.more_messages)
		b[n] &= ~0x4;
	if(have_text) {
		if(text.udh_len)
			b[n] |= BITMASK_TP_UDHI;
		else
			b[n] &= ~BITMASK_TP_UDHI;
	}
	n++;
	// Originating Address:
	i = PutAddress(&b[n], d->pdu.originating_address,
			d->pdu.originating_address_flags, 0);
	if(i < 0) {
		LM_ERR("invalid originating address\n");
		if(have_text)
			sms_send_text_free(&text);
		return -1;
	}
	n += i;
	// Protocol ID
	b[n++] = d->pdu.pid;
	// Data coding scheme (0 => default 7 Bit)
	b[n++] = have_text ? text.dcs : d->pdu.coding;
	// Service-Center-Timestamp (always 7 octets)
	EncodeTimeAt((char *)&b[n], d->pdu.scts);
	n += 7;
	udlpos = n;
	b[n++] = 0x00;

	if(!have_text) {
		// User data given as on the wire: length and octets unchanged
		if(d->pdu.ud.len > 140) {
			LM_ERR("user data of %d octets is too long\n", d->pdu.ud.len);
			return -1;
		}
		b[udlpos] = d->pdu.udl;
		memcpy(&b[n], d->pdu.ud.s, d->pdu.ud.len);
		n += d->pdu.ud.len;
	} else {
		// User data header: length octet, then the elements
		if(text.udh_len) {
			b[n++] = (unsigned char)(text.udh_len - 1);
			if(text.concat) {
				unsigned char max = text.manual ? d->pdu.mp_max : text.parts;
				unsigned char seq = text.manual ? d->pdu.mp_seq : d->pdu.part;
				if(d->pdu.mp_ref > 255) {
					// 3GPP TS 23.040 9.2.3.24.8
					b[n++] = TP_UDH_IE_CONCAT_SM_16BIT_REF;
					b[n++] = 4;
					b[n++] = (unsigned char)(d->pdu.mp_ref >> 8);
					b[n++] = (unsigned char)(d->pdu.mp_ref & 0xFF);
				} else {
					// 3GPP TS 23.040 9.2.3.24.1
					b[n++] = TP_UDH_IE_CONCAT_SM_8BIT_REF;
					b[n++] = 3;
					b[n++] = (unsigned char)d->pdu.mp_ref;
				}
				b[n++] = max;
				b[n++] = seq;
			}
			// 3GPP TS 23.040 9.2.3.24.15 and 9.2.3.24.16
			if(text.lang_single) {
				b[n++] = TP_UDH_IE_NATIONAL_LANG_SINGLE_SHIFT;
				b[n++] = 1;
				b[n++] = (unsigned char)text.lang_single;
			}
			if(text.lang_locking) {
				b[n++] = TP_UDH_IE_NATIONAL_LANG_LOCKING_SHIFT;
				b[n++] = 1;
				b[n++] = (unsigned char)text.lang_locking;
			}
			if(d->pdu.udh.len > 0) {
				memcpy(&b[n], d->pdu.udh.s, d->pdu.udh.len);
				n += d->pdu.udh.len;
			}
		}
		if(text.alphabet == SMS_ALPHABET_GSM7) {
			// 3GPP TS 23.040 9.2.3.24: the text starts on a septet boundary
			fill_bits = (7 - (text.udh_len * 8) % 7) % 7;
			b[udlpos] = (unsigned char)((text.udh_len * 8 + fill_bits) / 7
										+ text.len);
			i = sms_pack7(text.units + text.start, text.len, fill_bits, &b[n],
					140 - text.udh_len);
			if(i < 0) {
				LM_ERR("the text is too long for one short message\n");
				sms_send_text_free(&text);
				return -1;
			}
			n += i;
		} else {
			memcpy(&b[n], text.units + text.start, text.len);
			b[udlpos] = (unsigned char)(text.udh_len + text.len);
			n += text.len;
		}
		sms_send_text_free(&text);
	}

	// Update the len of the PDU
	b[lenpos] = (unsigned char)(n - lenpos - 1);
	body.len = n;
	return pv_get_strval(msg, param, res, &body);
}

/*
 * Number of short messages the text set for sending needs
 */
int pv_sms_parts(struct sip_msg *msg, pv_param_t *param, pv_value_t *res)
{
	sms_rp_data_t *d = _smsops_rp_send_data;
	sms_send_text_t text;
	int parts;

	if(d == NULL)
		return -1;
	if(d->pdu.ud.s != NULL || d->pdu.msg_type == STATUS_REPORT
			|| (d->msg_type != RP_DATA_NETWORK_TO_MS
					&& d->msg_type != RP_DATA_MS_TO_NETWORK))
		return pv_get_sintval(msg, param, res, 1);
	if(sms_send_text_prepare(d, &text) < 0)
		return -1;
	parts = text.parts;
	sms_send_text_free(&text);
	return pv_get_sintval(msg, param, res, parts);
}

int pv_get_sms(struct sip_msg *msg, pv_param_t *param, pv_value_t *res)
{
	if(param == NULL)
		return -1;

	// Decode the 3GPP-SMS:
	if(decode_3gpp_sms(msg) != 1) {
		LM_ERR("Error getting/decoding RP-Data from request!\n");
		return -1;
	}

	switch(param->pvn.u.isname.name.n) {
		case SMS_RPDATA_TYPE:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->msg_type);
		case SMS_RPDATA_REFERENCE:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->reference);
		case SMS_RPDATA_ORIGINATOR:
			return pv_get_strval(msg, param, res, &_smsops_rp_data->originator);
		case SMS_RPDATA_DESTINATION:
			return pv_get_strval(
					msg, param, res, &_smsops_rp_data->destination);
		case SMS_TPDU_TYPE:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.msg_type);
		case SMS_TPDU_FLAGS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.flags);
		case SMS_TPDU_CODING:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.coding);
		case SMS_TPDU_PROTOCOL:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.pid);
		case SMS_TPDU_VALIDITY:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.validity);
		case SMS_TPDU_REFERENCE:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.reference);
		case SMS_TPDU_PAYLOAD:
			return pv_get_strval(
					msg, param, res, &_smsops_rp_data->pdu.payload.sm);
		case SMS_TPDU_DESTINATION:
			return pv_get_strval(
					msg, param, res, &_smsops_rp_data->pdu.destination);
		case SMS_TPDU_ORIGINATING_ADDRESS:
			return pv_get_strval(
					msg, param, res, &_smsops_rp_data->pdu.originating_address);
		case SMS_UDH_CONCATSM_REF:
			if(!_smsops_rp_data->pdu.mp_present)
				return -1;
			return pv_get_uintval(
					msg, param, res, (unsigned int)_smsops_rp_data->pdu.mp_ref);
		case SMS_UDH_CONCATSM_MAX_NUM_SM:
			if(!_smsops_rp_data->pdu.mp_present)
				return -1;
			return pv_get_uintval(
					msg, param, res, (unsigned int)_smsops_rp_data->pdu.mp_max);
		case SMS_UDH_CONCATSM_SEQ:
			if(!_smsops_rp_data->pdu.mp_present)
				return -1;
			return pv_get_uintval(
					msg, param, res, (unsigned int)_smsops_rp_data->pdu.mp_seq);
		case SMS_TPDU_ORIGINATING_ADDRESS_FLAGS:
			return pv_get_sintval(msg, param, res,
					(int)_smsops_rp_data->pdu.originating_address_flags);
		case SMS_TPDU_DESTINATION_FLAGS:
			return pv_get_sintval(msg, param, res,
					(int)_smsops_rp_data->pdu.destination_flags);
		case SMS_RPDATA_ORIGINATOR_FLAGS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->originator_flags);
		case SMS_RPDATA_DESTINATION_FLAGS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->destination_flags);
		case SMS_RPDATA_CAUSE:
			return pv_get_sintval(msg, param, res, (int)_smsops_rp_data->cause);
		case SMS_TPDU_CLASS:
			return pv_get_sintval(msg, param, res,
					sms_dcs_class(_smsops_rp_data->pdu.coding));
		case SMS_TPDU_ALPHABET:
			return pv_get_sintval(msg, param, res,
					sms_dcs_alphabet(_smsops_rp_data->pdu.coding));
		case SMS_TPDU_UD: {
			static char hex[2 * 256];
			str val = {hex, 0};
			if(_smsops_rp_data->pdu.ud.len > 255)
				return -1;
			sms_hex_encode((unsigned char *)_smsops_rp_data->pdu.ud.s,
					_smsops_rp_data->pdu.ud.len, hex);
			val.len = 2 * _smsops_rp_data->pdu.ud.len;
			return pv_get_strval(msg, param, res, &val);
		}
		case SMS_TPDU_UDL:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.udl);
		case SMS_TPDU_STATUS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.status);
		case SMS_TPDU_SCTS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.scts);
		case SMS_TPDU_DISCHARGE:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.discharge);
		case SMS_TPDU_UDH: {
			static char udh_hex[2 * 256];
			str val = {udh_hex, 0};
			if(_smsops_rp_data->pdu.udh.len > 255)
				return -1;
			sms_hex_encode((unsigned char *)_smsops_rp_data->pdu.udh.s,
					_smsops_rp_data->pdu.udh.len, udh_hex);
			val.len = 2 * _smsops_rp_data->pdu.udh.len;
			return pv_get_strval(msg, param, res, &val);
		}
		case SMS_TPDU_MMS:
			// 3GPP TS 23.040 9.2.3.2: bit 2 set means no more messages
			return pv_get_sintval(msg, param, res,
					(_smsops_rp_data->pdu.flags & 0x04) ? 0 : 1);
		case SMS_TPDU_AUTO_ALPHABET:
		case SMS_TPDU_PART:
			// only for sending
			return -1;
		case SMS_TPDU_COMMAND:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.command_type);
		case SMS_TPDU_NUMBER:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.message_number);
		case SMS_TPDU_FCS:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.fcs);
		case SMS_TPDU_SINGLE_SHIFT:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.lang_single);
		case SMS_TPDU_LOCKING_SHIFT:
			return pv_get_sintval(
					msg, param, res, (int)_smsops_rp_data->pdu.lang_locking);
	}
	return 0;
}

int pv_set_sms(struct sip_msg *msg, pv_param_t *param, int op, pv_value_t *val)
{
	if(param == NULL)
		return -1;

	if(!_smsops_rp_send_data) {
		_smsops_rp_send_data =
				(sms_rp_data_t *)pkg_malloc(sizeof(struct _sms_rp_data));
		if(!_smsops_rp_send_data) {
			LM_ERR("Error allocating %lu bytes!\n",
					(unsigned long)sizeof(struct _sms_rp_data));
			return -1;
		}
		// Initialize structure:
		memset(_smsops_rp_send_data, 0, sizeof(struct _sms_rp_data));
		_smsops_rp_send_data->pdu.originating_address_flags =
				0x91; // Type of number: ISDN/Telephony Numbering (E164), no extension
		_smsops_rp_send_data->pdu.destination_flags = 0x91;
		_smsops_rp_send_data->originator_flags = 0x91;
		_smsops_rp_send_data->destination_flags = 0x91;
	}

	switch(param->pvn.u.isname.name.n) {
		case SMS_ALL:
			freeRP_DATA(_smsops_rp_send_data);
			// Initialize structure:
			memset(_smsops_rp_send_data, 0, sizeof(struct _sms_rp_data));
			_smsops_rp_send_data->pdu.originating_address_flags =
					0x91; // Type of number: ISDN/Telephony Numbering (E164), no extension
			_smsops_rp_send_data->pdu.destination_flags = 0x91;
			_smsops_rp_send_data->originator_flags = 0x91;
			_smsops_rp_send_data->destination_flags = 0x91;
			break;
		case SMS_RPDATA_TYPE:
			if(val == NULL) {
				_smsops_rp_send_data->msg_type = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->msg_type = (unsigned char)val->ri;
			break;
		case SMS_RPDATA_REFERENCE:
			if(val == NULL) {
				_smsops_rp_send_data->reference = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->reference = (unsigned char)val->ri;
			break;
		case SMS_RPDATA_ORIGINATOR:
			if(_smsops_rp_send_data->originator.s) {
				pkg_free(_smsops_rp_send_data->originator.s);
				_smsops_rp_send_data->originator.s = 0;
				_smsops_rp_send_data->originator.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->originator.s = pkg_malloc(val->rs.len);
			if(_smsops_rp_send_data->originator.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->originator.len = val->rs.len;
			memcpy(_smsops_rp_send_data->originator.s, val->rs.s, val->rs.len);
			break;
		case SMS_RPDATA_DESTINATION:
			if(_smsops_rp_send_data->destination.s) {
				pkg_free(_smsops_rp_send_data->destination.s);
				_smsops_rp_send_data->destination.s = 0;
				_smsops_rp_send_data->destination.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->destination.s = pkg_malloc(val->rs.len);
			if(_smsops_rp_send_data->destination.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->destination.len = val->rs.len;
			memcpy(_smsops_rp_send_data->destination.s, val->rs.s, val->rs.len);
			break;
		case SMS_TPDU_TYPE:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.msg_type = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.msg_type = (unsigned char)val->ri;
			break;

		case SMS_TPDU_FLAGS:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.flags = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.flags = (unsigned char)val->ri;
			break;
		case SMS_TPDU_CODING:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.coding = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.coding = (unsigned char)val->ri;
			break;
		case SMS_TPDU_PROTOCOL:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.pid = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.pid = (unsigned char)val->ri;
			break;
		case SMS_TPDU_REFERENCE:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.reference = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.reference = (unsigned char)val->ri;
			break;
		case SMS_TPDU_VALIDITY:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.validity = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.validity = (unsigned char)val->ri;
			break;
		case SMS_TPDU_PAYLOAD:
			if(_smsops_rp_send_data->pdu.payload.sm.s) {
				pkg_free(_smsops_rp_send_data->pdu.payload.sm.s);
				_smsops_rp_send_data->pdu.payload.sm.s = 0;
				_smsops_rp_send_data->pdu.payload.sm.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.payload.sm.s = pkg_malloc(val->rs.len);
			if(_smsops_rp_send_data->pdu.payload.sm.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.payload.sm.len = val->rs.len;
			memcpy(_smsops_rp_send_data->pdu.payload.sm.s, val->rs.s,
					val->rs.len);
			break;
		case SMS_RPDATA_CAUSE:
			if(val == NULL) {
				_smsops_rp_send_data->cause = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->cause = (unsigned char)val->ri;
			break;
		case SMS_TPDU_UDL:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.udl = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.udl = (unsigned char)val->ri;
			break;
		case SMS_TPDU_STATUS:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.status = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.status = (unsigned char)val->ri;
			break;
		case SMS_TPDU_SCTS:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.scts = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.scts = (time_t)val->ri;
			break;
		case SMS_TPDU_DISCHARGE:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.discharge = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.discharge = (time_t)val->ri;
			break;
		case SMS_TPDU_SINGLE_SHIFT:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.lang_single = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0
					|| val->ri > SMS_LANG_MAX) {
				LM_ERR("Invalid national language identifier\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.lang_single = (unsigned char)val->ri;
			break;
		case SMS_TPDU_LOCKING_SHIFT:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.lang_locking = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0
					|| val->ri > SMS_LANG_MAX) {
				LM_ERR("Invalid national language identifier\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.lang_locking = (unsigned char)val->ri;
			break;
		case SMS_TPDU_UD:
			// TP-User-Data as hex digits, sent as it is (see also "udl")
			if(_smsops_rp_send_data->pdu.ud.s) {
				pkg_free(_smsops_rp_send_data->pdu.ud.s);
				_smsops_rp_send_data->pdu.ud.s = 0;
				_smsops_rp_send_data->pdu.ud.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.ud.s = pkg_malloc(val->rs.len / 2 + 1);
			if(_smsops_rp_send_data->pdu.ud.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.ud.len =
					sms_hex_decode(val->rs.s, val->rs.len,
							(unsigned char *)_smsops_rp_send_data->pdu.ud.s,
							val->rs.len / 2 + 1);
			if(_smsops_rp_send_data->pdu.ud.len < 0) {
				LM_ERR("user data is not a string of hex digits\n");
				pkg_free(_smsops_rp_send_data->pdu.ud.s);
				_smsops_rp_send_data->pdu.ud.s = 0;
				_smsops_rp_send_data->pdu.ud.len = 0;
				return -1;
			}
			break;
		case SMS_TPDU_DESTINATION:
			if(_smsops_rp_send_data->pdu.destination.s) {
				pkg_free(_smsops_rp_send_data->pdu.destination.s);
				_smsops_rp_send_data->pdu.destination.s = 0;
				_smsops_rp_send_data->pdu.destination.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.destination.s = pkg_malloc(val->rs.len);
			if(_smsops_rp_send_data->pdu.destination.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.destination.len = val->rs.len;
			memcpy(_smsops_rp_send_data->pdu.destination.s, val->rs.s,
					val->rs.len);
			break;
		case SMS_TPDU_ORIGINATING_ADDRESS:
			if(_smsops_rp_send_data->pdu.originating_address.s) {
				pkg_free(_smsops_rp_send_data->pdu.originating_address.s);
				_smsops_rp_send_data->pdu.originating_address.s = 0;
				_smsops_rp_send_data->pdu.originating_address.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.originating_address.s =
					pkg_malloc(val->rs.len);
			if(_smsops_rp_send_data->pdu.originating_address.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.originating_address.len = val->rs.len;
			memcpy(_smsops_rp_send_data->pdu.originating_address.s, val->rs.s,
					val->rs.len);
			break;
		case SMS_UDH_CONCATSM_REF:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.mp_ref = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 65535) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.mp_ref = (unsigned short)val->ri;
			break;
		case SMS_UDH_CONCATSM_MAX_NUM_SM:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.mp_max = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 255) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.mp_max = (unsigned char)val->ri;
			break;
		case SMS_UDH_CONCATSM_SEQ:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.mp_seq = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 255) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.mp_seq = (unsigned char)val->ri;
			break;
		case SMS_TPDU_MMS:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.more_messages = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 1) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.more_messages = (unsigned char)val->ri;
			break;
		case SMS_TPDU_AUTO_ALPHABET:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.auto_alphabet = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 1) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.auto_alphabet = (unsigned char)val->ri;
			break;
		case SMS_TPDU_PART:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.part = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 255) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.part = (int)val->ri;
			break;
		case SMS_TPDU_FCS:
			if(val == NULL) {
				_smsops_rp_send_data->pdu.fcs = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT) || val->ri < 0 || val->ri > 255) {
				LM_ERR("Invalid value\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.fcs = (unsigned char)val->ri;
			break;
		case SMS_TPDU_UDH:
			// Further header elements as hex digits (element identifier,
			// length, data; repeated)
			if(_smsops_rp_send_data->pdu.udh.s) {
				pkg_free(_smsops_rp_send_data->pdu.udh.s);
				_smsops_rp_send_data->pdu.udh.s = 0;
				_smsops_rp_send_data->pdu.udh.len = 0;
			}
			if(val == NULL)
				return 0;
			if(!(val->flags & PV_VAL_STR)) {
				LM_ERR("Invalid type\n");
				return -1;
			}
			// Next to its length octet the header has at most 139 octets
			// (3GPP TS 23.040 9.2.3.24); checked here, so that no value
			// of any origin reaches $smsbody that cannot be sent
			if(val->rs.len > 2 * SMS_UDH_MAX) {
				LM_ERR("header elements of more than %d octets\n", SMS_UDH_MAX);
				return -1;
			}
			_smsops_rp_send_data->pdu.udh.s = pkg_malloc(val->rs.len / 2 + 1);
			if(_smsops_rp_send_data->pdu.udh.s == NULL) {
				LM_ERR("no more pkg\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.udh.len =
					sms_hex_decode(val->rs.s, val->rs.len,
							(unsigned char *)_smsops_rp_send_data->pdu.udh.s,
							val->rs.len / 2 + 1);
			if(_smsops_rp_send_data->pdu.udh.len < 0) {
				LM_ERR("header elements are not a string of hex digits\n");
				pkg_free(_smsops_rp_send_data->pdu.udh.s);
				_smsops_rp_send_data->pdu.udh.s = 0;
				_smsops_rp_send_data->pdu.udh.len = 0;
				return -1;
			}
			if(!sms_udh_valid(&_smsops_rp_send_data->pdu.udh)) {
				LM_ERR("header elements are not well formed\n");
				pkg_free(_smsops_rp_send_data->pdu.udh.s);
				_smsops_rp_send_data->pdu.udh.s = 0;
				_smsops_rp_send_data->pdu.udh.len = 0;
				return -1;
			}
			break;
		case SMS_TPDU_ORIGINATING_ADDRESS_FLAGS: {
			if(val == NULL) {
				_smsops_rp_send_data->pdu.originating_address_flags = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.originating_address_flags =
					(unsigned char)val->ri;
			break;
		}
		case SMS_TPDU_DESTINATION_FLAGS: {
			if(val == NULL) {
				_smsops_rp_send_data->pdu.destination_flags = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->pdu.destination_flags =
					(unsigned char)val->ri;
			break;
		}
		case SMS_RPDATA_ORIGINATOR_FLAGS: {
			if(val == NULL) {
				_smsops_rp_send_data->originator_flags = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->originator_flags = (unsigned char)val->ri;
			break;
		}
		case SMS_RPDATA_DESTINATION_FLAGS: {
			if(val == NULL) {
				_smsops_rp_send_data->destination_flags = 0;
				return 0;
			}
			if(!(val->flags & PV_VAL_INT)) {
				LM_ERR("Invalid value type\n");
				return -1;
			}
			_smsops_rp_send_data->destination_flags = (unsigned char)val->ri;
			break;
		}
	}
	return 0;
}

int pv_parse_rpdata_name(pv_spec_p sp, str *in)
{
	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	switch(in->len) {
		case 3:
			if(strncmp(in->s, "all", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_ALL;
			else
				goto error;
			break;
		case 4:
			if(strncmp(in->s, "type", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_TYPE;
			else
				goto error;
			break;
		case 5:
			if(strncmp(in->s, "cause", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_CAUSE;
			else
				goto error;
			break;
		case 9:
			if(strncmp(in->s, "reference", 9) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_REFERENCE;
			else
				goto error;
			break;
		case 10:
			if(strncmp(in->s, "originator", 10) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_ORIGINATOR;
			else
				goto error;
			break;
		case 11:
			if(strncmp(in->s, "destination", 11) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_DESTINATION;
			else
				goto error;
			break;
		case 12:
			if(strncmp(in->s, "origen_flags", 12) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_ORIGINATOR_FLAGS;
			else
				goto error;
			break;
		case 17:
			if(strncmp(in->s, "destination_flags", 17) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_RPDATA_DESTINATION_FLAGS;
			else
				goto error;
			break;
		default:
			goto error;
	}
	sp->pvp.pvn.type = PV_NAME_INTSTR;
	sp->pvp.pvn.u.isname.type = 0;

	return 0;

error:
	LM_ERR("unknown uac_req name %.*s\n", in->len, in->s);
	return -1;
}

int pv_parse_tpdu_name(pv_spec_p sp, str *in)
{
	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	switch(in->len) {
		case 2:
			if(strncmp(in->s, "ud", 2) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_UD;
			else
				goto error;
			break;
		case 3:
			if(strncmp(in->s, "all", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_ALL;
			else if(strncmp(in->s, "udl", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_UDL;
			else if(strncmp(in->s, "udh", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_UDH;
			else if(strncmp(in->s, "mms", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_MMS;
			else if(strncmp(in->s, "fcs", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_FCS;
			else
				goto error;
			break;
		case 4:
			if(strncmp(in->s, "type", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_TYPE;
			else if(strncmp(in->s, "scts", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_SCTS;
			else if(strncmp(in->s, "part", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_PART;
			else
				goto error;
			break;
		case 5:
			if(strncmp(in->s, "flags", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_FLAGS;
			else if(strncmp(in->s, "mp_id", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_UDH_CONCATSM_REF;
			else if(strncmp(in->s, "class", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_CLASS;
			else
				goto error;
			break;
		case 6:
			if(strncmp(in->s, "coding", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_CODING;
			else if(strncmp(in->s, "origen", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_ORIGINATING_ADDRESS;
			else if(strncmp(in->s, "status", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_STATUS;
			else if(strncmp(in->s, "number", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_NUMBER;
			else
				goto error;
			break;
		case 7:
			if(strncmp(in->s, "payload", 7) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_PAYLOAD;
			else if(strncmp(in->s, "command", 7) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_COMMAND;
			else
				goto error;
			break;
		case 8:
			if(strncmp(in->s, "protocol", 8) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_PROTOCOL;
			else if(strncmp(in->s, "validity", 8) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_VALIDITY;
			else if(strncmp(in->s, "mp_parts", 8) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_UDH_CONCATSM_MAX_NUM_SM;
			else if(strncmp(in->s, "alphabet", 8) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_ALPHABET;
			else
				goto error;
			break;
		case 9:
			if(strncmp(in->s, "reference", 9) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_REFERENCE;
			else if(strncmp(in->s, "discharge", 9) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_DISCHARGE;
			else
				goto error;
			break;
		case 11:
			if(strncmp(in->s, "destination", 11) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_DESTINATION;
			else if(strncmp(in->s, "mp_part_num", 11) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_UDH_CONCATSM_SEQ;
			else
				goto error;
			break;
		case 12:
			if(strncmp(in->s, "origen_flags", 12) == 0)
				sp->pvp.pvn.u.isname.name.n =
						SMS_TPDU_ORIGINATING_ADDRESS_FLAGS;
			else if(strncmp(in->s, "single_shift", 12) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_SINGLE_SHIFT;
			else
				goto error;
			break;
		case 13:
			if(strncmp(in->s, "locking_shift", 13) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_LOCKING_SHIFT;
			else if(strncmp(in->s, "auto_alphabet", 13) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_AUTO_ALPHABET;
			else
				goto error;
			break;
		case 17:
			if(strncmp(in->s, "destination_flags", 17) == 0)
				sp->pvp.pvn.u.isname.name.n = SMS_TPDU_DESTINATION_FLAGS;
			else
				goto error;
			break;
		default:
			goto error;
	}
	sp->pvp.pvn.type = PV_NAME_INTSTR;
	sp->pvp.pvn.u.isname.type = 0;

	return 0;

error:
	LM_ERR("unknown pdu name %.*s\n", in->len, in->s);
	return -1;
}

/*
 * Dumps the content of the SMS-Message:
 */
int smsdump(struct sip_msg *msg, char *str1, char *str2)
{
	// Decode the 3GPP-SMS:
	if(decode_3gpp_sms(msg) != 1) {
		LM_ERR("Error getting/decoding RP-Data from request!\n");
		return -1;
	}

	return dumpRPData(_smsops_rp_data, L_DBG);
}

int isRPDATA(struct sip_msg *msg, char *str1, char *str2)
{
	// Decode the 3GPP-SMS:
	if(decode_3gpp_sms(msg) != 1) {
		LM_ERR("Error getting/decoding RP-Data from request!\n");
		return -1;
	}
	if((_smsops_rp_data->msg_type == RP_DATA_MS_TO_NETWORK)
			|| (_smsops_rp_data->msg_type == RP_DATA_NETWORK_TO_MS))
		return 1;
	else
		return -1;
}
