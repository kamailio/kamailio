/*
 * siprec module
 *
 * Copyright (C) 2026 Torrey Searle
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
 */

/**
 * \file
 * \brief siprec :: recording metadata (RFC 7865)
 * \ingroup siprec
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* getentropy() in <sys/random.h>: glibc >= 2.25, musl, FreeBSD, macOS */
#if defined(__linux__) && defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 25)
#define SIPREC_HAVE_GETENTROPY 1
#endif
#elif defined(__linux__) || defined(__FreeBSD__) || defined(__APPLE__)
#define SIPREC_HAVE_GETENTROPY 1
#endif
#ifdef SIPREC_HAVE_GETENTROPY
#include <sys/random.h>
#endif

#include <libxml/parser.h>
#include <libxml/tree.h>

#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/ut.h"
#include "../../core/rand/kam_rand.h"
#include "siprec_metadata.h"

#define SIPREC_NS "urn:ietf:params:xml:ns:recording:1"

void siprec_uuid(char out[SIPREC_UUID_LEN + 1])
{
	unsigned char r[16];
	int i;
	int done = 0;

#ifdef SIPREC_HAVE_GETENTROPY
	done = (getentropy(r, sizeof(r)) == 0);
#endif
	if(!done) {
		for(i = 0; i < 16; i++)
			r[i] = (unsigned char)(kam_rand() >> 8);
	}
	r[6] = (r[6] & 0x0f) | 0x40; /* version 4 */
	r[8] = (r[8] & 0x3f) | 0x80; /* RFC 4122 variant */

	snprintf(out, SIPREC_UUID_LEN + 1,
			"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-"
			"%02x%02x%02x%02x%02x%02x",
			r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10],
			r[11], r[12], r[13], r[14], r[15]);
}


/* add an element, with an optional text content */
static xmlNodePtr siprec_add(
		xmlNodePtr parent, const char *name, const char *text)
{
	return xmlNewTextChild(parent, parent->ns, BAD_CAST name, BAD_CAST text);
}


/* NUL terminated copy of a value for the document, which has to be UTF-8 */
static char *siprec_text(str *value, const char *fallback)
{
	char *s;
	int len;

	len = value->len;
	s = pkg_malloc(len + strlen(fallback) + 1);
	if(s == NULL) {
		PKG_MEM_ERROR;
		return NULL;
	}
	memcpy(s, value->s, len);
	s[len] = '\0';
	if(len == 0 || !xmlCheckUTF8(BAD_CAST s))
		strcpy(s, fallback);
	return s;
}


/*
 * Parse an XML block given by the script into an element. The block may also
 * be the element itself, then its content and attributes are taken over.
 */
static int siprec_add_block(xmlNodePtr node, str *block)
{
	xmlNodePtr list = NULL;
	xmlNodePtr first, it, child, next;
	xmlAttrPtr attr;
	xmlChar *value;
	char *s = block->s;
	int len = block->len;
	char *end;
	int elements;

	/* an XML declaration cannot appear inside of the document */
	while(len > 0 && strchr(" \t\r\n", *s)) {
		s++;
		len--;
	}
	if(len > 5 && memcmp(s, "<?xml", 5) == 0) {
		end = memchr(s, '>', len);
		if(end != NULL) {
			len -= end + 1 - s;
			s = end + 1;
		}
	}
	if(len <= 0)
		return 0;

	if(xmlParseInNodeContext(node, s, len,
			   XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING, &list)
					!= XML_ERR_OK
			|| list == NULL) {
		LM_ERR("invalid XML block for <%s> [%.*s]\n", node->name, block->len,
				block->s);
		if(list != NULL)
			xmlFreeNodeList(list);
		return -1;
	}
	xmlAddChildList(node, list);

	first = NULL;
	elements = 0;
	for(it = node->children; it != NULL; it = it->next) {
		if(it->type == XML_ELEMENT_NODE) {
			elements++;
			if(first == NULL)
				first = it;
		}
	}
	if(elements != 1 || !xmlStrEqual(first->name, node->name))
		return 0;

	for(attr = first->properties; attr != NULL; attr = attr->next) {
		value = xmlNodeListGetString(node->doc, attr->children, 1);
		if(value != NULL) {
			xmlSetProp(node, attr->name, value);
			xmlFree(value);
		}
	}
	for(child = first->children; child != NULL; child = next) {
		next = child->next;
		xmlUnlinkNode(child);
		xmlAddChild(node, child);
	}
	xmlUnlinkNode(first);
	/* the content must not refer to namespaces declared by the wrapper */
	xmlReconciliateNs(node->doc, node);
	xmlFreeNode(first);
	return 0;
}


static int siprec_add_participant(
		xmlNodePtr root, siprec_party_t *party, char *id, int idsize)
{
	xmlNodePtr participant, nameid;
	xmlChar *given;
	char uuid[SIPREC_UUID_LEN + 1];
	char *aor = NULL;
	char *name = NULL;
	int ret = -1;

	participant = siprec_add(root, "participant", NULL);
	if(participant == NULL)
		return -1;

	if(party->block.len > 0) {
		if(siprec_add_block(participant, &party->block) < 0)
			return -1;
	} else {
		aor = siprec_text(&party->aor, "sip:unknown@invalid");
		name = siprec_text(&party->display, "Unknown");
		if(aor == NULL || name == NULL)
			goto done;
		nameid = siprec_add(participant, "nameID", NULL);
		if(nameid == NULL)
			goto done;
		xmlNewProp(nameid, BAD_CAST "aor", BAD_CAST aor);
		siprec_add(nameid, "name", name);
	}

	/* keep the participant_id of the block, the associations refer to it */
	given = xmlGetProp(participant, BAD_CAST "participant_id");
	if(given != NULL) {
		snprintf(id, idsize, "%s", (char *)given);
		xmlFree(given);
	} else {
		siprec_uuid(uuid);
		snprintf(id, idsize, "%s", uuid);
		xmlNewProp(participant, BAD_CAST "participant_id", BAD_CAST id);
	}
	ret = 0;

done:
	if(aor != NULL)
		pkg_free(aor);
	if(name != NULL)
		pkg_free(name);
	return ret;
}


int siprec_build_metadata(str *callid, str *id, siprec_party_t parties[2],
		str *extensiondata, struct rtpengine_streams *streams, str *out)
{
	xmlDocPtr doc = NULL;
	xmlNodePtr root, session, node, assoc;
	xmlNsPtr ns;
	xmlChar *mem = NULL;
	char random_id[SIPREC_UUID_LEN + 1];
	char *session_id = NULL;
	char stream_ids[RTP_SUBSCRIBE_MAX_STREAMS][SIPREC_UUID_LEN + 1];
	char participant_ids[2][128];
	char label[INT2STR_MAX_LEN + 2];
	char now[32];
	char *scallid = NULL;
	struct tm tm;
	time_t t;
	int len = 0;
	int p, i;
	int ret = -1;

	doc = xmlNewDoc(BAD_CAST "1.0");
	if(doc == NULL)
		goto error;
	root = xmlNewNode(NULL, BAD_CAST "recording");
	if(root == NULL)
		goto error;
	xmlDocSetRootElement(doc, root);
	ns = xmlNewNs(root, BAD_CAST SIPREC_NS, NULL);
	xmlSetNs(root, ns);

	siprec_add(root, "dataMode", "complete");

	siprec_uuid(random_id);
	session_id = siprec_text(id, random_id);
	session = siprec_add(root, "session", NULL);
	scallid = siprec_text(callid, "unknown");
	if(session == NULL || scallid == NULL || session_id == NULL)
		goto error;
	xmlNewProp(session, BAD_CAST "session_id", BAD_CAST session_id);
	siprec_add(session, "sipSessionID", scallid);

	for(p = SIPREC_CALLER; p <= SIPREC_CALLEE; p++) {
		if(siprec_add_participant(root, &parties[p], participant_ids[p],
				   sizeof(participant_ids[p]))
				< 0)
			goto error;
	}

	for(i = 0; i < streams->count; i++) {
		siprec_uuid(stream_ids[i]);
		node = siprec_add(root, "stream", NULL);
		if(node == NULL)
			goto error;
		xmlNewProp(node, BAD_CAST "stream_id", BAD_CAST stream_ids[i]);
		snprintf(label, sizeof(label), "%d", streams->streams[i].label);
		siprec_add(node, "label", label);
	}

	t = time(NULL);
	if(gmtime_r(&t, &tm) == NULL
			|| strftime(now, sizeof(now), "%Y-%m-%dT%H:%M:%SZ", &tm) == 0)
		goto error;
	for(p = SIPREC_CALLER; p <= SIPREC_CALLEE; p++) {
		assoc = siprec_add(root, "participantsessionassoc", NULL);
		if(assoc == NULL)
			goto error;
		xmlNewProp(
				assoc, BAD_CAST "participant_id", BAD_CAST participant_ids[p]);
		xmlNewProp(assoc, BAD_CAST "session_id", BAD_CAST session_id);
		siprec_add(assoc, "associate-time", now);
	}

	/* each participant sends its streams and receives the other ones */
	for(p = SIPREC_CALLER; p <= SIPREC_CALLEE; p++) {
		assoc = siprec_add(root, "participantstreamassoc", NULL);
		if(assoc == NULL)
			goto error;
		xmlNewProp(
				assoc, BAD_CAST "participant_id", BAD_CAST participant_ids[p]);
		for(i = 0; i < streams->count; i++) {
			if(streams->streams[i].leg == p)
				siprec_add(assoc, "send", stream_ids[i]);
		}
		for(i = 0; i < streams->count; i++) {
			if(streams->streams[i].leg != p)
				siprec_add(assoc, "recv", stream_ids[i]);
		}
	}

	if(extensiondata->len > 0) {
		node = siprec_add(root, "extensiondata", NULL);
		if(node == NULL || siprec_add_block(node, extensiondata) < 0)
			goto error;
	}

	xmlDocDumpMemoryEnc(doc, &mem, &len, "UTF-8");
	if(mem == NULL || len <= 0)
		goto error;
	out->s = (char *)mem;
	out->len = len;
	ret = 0;
	goto done;

error:
	LM_ERR("failed to build the recording metadata\n");
done:
	if(scallid != NULL)
		pkg_free(scallid);
	if(session_id != NULL)
		pkg_free(session_id);
	if(doc != NULL)
		xmlFreeDoc(doc);
	return ret;
}
