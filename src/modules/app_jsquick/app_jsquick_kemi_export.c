/**
 * Copyright (C) 2016 Daniel-Constantin Mierla (asipto.com)
 * Copyright (C) 2026 Victor Adascalitei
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

#include <stdio.h>
#include <stdlib.h>

#include "../../core/dprint.h"

#include "app_jsquick_kemi_export.h"

static sr_kemi_t *_sr_kemi_jsquick_export_list[SR_KEMI_JSQUICK_EXPORT_SIZE] = {
		0};

/**
 *
 */
sr_kemi_t *sr_kemi_jsquick_export_get(int idx)
{
	if(idx < 0 || idx >= SR_KEMI_JSQUICK_EXPORT_SIZE)
		return NULL;
	return _sr_kemi_jsquick_export_list[idx];
}

/**
 * return the index associated with the kemi export, or -1 on error
 */
int sr_kemi_jsquick_export_associate(sr_kemi_t *ket)
{
	int i;
	for(i = 0; i < SR_KEMI_JSQUICK_EXPORT_SIZE; i++) {
		if(_sr_kemi_jsquick_export_list[i] == NULL) {
			_sr_kemi_jsquick_export_list[i] = ket;
			return i;
		}
		if(_sr_kemi_jsquick_export_list[i] == ket) {
			return i;
		}
	}
	LM_ERR("no more indexing slots\n");
	return -1;
}
