/**
 * Copyright (C) 2026 Daniel-Constantin Mierla (asipto.com)
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * This file is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * SIP start-line and header line ending checks.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef _PARSE_CRLF_H_
#define _PARSE_CRLF_H_

#include <strings.h>

/* identify SIP before validating the first line in the TCP framer */
static inline int sip_crlf_first_line_is_sip(const char *start, const char *end)
{
	const char *tail;
	const char *token;

	if(end - start >= 7 && strncasecmp(start, "SIP/2.0", 7) == 0) {
		return 1;
	}
	tail = end;
	while(tail > start
			&& (tail[-1] == '\n' || tail[-1] == '\r' || tail[-1] == ' '
					|| tail[-1] == '\t')) {
		tail--;
	}
	token = tail;
	while(token > start && token[-1] != ' ' && token[-1] != '\t') {
		token--;
	}
	return tail - token >= 7 && strncasecmp(token, "SIP/2.0", 7) == 0;
}

static inline int sip_crlf_next_valid(char previous, char current)
{
	return (previous == '\r') ? (current == '\n') : (current != '\n');
}

/* a parsed field must end in CRLF; interior CRLF must be a fold */
static inline int sip_crlf_span_valid(
		const char *begin, const char *next, const char *end, int allow_fold)
{
	const char *p;
	char previous;

	if(next == NULL || next < begin || next > end || next - begin < 2
			|| next[-2] != '\r' || next[-1] != '\n') {
		return 0;
	}
	previous = 0;
	for(p = begin; p < next; p++) {
		if(!sip_crlf_next_valid(previous, *p)) {
			return 0;
		}
		if(previous == '\r' && *p == '\n' && p + 1 < next
				&& (!allow_fold || (p[1] != ' ' && p[1] != '\t'))) {
			return 0;
		}
		previous = *p;
	}
	return 1;
}

#endif /* _PARSE_CRLF_H_ */
