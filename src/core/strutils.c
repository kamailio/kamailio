/*
 * Copyright (C) 2001-2003 FhG Fokus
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
 */

#include <sys/types.h>
#include <string.h>
#include <stdlib.h>
#include <regex.h>
#include <ctype.h>

#include "parser/parse_uri.h"
#include "parser/parse_param.h"
#include "parser/parse_hname2.h"

#include "dprint.h"
#include "ut.h"
#include "trim.h"
#include "strutils.h"

/*! \brief
 * add backslashes to special characters
 */
int escape_common(char *dst, char *src, int src_len)
{
	int i, j;

	if(dst == 0 || src == 0 || src_len <= 0)
		return 0;
	j = 0;
	for(i = 0; i < src_len; i++) {
		switch(src[i]) {
			case '\'':
				dst[j++] = '\\';
				dst[j++] = src[i];
				break;
			case '"':
				dst[j++] = '\\';
				dst[j++] = src[i];
				break;
			case '\\':
				dst[j++] = '\\';
				dst[j++] = src[i];
				break;
			case '\0':
				dst[j++] = '\\';
				dst[j++] = '0';
				break;
			default:
				dst[j++] = src[i];
		}
	}
	return j;
}

/*! \brief
 * remove backslashes to special characters
 */
int unescape_common(char *dst, char *src, int src_len)
{
	int i, j;

	if(dst == 0 || src == 0 || src_len <= 0)
		return 0;
	j = 0;
	i = 0;
	while(i < src_len) {
		if(src[i] == '\\' && i + 1 < src_len) {
			switch(src[i + 1]) {
				case '\'':
					dst[j++] = '\'';
					i++;
					break;
				case '"':
					dst[j++] = '"';
					i++;
					break;
				case '\\':
					dst[j++] = '\\';
					i++;
					break;
				case '0':
					dst[j++] = '\0';
					i++;
					break;
				default:
					dst[j++] = src[i];
			}
		} else {
			dst[j++] = src[i];
		}
		i++;
	}
	return j;
}

/*! \brief
 * add backslashes for CR LF
 */
int escape_crlf(str *sin, str *sout)
{
	int i, j;

	if(sout == 0 || sin == 0 || sin->len <= 0)
		return -1;
	j = 0;
	for(i = 0; i < sin->len; i++) {
		switch(sin->s[i]) {
			case '\n':
				sout->s[j++] = '\\';
				sout->s[j++] = 'n';
				break;
			case '\r':
				sout->s[j++] = '\\';
				sout->s[j++] = 'r';
				break;
			default:
				sout->s[j++] = sin->s[i];
		}
	}
	sout->len = j;
	return 0;
}

/*! \brief
 * remove backslashes for CR LF
 */
int unescape_crlf(str *sin, str *sout)
{
	int i, j;

	if(sout == 0 || sin == 0 || sin->len <= 0)
		return -1;
	j = 0;
	i = 0;
	while(i < sin->len) {
		if(sin->s[i] == '\\' && i + 1 < sin->len) {
			switch(sin->s[i + 1]) {
				case 'n':
					sout->s[j++] = '\n';
					i++;
					break;
				case 'r':
					sout->s[j++] = '\r';
					i++;
					break;
				default:
					sout->s[j++] = sin->s[i];
			}
		} else {
			sout->s[j++] = sin->s[i];
		}
		i++;
	}
	sout->len = j;
	return 0;
}

/*! \brief Unscape all printable ASCII characters */
int unescape_user(str *sin, str *sout)
{
	char *at, c;
	int i;
	unsigned char h1;
	unsigned char h2;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < sin->len + 1)
		return -1;

	at = sout->s;
	for(i = 0; i < sin->len; i++) {
		if(sin->s[i] == '%') {
			if(i + 2 >= sin->len) {
				LM_ERR("incomplete escaped sequence at end of string\n");
				return -1;
			}
			h1 = (unsigned char)sin->s[++i];
			switch(h1) {
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
					c = (h1 - '0') << 4;
					break;
				case 'a':
				case 'b':
				case 'c':
				case 'd':
				case 'e':
				case 'f':
					c = (h1 - 'a' + 10) << 4;
					break;
				case 'A':
				case 'B':
				case 'C':
				case 'D':
				case 'E':
				case 'F':
					c = (h1 - 'A' + 10) << 4;
					break;
				default:
					LM_ERR("invalid hex digit <%u>\n", (unsigned int)h1);
					return -1;
			}
			h2 = (unsigned char)sin->s[++i];
			switch(h2) {
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
					c = c + (h2 - '0');
					break;
				case 'a':
				case 'b':
				case 'c':
				case 'd':
				case 'e':
				case 'f':
					c = c + (h2 - 'a' + 10);
					break;
				case 'A':
				case 'B':
				case 'C':
				case 'D':
				case 'E':
				case 'F':
					c = c + (h2 - 'A' + 10);
					break;
				default:
					LM_ERR("invalid hex digit <%u>\n", (unsigned int)h2);
					return -1;
			}
			if((c < 32) || (c > 126)) {
				LM_ERR("invalid escaped character <%u>\n", (unsigned int)c);
				return -1;
			}
			*at++ = c;
		} else {
			*at++ = sin->s[i];
		}
	}

	*at = 0;
	sout->len = at - sout->s;

	LM_DBG("unescaped string is <%s>\n", sout->s);
	return 0;
}

/*! \brief
 * Escape all printable characters that are not valid in user
 * part of request uri
 * no_need_to_escape = unreserved | user-unreserved
 * unreserved = aplhanum | mark
 * mark = - | _ | . | ! | ~ | * | ' | ( | )
 * user-unreserved = & | = | + | $ | , | ; | ? | /
 */
int escape_user(str *sin, str *sout)
{

	char *at, *p;
	unsigned char x;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < 3 * sin->len + 1)
		return -1;


	at = sout->s;
	p = sin->s;
	while(p < sin->s + sin->len) {
		if(*p < 32 || *p > 126) {
			LM_ERR("invalid escaped character <%u>\n", (unsigned int)*p);
			return -1;
		}
		if(isdigit((int)*p) || ((*p >= 'A') && (*p <= 'Z'))
				|| ((*p >= 'a') && (*p <= 'z'))) {
			*at = *p;
		} else {
			switch(*p) {
				case '-':
				case '_':
				case '.':
				case '!':
				case '~':
				case '*':
				case '\'':
				case '(':
				case ')':
				case '&':
				case '=':
				case '+':
				case '$':
				case ',':
				case ';':
				case '?':
					*at = *p;
					break;
				default:
					*at++ = '%';
					x = (unsigned char)(*p) >> 4;
					if(x < 10) {
						*at++ = x + '0';
					} else {
						*at++ = x - 10 + 'a';
					}
					x = (*p) & 0x0f;
					if(x < 10) {
						*at = x + '0';
					} else {
						*at = x - 10 + 'a';
					}
			}
		}
		at++;
		p++;
	}
	*at = 0;
	sout->len = at - sout->s;
	LM_DBG("escaped string is <%s>\n", sout->s);
	return 0;
}


int unescape_param(str *sin, str *sout)
{
	return unescape_user(sin, sout);
}


/*! \brief
 * Escape all printable characters that are not valid in
 * a param part of request uri
 * no_need_to_escape = unreserved | param-unreserved
 * unreserved = alphanum | mark
 * mark = - | _ | . | ! | ~ | * | ' | ( | )
 * param-unreserved = [ | ] | / | : | & | + | $
 */
int escape_param(str *sin, str *sout)
{
	char *at, *p;
	unsigned char x;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < 3 * sin->len + 1)
		return -1;

	at = sout->s;
	p = sin->s;
	while(p < sin->s + sin->len) {
		if(*p < 32 || *p > 126) {
			LM_ERR("invalid escaped character <%u>\n", (unsigned int)*p);
			return -1;
		} else if(isdigit((int)*p) || ((*p >= 'A') && (*p <= 'Z'))
				  || ((*p >= 'a') && (*p <= 'z'))) {
			*at = *p;
		} else {
			switch(*p) {
				case '-':
				case '_':
				case '.':
				case '!':
				case '~':
				case '*':
				case '\'':
				case '(':
				case ')':
				case '[':
				case ']':
				case '/':
				case ':':
				case '&':
				case '+':
				case '$':
					*at = *p;
					break;
				default:

					*at++ = '%';
					x = (unsigned char)(*p) >> 4;
					if(x < 10) {
						*at++ = x + '0';
					} else {
						*at++ = x - 10 + 'a';
					}
					x = (*p) & 0x0f;
					if(x < 10) {
						*at = x + '0';
					} else {
						*at = x - 10 + 'a';
					}
					break;
			}
		}
		at++;
		p++;
	}
	*at = 0;
	sout->len = at - sout->s;
	LM_DBG("escaped string is <%s>\n", sout->s);

	return 0;
}

/*! \brief
 * escapes a string to use as a CSV field, as specified in RFC4180:
 * - enclose string in double quotes
 * - escape double quotes with a second double quote
 */
int escape_csv(str *sin, str *sout)
{
	char *at, *p;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < 2 * sin->len + 3)
		return -1;

	at = sout->s;
	p = sin->s;
	*at++ = '"';
	while(p < sin->s + sin->len) {
		if(*p == '"') {
			*at++ = '"';
		}
		*at++ = *p++;
	}
	*at++ = '"';
	*at = 0;
	sout->len = at - sout->s;
	LM_DBG("escaped string is <%s>\n", sout->s);

	return 0;
}

int cmp_str(str *s1, str *s2)
{
	int ret = 0;
	int len = 0;
	if(s1->len == 0 && s2->len == 0)
		return 0;
	if(s1->len == 0)
		return -1;
	if(s2->len == 0)
		return 1;
	len = (s1->len < s2->len) ? s1->len : s2->len;
	ret = strncmp(s1->s, s2->s, len);
	if(ret == 0) {
		if(s1->len == s2->len)
			return 0;
		if(s1->len < s2->len)
			return -1;
		return 1;
	}
	return ret;
}

int cmpi_str(str *s1, str *s2)
{
	int ret = 0;
	int len = 0;
	if(s1->len == 0 && s2->len == 0)
		return 0;
	if(s1->len == 0)
		return -1;
	if(s2->len == 0)
		return 1;
	len = (s1->len < s2->len) ? s1->len : s2->len;
	ret = strncasecmp(s1->s, s2->s, len);
	if(ret == 0) {
		if(s1->len == s2->len)
			return 0;
		if(s1->len < s2->len)
			return -1;
		return 1;
	}
	return ret;
}

int cmp_hdrname_str(str *s1, str *s2)
{
	str n1, n2;
	hdr_field_t hf1, hf2;

	n1 = *s1;
	n2 = *s2;
	trim_trailing(&n1);
	trim_trailing(&n2);

	parse_hname2_str(&n1, &hf1);
	parse_hname2_str(&n2, &hf2);
	if(hf1.type == HDR_ERROR_T || hf2.type == HDR_ERROR_T) {
		LM_ERR("error parsing header names [%.*s] [%.*s]\n", n1.len, n1.s,
				n2.len, n2.s);
		return -4;
	}

	if(hf1.type != HDR_OTHER_T) {
		if(hf1.type == hf2.type) {
			return 0;
		} else {
			return 2;
		}
	} else if(hf2.type != HDR_OTHER_T) {
		return 2;
	}
	return cmpi_str(&n1, &n2);
}

int cmp_hdrname_strzn(str *s1, char *s2, size_t len)
{
	str n1, n2;
	hdr_field_t hf1, hf2;

	n1 = *s1;
	n2.s = s2;
	n2.len = len;
	trim_trailing(&n1);
	trim_trailing(&n2);

	parse_hname2_str(&n1, &hf1);
	parse_hname2_str(&n2, &hf2);
	if(hf1.type == HDR_ERROR_T || hf2.type == HDR_ERROR_T) {
		LM_ERR("error parsing header names [%.*s] [%.*s]\n", n1.len, n1.s,
				n2.len, n2.s);
		return -4;
	}

	if(hf1.type != HDR_OTHER_T) {
		if(hf1.type == hf2.type) {
			return 0;
		} else {
			return 2;
		}
	} else if(hf2.type != HDR_OTHER_T) {
		return 2;
	}
	return cmpi_str(&n1, &n2);
}

int cmp_str_params(str *s1, str *s2)
{
	param_t *pl1 = NULL;
	param_hooks_t phooks1;
	param_t *pit1 = NULL;
	param_t *pl2 = NULL;
	param_hooks_t phooks2;
	param_t *pit2 = NULL;
	int ret = 0;
	int n1 = 0;
	int n2 = 0;
	int found = 0;

	if(parse_params(s1, CLASS_ANY, &phooks1, &pl1) < 0)
		return -1;
	if(parse_params(s2, CLASS_ANY, &phooks2, &pl2) < 0) {
		free_params(pl1);
		return -1;
	}
	for(pit1 = pl1; pit1; pit1 = pit1->next)
		n1++;
	for(pit2 = pl2; pit2; pit2 = pit2->next)
		n2++;
	if(n1 != n2) {
		ret = 1;
		goto done;
	}
	for(pit1 = pl1; pit1; pit1 = pit1->next) {
		found = 0;
		for(pit2 = pl2; pit2; pit2 = pit2->next) {
			if(pit1->name.len == pit2->name.len
					&& strncasecmp(pit1->name.s, pit2->name.s, pit2->name.len)
							   == 0) {
				found = 1;
				if(pit1->body.len != pit2->body.len
						|| strncasecmp(
								   pit1->body.s, pit2->body.s, pit2->body.len)
								   != 0) {
					ret = 1;
					goto done;
				}
			}
		}
		if(!found) {
			ret = 1;
			goto done;
		}
	}
done:
	free_params(pl1);
	free_params(pl2);
	return ret;
}

/**
 * Compare SIP URI in light mode or as per RFC3261, 19.1.4
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_uri_mode(struct sip_uri *uri1, struct sip_uri *uri2, int cmode)
{
	if(uri1->type != uri2->type)
		return 1;
	/* quick check for length */
	if(uri1->user.len != uri2->user.len || uri1->host.len != uri2->host.len
			|| uri1->port.len != uri2->port.len
			|| uri1->passwd.len != uri2->passwd.len)
		return 1;
	if(cmp_str(&uri1->user, &uri2->user) != 0)
		return 1;
	if(cmp_str(&uri1->port, &uri2->port) != 0)
		return 1;
	if(cmp_str(&uri1->passwd, &uri2->passwd) != 0)
		return 1;
	if(cmpi_str(&uri1->host, &uri2->host) != 0)
		return 1;
	if(cmode == 1) {
		/* compare mode light - proto should be the same for match */
		if(uri1->proto == uri2->proto) {
			return 0;
		}
		return 1;
	}
	/* if no params, we are done */
	if(uri1->params.len == 0 && uri2->params.len == 0)
		return 0;
	/* user, ttl, method or maddr param present in only one URI - no match,
	 * regardless of other params in the URIs (RFC3261, 19.1.4) */
	if((uri1->user_param.len == 0) != (uri2->user_param.len == 0))
		return 1;
	if((uri1->ttl.len == 0) != (uri2->ttl.len == 0))
		return 1;
	if((uri1->method.len == 0) != (uri2->method.len == 0))
		return 1;
	if((uri1->maddr.len == 0) != (uri2->maddr.len == 0))
		return 1;
	return cmp_str_params(&uri1->params, &uri2->params);
}

/**
 * Compare SIP URI as per RFC3261, 19.1.4 (match also params)
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_uri(struct sip_uri *uri1, struct sip_uri *uri2)
{
	return cmp_uri_mode(uri1, uri2, 0);
}

/**
 * Compare SIP URI light - uri type, user, host, port and proto match
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_uri_light(struct sip_uri *uri1, struct sip_uri *uri2)
{
	return cmp_uri_mode(uri1, uri2, 1);
}

/**
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_uri_str(str *s1, str *s2)
{
	struct sip_uri uri1;
	struct sip_uri uri2;

	/* todo: parse uri and compare the parts */
	if(parse_uri(s1->s, s1->len, &uri1) != 0)
		return -1;
	if(parse_uri(s2->s, s2->len, &uri2) != 0)
		return -1;
	return cmp_uri(&uri1, &uri2);
}

/**
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_uri_light_str(str *s1, str *s2)
{
	struct sip_uri uri1;
	struct sip_uri uri2;

	/* todo: parse uri and compare the parts */
	if(parse_uri(s1->s, s1->len, &uri1) != 0)
		return -1;
	if(parse_uri(s2->s, s2->len, &uri2) != 0)
		return -1;
	return cmp_uri_light(&uri1, &uri2);
}

/**
 * Compare SIP AoR
 * - match user, host and port (if port missing, assume 5060)
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_aor(struct sip_uri *uri1, struct sip_uri *uri2)
{
	/* quick check for length */
	if(uri1->user.len != uri2->user.len || uri1->host.len != uri2->host.len)
		return 1;
	if(cmp_str(&uri1->user, &uri2->user) != 0)
		return 1;
	if(cmp_str(&uri1->port, &uri2->port) != 0) {
		if(((uri1->port.len != 0) ? uri1->port_no : SIP_PORT)
				!= ((uri2->port.len != 0) ? uri2->port_no : SIP_PORT))
			return 1;
	}
	if(cmpi_str(&uri1->host, &uri2->host) != 0)
		return 1;
	return 0;
}

/**
 * return:
 *	- 0: match
 *	- >0: no match
 *	- <0: error
 */
int cmp_aor_str(str *s1, str *s2)
{
	struct sip_uri uri1;
	struct sip_uri uri2;

	/* todo: parse uri and compare the parts */
	if(parse_uri(s1->s, s1->len, &uri1) != 0)
		return -1;
	if(parse_uri(s2->s, s2->len, &uri2) != 0)
		return -1;
	return cmp_aor(&uri1, &uri2);
}

#define SR_RE_MAX_MATCH 6

/*! \brief Replace in replacement tokens \\d with substrings of string pointed by
 * pmatch.
 */
int replace(regmatch_t *pmatch, char *string, char *replacement, str *result)
{
	int len, i, j, digit, size;

	len = strlen(replacement);
	j = 0;

	for(i = 0; i < len; i++) {
		if(replacement[i] == '\\') {
			if(i < len - 1) {
				if(isdigit((unsigned char)replacement[i + 1])) {
					digit = replacement[i + 1] - '0';
					if(digit < SR_RE_MAX_MATCH && pmatch[digit].rm_so != -1) {
						size = pmatch[digit].rm_eo - pmatch[digit].rm_so;
						if(size >= 0 && j + size < result->len) {
							memcpy(&(result->s[j]),
									string + pmatch[digit].rm_so, size);
							j = j + size;
						} else {
							return -1;
						}
					} else {
						return -2;
					}
					i = i + 1;
					continue;
				} else {
					i = i + 1;
				}
			} else {
				return -3;
			}
		}
		if(j + 1 < result->len) {
			result->s[j] = replacement[i];
			j = j + 1;
		} else {
			return -4;
		}
	}
	result->len = j;
	return 1;
}


/*! \brief Match pattern against string and store result in pmatch */
int reg_match(char *pattern, char *string, regmatch_t *pmatch)
{
	regex_t preg;

	if(regcomp(&preg, pattern, REG_EXTENDED | REG_NEWLINE)) {
		return -1;
	}
	if(preg.re_nsub > SR_RE_MAX_MATCH) {
		regfree(&preg);
		return -2;
	}
	if(regexec(&preg, string, SR_RE_MAX_MATCH, pmatch, 0)) {
		regfree(&preg);
		return -3;
	}
	regfree(&preg);
	return 0;
}


/*! \brief Match pattern against string and, if match succeeds, and replace string
 * with replacement substituting tokens \\d with matched substrings.
 */
int reg_replace(char *pattern, char *replacement, char *string, str *result)
{
	regmatch_t pmatch[SR_RE_MAX_MATCH];

	LM_DBG("pattern: '%s', replacement: '%s', string: '%s'\n", pattern,
			replacement, string);

	if(reg_match(pattern, string, &(pmatch[0]))) {
		return -1;
	}

	return replace(&pmatch[0], string, replacement, result);
}

/* Converts a hex character to its integer value */
char hex_to_char(char hex_code)
{
	return isdigit((unsigned char)hex_code)
				   ? hex_code - '0'
				   : tolower((unsigned char)hex_code) - 'a' + 10;
}

/* Converts an integer value to its hex character */
char char_to_hex(char char_code)
{
	static char hex[] = "0123456789abcdef";
	return hex[char_code & 15];
}

/*! \brief
 *  URL Encodes a string
 */
int urlencode(str *sin, str *sout)
{
	char *at, *p;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < 3 * sin->len + 1)
		return -1;

	at = sout->s;
	p = sin->s;

	while(p < sin->s + sin->len) {
		if(isalnum((unsigned char)(*p)) || *p == '-' || *p == '_' || *p == '.'
				|| *p == '~')
			*at++ = *p;
		else
			*at++ = '%', *at++ = char_to_hex((unsigned char)(*p) >> 4),
			*at++ = char_to_hex(*p & 15);
		p++;
	}

	*at = 0;
	sout->len = at - sout->s;
	LM_DBG("urlencoded string is <%s>\n", sout->s);

	return 0;
}

/*! \brief
 *  URL Decodes a string
 */
int urldecode(str *sin, str *sout)
{
	char *at;
	int i;

	if(sin == NULL || sout == NULL || sin->s == NULL || sout->s == NULL
			|| sin->len < 0 || sout->len < sin->len + 1)
		return -1;

	at = sout->s;
	for(i = 0; i < sin->len; i++) {
		if(sin->s[i] == '%') {
			if(i + 2 < sin->len) {
				*at++ = (((unsigned char)hex_to_char(sin->s[i + 1])) << 4)
						| (unsigned char)hex_to_char(sin->s[i + 2]);
				i += 2;
			}
		} else if(sin->s[i] == '+') {
			*at++ = ' ';
		} else {
			*at++ = sin->s[i];
		}
	}

	*at = 0;
	sout->len = at - sout->s;

	LM_DBG("urldecoded string is <%s>\n", sout->s);
	return 0;
}

/*! \brief
 *  escape input string to prepare it for use as json value
 */
void ksr_str_json_escape(str *s_in, str *s_out, int *emode)
{
	char *p1, *p2;
	int len = 0;
	char token;
	int i;

	s_out->len = 0;
	if(!s_in || !s_in->s) {
		s_out->s = strdup("");
		*emode = 1;
		return;
	}
	for(i = 0; i < s_in->len; i++) {
		switch(s_in->s[i]) {
			case '\"':
			case '\\':
			case '\b':
			case '\f':
			case '\n':
			case '\r':
			case '\t':
				len += 2;
				break;
			default:
				if((unsigned char)s_in->s[i] < 32) {
					len += 6;
				} else {
					len++;
				}
		}
	}
	if(len == s_in->len) {
		s_out->s = s_in->s;
		s_out->len = s_in->len;
		*emode = 0;
		return;
	}

	s_out->s = (char *)malloc(len + 2);
	if(!s_out->s) {
		return;
	}
	*emode = 1;

	p2 = s_out->s;
	p1 = s_in->s;
	while(p1 < s_in->s + s_in->len) {
		if((unsigned char)*p1 > 31 && *p1 != '\"' && *p1 != '\\') {
			*p2++ = *p1++;
		} else {
			*p2++ = '\\';
			switch(token = *p1++) {
				case '\\':
					*p2++ = '\\';
					break;
				case '\"':
					*p2++ = '\"';
					break;
				case '\b':
					*p2++ = 'b';
					break;
				case '\f':
					*p2++ = 'f';
					break;
				case '\n':
					*p2++ = 'n';
					break;
				case '\r':
					*p2++ = 'r';
					break;
				case '\t':
					*p2++ = 't';
					break;
				default:
					/* escape and print */
					snprintf(p2, 6, "u%04x", token);
					p2 += 5;
					break;
			}
		}
	}
	*p2++ = 0;
	s_out->len = len;
	return;
}
