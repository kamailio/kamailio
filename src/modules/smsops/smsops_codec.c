/*
 * Short message coding helpers: data coding scheme (3GPP TS 23.038
 * section 4), GSM 7 bit default alphabet and its extension table
 * (section 6.2.1), national language shift tables (section 6.2.1.2 and
 * annex A), UCS2/UTF-16 and septet packing (section 6.1.2.1).
 *
 * Written by Abdul Karim Barbour <a(dot)barbour(at)telekom(punkt)de>
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Kamailio is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Kamailio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "smsops_codec.h"

#define GSM7_ESCAPE 0x1B

/* TS 23.038 6.2.1: GSM 7 bit default alphabet as Unicode code points */
static const unsigned short gsm7_default[128] = {0x0040, 0x00A3, 0x0024, 0x00A5,
		0x00E8, 0x00E9, 0x00F9, 0x00EC, 0x00F2, 0x00C7, 0x000A, 0x00D8, 0x00F8,
		0x000D, 0x00C5, 0x00E5, 0x0394, 0x005F, 0x03A6, 0x0393, 0x039B, 0x03A9,
		0x03A0, 0x03A8, 0x03A3, 0x0398, 0x039E, 0x0000, 0x00C6, 0x00E6, 0x00DF,
		0x00C9, 0x0020, 0x0021, 0x0022, 0x0023, 0x00A4, 0x0025, 0x0026, 0x0027,
		0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F, 0x0030,
		0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039,
		0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F, 0x00A1, 0x0041, 0x0042,
		0x0043, 0x0044, 0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B,
		0x004C, 0x004D, 0x004E, 0x004F, 0x0050, 0x0051, 0x0052, 0x0053, 0x0054,
		0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x00C4, 0x00D6, 0x00D1,
		0x00DC, 0x00A7, 0x00BF, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066,
		0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
		0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078,
		0x0079, 0x007A, 0x00E4, 0x00F6, 0x00F1, 0x00FC, 0x00E0};

/* TS 23.038 6.2.1.1: GSM 7 bit default alphabet extension table */
static const struct
{
	unsigned char septet;
	unsigned short code;
} gsm7_extension[] = {{0x0A, 0x000C}, {0x14, 0x005E}, {0x28, 0x007B},
		{0x29, 0x007D}, {0x2F, 0x005C}, {0x3C, 0x005B}, {0x3D, 0x007E},
		{0x3E, 0x005D}, {0x40, 0x007C}, {0x65, 0x20AC}};

#define GSM7_EXTENSION_SIZE \
	((int)(sizeof(gsm7_extension) / sizeof(gsm7_extension[0])))

int sms_dcs_alphabet(unsigned char dcs)
{
	static const int general[4] = {SMS_ALPHABET_GSM7, SMS_ALPHABET_8BIT,
			SMS_ALPHABET_UCS2, SMS_ALPHABET_GSM7};

	if((dcs & 0x80) == 0x00) /* 00xx general, 01xx automatic deletion */
		return general[(dcs >> 2) & 0x03];
	if((dcs & 0xF0) == 0xE0) /* message waiting, store, UCS2 */
		return SMS_ALPHABET_UCS2;
	if((dcs & 0xF0) == 0xF0) /* data coding / message class */
		return (dcs & 0x04) ? SMS_ALPHABET_8BIT : SMS_ALPHABET_GSM7;
	/* message waiting groups 1100 and 1101, reserved groups */
	return SMS_ALPHABET_GSM7;
}

int sms_dcs_class(unsigned char dcs)
{
	if((dcs & 0x80) == 0x00)
		return (dcs & 0x10) ? (dcs & 0x03) : -1;
	if((dcs & 0xF0) == 0xF0)
		return dcs & 0x03;
	return -1;
}

int sms_dcs_compressed(unsigned char dcs)
{
	return ((dcs & 0x80) == 0x00 && (dcs & 0x20)) ? 1 : 0;
}

int sms_unpack7(const unsigned char *in, int inlen, int fill_bits, int nseptets,
		unsigned char *out)
{
	int i, bit = fill_bits;

	for(i = 0; i < nseptets; i++, bit += 7) {
		int octet = bit >> 3, shift = bit & 7;
		unsigned int v;
		if(octet >= inlen)
			break;
		v = in[octet] >> shift;
		if(shift > 1 && octet + 1 < inlen)
			v |= (unsigned int)in[octet + 1] << (8 - shift);
		out[i] = v & 0x7F;
	}
	return i;
}

int sms_pack7(const unsigned char *septets, int nseptets, int fill_bits,
		unsigned char *out, int outsize)
{
	int i, bit = fill_bits;
	int octets = (fill_bits + nseptets * 7 + 7) / 8;

	if(octets > outsize)
		return -1;
	for(i = 0; i < octets; i++)
		out[i] = 0;
	for(i = 0; i < nseptets; i++, bit += 7) {
		int octet = bit >> 3, shift = bit & 7;
		unsigned int v = (unsigned int)(septets[i] & 0x7F) << shift;
		out[octet] |= v & 0xFF;
		if(shift > 1)
			out[octet + 1] |= v >> 8;
	}
	return octets;
}

/* writes one code point as UTF-8; returns the length, 0 when it does not fit */
static int utf8_put(unsigned int code, char *out, int room)
{
	if(code < 0x80) {
		if(room < 1)
			return 0;
		out[0] = (char)code;
		return 1;
	}
	if(code < 0x800) {
		if(room < 2)
			return 0;
		out[0] = (char)(0xC0 | (code >> 6));
		out[1] = (char)(0x80 | (code & 0x3F));
		return 2;
	}
	if(code < 0x10000) {
		if(room < 3)
			return 0;
		out[0] = (char)(0xE0 | (code >> 12));
		out[1] = (char)(0x80 | ((code >> 6) & 0x3F));
		out[2] = (char)(0x80 | (code & 0x3F));
		return 3;
	}
	if(room < 4)
		return 0;
	out[0] = (char)(0xF0 | (code >> 18));
	out[1] = (char)(0x80 | ((code >> 12) & 0x3F));
	out[2] = (char)(0x80 | ((code >> 6) & 0x3F));
	out[3] = (char)(0x80 | (code & 0x3F));
	return 4;
}

/* reads one code point; returns the octets used, 0 on malformed input */
static int utf8_get(const char *in, int len, unsigned int *code)
{
	const unsigned char *s = (const unsigned char *)in;
	int i, n;

	if(len < 1)
		return 0;
	if(s[0] < 0x80) {
		*code = s[0];
		return 1;
	}
	if((s[0] & 0xE0) == 0xC0) {
		n = 2;
		*code = s[0] & 0x1F;
	} else if((s[0] & 0xF0) == 0xE0) {
		n = 3;
		*code = s[0] & 0x0F;
	} else if((s[0] & 0xF8) == 0xF0) {
		n = 4;
		*code = s[0] & 0x07;
	} else {
		return 0;
	}
	if(len < n)
		return 0;
	for(i = 1; i < n; i++) {
		if((s[i] & 0xC0) != 0x80)
			return 0;
		*code = (*code << 6) | (s[i] & 0x3F);
	}
	return n;
}

/* code point of the default alphabet extension table, 0 when it has none */
static unsigned int gsm7_extension_code(unsigned char septet)
{
	int j;

	for(j = 0; j < GSM7_EXTENSION_SIZE; j++) {
		if(gsm7_extension[j].septet == septet)
			return gsm7_extension[j].code;
	}
	return 0;
}

int sms_gsm7_to_utf8_lang(const unsigned char *septets, int nseptets,
		int locking, int single, char *out, int outsize)
{
	const unsigned short *base = sms_lang_locking_table(locking);
	const unsigned short *shift = sms_lang_single_table(single);
	int i, n, len = 0;
	unsigned int code;

	if(base == 0)
		base = gsm7_default;
	for(i = 0; i < nseptets; i++) {
		unsigned char c = septets[i] & 0x7F;
		if(c == GSM7_ESCAPE) {
			if(i + 1 >= nseptets)
				break; /* escape as last septet: nothing to show */
			c = septets[++i] & 0x7F;
			if(c == GSM7_ESCAPE) {
				/* reserved for another extension table: a space */
				code = 0x20;
			} else {
				code = shift ? shift[c] : gsm7_extension_code(c);
				/* a code the table does not have is shown as the
				 * character of the default table or of the locking shift
				 * table in use (TS 23.038 6.2.1.1) */
				if(code == 0)
					code = base[c];
			}
		} else {
			code = base[c];
		}
		if(code == 0)
			code = 0x20; /* position without a character */
		n = utf8_put(code, out + len, outsize - len);
		if(n == 0)
			return -1;
		len += n;
	}
	return len;
}

int sms_gsm7_to_utf8(
		const unsigned char *septets, int nseptets, char *out, int outsize)
{
	return sms_gsm7_to_utf8_lang(septets, nseptets, 0, 0, out, outsize);
}

int sms_utf8_to_gsm7_lang(const char *in, int inlen, int locking, int single,
		unsigned char *out, int outsize)
{
	const unsigned short *base = sms_lang_locking_table(locking);
	const unsigned short *shift = sms_lang_single_table(single);
	int i = 0, j, n, len = 0;
	unsigned int code;

	if(base == 0)
		base = gsm7_default;
	while(i < inlen) {
		n = utf8_get(in + i, inlen - i, &code);
		if(n == 0)
			return -3;
		i += n;
		if(code == 0 || code > 0xFFFF)
			return -2;
		for(j = 0; j < 128; j++) {
			if(j != GSM7_ESCAPE && base[j] == code)
				break;
		}
		if(j < 128) {
			if(len + 1 > outsize)
				return -1;
			out[len++] = (unsigned char)j;
			continue;
		}
		if(shift) {
			for(j = 0; j < 128; j++) {
				if(shift[j] == code)
					break;
			}
		} else {
			for(j = 0; j < 128; j++) {
				if(gsm7_extension_code((unsigned char)j) == code)
					break;
			}
		}
		if(j == 128)
			return -2;
		if(len + 2 > outsize)
			return -1;
		out[len++] = GSM7_ESCAPE;
		out[len++] = (unsigned char)j;
	}
	return len;
}

int sms_utf8_to_gsm7(const char *in, int inlen, unsigned char *out, int outsize)
{
	return sms_utf8_to_gsm7_lang(in, inlen, 0, 0, out, outsize);
}

int sms_ucs2_to_utf8(const unsigned char *in, int inlen, char *out, int outsize)
{
	int i, n, len = 0;
	unsigned int code, low;

	for(i = 0; i + 1 < inlen; i += 2) {
		code = ((unsigned int)in[i] << 8) | in[i + 1];
		if(code >= 0xD800 && code <= 0xDBFF && i + 3 < inlen) {
			low = ((unsigned int)in[i + 2] << 8) | in[i + 3];
			if(low >= 0xDC00 && low <= 0xDFFF) {
				code = 0x10000 + ((code & 0x3FF) << 10) + (low & 0x3FF);
				i += 2;
			}
		}
		if(code >= 0xD800 && code <= 0xDFFF)
			code = 0xFFFD; /* half of a surrogate pair */
		n = utf8_put(code, out + len, outsize - len);
		if(n == 0)
			return -1;
		len += n;
	}
	return len;
}

int sms_utf8_to_ucs2(const char *in, int inlen, unsigned char *out, int outsize)
{
	int i = 0, n, len = 0;
	unsigned int code;

	while(i < inlen) {
		n = utf8_get(in + i, inlen - i, &code);
		if(n == 0)
			return -3;
		i += n;
		if(code >= 0x10000) {
			if(len + 4 > outsize)
				return -1;
			code -= 0x10000;
			out[len++] = (unsigned char)(0xD8 | (code >> 18));
			out[len++] = (unsigned char)((code >> 10) & 0xFF);
			out[len++] = (unsigned char)(0xDC | ((code >> 8) & 0x03));
			out[len++] = (unsigned char)(code & 0xFF);
		} else {
			if(len + 2 > outsize)
				return -1;
			out[len++] = (unsigned char)(code >> 8);
			out[len++] = (unsigned char)(code & 0xFF);
		}
	}
	return len;
}

void sms_hex_encode(const unsigned char *in, int len, char *out)
{
	static const char digits[] = "0123456789abcdef";
	int i;

	for(i = 0; i < len; i++) {
		out[2 * i] = digits[in[i] >> 4];
		out[2 * i + 1] = digits[in[i] & 0x0F];
	}
}

static int hex_value(char c)
{
	if(c >= '0' && c <= '9')
		return c - '0';
	if(c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if(c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

int sms_hex_decode(const char *in, int len, unsigned char *out, int outsize)
{
	int i, high, low;

	if(len % 2 || len / 2 > outsize)
		return -1;
	for(i = 0; i < len / 2; i++) {
		high = hex_value(in[2 * i]);
		low = hex_value(in[2 * i + 1]);
		if(high < 0 || low < 0)
			return -1;
		out[i] = (unsigned char)((high << 4) | low);
	}
	return len / 2;
}
