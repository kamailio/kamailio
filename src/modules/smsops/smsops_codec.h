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

#ifndef _SMSOPS_CODEC_H_
#define _SMSOPS_CODEC_H_

/* alphabet of the user data, from TP-DCS */
#define SMS_ALPHABET_GSM7 0
#define SMS_ALPHABET_8BIT 1
#define SMS_ALPHABET_UCS2 2

/* alphabet used by a TP-DCS value */
int sms_dcs_alphabet(unsigned char dcs);
/* message class 0..3 of a TP-DCS value (0 is a "flash" message),
 * -1 when it carries no class */
int sms_dcs_class(unsigned char dcs);
/* 1 when the TP-DCS value says the text is compressed */
int sms_dcs_compressed(unsigned char dcs);

/* unpack nseptets septets from in (inlen octets), skipping fill_bits bits
 * first; returns the number of septets written to out */
int sms_unpack7(const unsigned char *in, int inlen, int fill_bits, int nseptets,
		unsigned char *out);
/* pack nseptets septets after fill_bits zero bits; returns the number of
 * octets written to out, -1 when outsize is too small */
int sms_pack7(const unsigned char *septets, int nseptets, int fill_bits,
		unsigned char *out, int outsize);

/* septets of the GSM 7 bit default alphabet (with extension table) to
 * UTF-8; returns the length written, -1 when outsize is too small */
int sms_gsm7_to_utf8(
		const unsigned char *septets, int nseptets, char *out, int outsize);
/* UTF-8 to septets of the GSM 7 bit default alphabet; returns the number
 * of septets, -1 when outsize is too small, -2 when the text holds a
 * character the alphabet does not have, -3 on malformed UTF-8 */
int sms_utf8_to_gsm7(
		const char *in, int inlen, unsigned char *out, int outsize);

/* highest national language identifier with a table (TS 23.038 6.2.1.2.4) */
#define SMS_LANG_MAX 13

/* single shift / locking shift table of a national language identifier:
 * 128 Unicode code points indexed by the septet, 0 for a position without
 * a character; 0 when the language has no such table */
const unsigned short *sms_lang_single_table(int lang);
const unsigned short *sms_lang_locking_table(int lang);

/* as sms_gsm7_to_utf8 and sms_utf8_to_gsm7, with the national language
 * locking shift table and single shift table in use (0: the default
 * alphabet / its extension table) */
int sms_gsm7_to_utf8_lang(const unsigned char *septets, int nseptets,
		int locking, int single, char *out, int outsize);
int sms_utf8_to_gsm7_lang(const char *in, int inlen, int locking, int single,
		unsigned char *out, int outsize);

/* UCS2 as used in short messages (UTF-16, big endian) to UTF-8; returns
 * the length written, -1 when outsize is too small */
int sms_ucs2_to_utf8(
		const unsigned char *in, int inlen, char *out, int outsize);
/* UTF-8 to UCS2 (UTF-16, big endian); returns the number of octets,
 * -1 when outsize is too small, -3 on malformed UTF-8 */
int sms_utf8_to_ucs2(
		const char *in, int inlen, unsigned char *out, int outsize);

/* octets to lower case hex digits; out needs 2 * len characters */
void sms_hex_encode(const unsigned char *in, int len, char *out);
/* hex digits to octets; returns the number of octets, -1 on a bad digit,
 * an odd length or when outsize is too small */
int sms_hex_decode(const char *in, int len, unsigned char *out, int outsize);

#endif
