/*
 * GRUU (RFC 5627) support for the IMS S-CSCF registrar
 *
 * Copyright (C) 2026 Alexandr Dubovikov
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

/*!
 * \file
 * \brief IMS S-CSCF registrar - GRUU (RFC 5627, 3GPP TS 24.229) handling
 *
 * A public GRUU is the public user identity with a "gr" URI parameter that
 * carries the instance ID of the UE (the "+sip.instance" Contact parameter),
 * escaped, or for an IMEI or MEID URN a name-based UUID derived from it
 * (3GPP TS 24.229 5.4.7A.2).
 *
 * A temporary GRUU is "sip:[<prefix>]<token>@<domain>;gr". The token is built without
 * keeping any state: it carries the public user identity and the CSeq of the
 * REGISTER, encrypted with AES-128-CBC, and a synthetic IV that is an
 * HMAC-SHA256 over public identity, instance ID, Call-ID, CSeq, and the
 * binding's creation time and first CSeq. A temporary GRUU is therefore
 * valid only for the registration (binding) that issued it (RFC 5627
 * sections 3.2, 5.3 and 5.4): all temporary GRUUs of that registration stay
 * valid while it remains registered, and become invalid once the binding is
 * removed or a new registration of the same contact starts, even with the
 * same Call-ID. Every REGISTER gets a new temporary GRUU.
 */

#ifndef IMS_REG_SCSCF_GRUU_H
#define IMS_REG_SCSCF_GRUU_H

#include "../../core/str.h"
#include "../../core/parser/msg_parser.h"
#include "../ims_usrloc_scscf/usrloc.h"

/*! \brief kind of GRUU found in a URI */
#define GRUU_NONE 0
#define GRUU_PUBLIC 1
#define GRUU_TEMPORARY 2

/*! \brief longest public user identity a temporary GRUU is built for */
#define GRUU_IMPU_MAX 255

/*! \brief longest instance ID GRUUs are assigned for */
#define GRUU_INSTANCE_MAX 256

/*! \brief longest temp_gruu_prefix */
#define GRUU_PREFIX_MAX 32

/*! \brief buffer size for a public or temporary GRUU: public identity,
 * ";gr=" and an escaped instance ID (3 bytes per character), ";sos" */
#define GRUU_URI_MAX (GRUU_IMPU_MAX + 8 + 3 * GRUU_INSTANCE_MAX + 8)

extern int reg_gruu_enabled;
extern str reg_gruu_secret;
extern str reg_temp_gruu_domain;
extern str reg_temp_gruu_prefix;
extern str reg_gruu_imei_namespace;

/*! \brief derive the GRUU keys; called from mod_init */
int gruu_init(void);

/*! \brief 1 if the request lists "gruu" in a Supported header, 0 if not
 * The request must have been parsed up to the end of the header. Safe to
 * call on a request cloned to shared memory: nothing is stored in it. */
int gruu_requested(struct sip_msg *msg);

/*! \brief the instance ID of a contact, without quotes and angle brackets
 * \return 0 if the contact has an instance ID, -1 if not */
int gruu_contact_instance(ucontact_t *c, str *instance);

/*! \brief 1 if the contact URI has the "sos" parameter of an emergency
 * registration */
int gruu_contact_is_sos(ucontact_t *c);

/*! \brief 1 if impu is a SIP URI, the only kind of URI a GRUU is built of */
int gruu_impu_allowed(str *impu);

/*! \brief the SIP URI public identity the GRUUs of record r are built of
 * (3GPP TS 24.229 5.4.7A.2, 5.4.7A.3 and 5.4.2.1.2): the identity itself;
 * for a tel URI its alias SIP URI; for the 200 OK to REGISTER (reply set)
 * of a barred identity the default public identity. Called with the domain
 * of r locked.
 * \return 0 and the identity in impu, or -1 if there is none */
int gruu_impu_for(impurecord_t *r, int reply, str *impu);

/*! \brief the value of the "gr" parameter for an instance ID (3GPP TS
 * 24.229 5.4.7A.2): a name-based UUID URN for an IMEI or MEID URN when
 * gruu_imei_namespace is set, otherwise the instance ID, escaped
 * \return the length printed into buf, or -1 */
int gruu_gr_value(str *instance, char *buf, int max);

/*! \brief print the public GRUU "<impu>;gr=<value>[;sos]" into buf
 * \return the length printed, or -1 if it does not fit */
int gruu_print_public(char *buf, int max, str *impu, str *instance, int sos);

/*! \brief rebuild the public user identity from a public GRUU Request-URI:
 * scheme:user@host and all URI parameters except "gr" and "sos"
 * \return 0 and the identity in impu (in buf), or -1 */
int gruu_public_impu(
		struct sip_uri *puri, str *ruri, char *buf, int max, str *impu);

/*! \brief print a temporary GRUU of contact c for impu into buf
 * \return the length printed, or -1 on error */
int gruu_print_temp(
		char *buf, int max, str *impu, str *instance, ucontact_t *c);

/*! \brief kind of GRUU in a parsed URI (GRUU_NONE, GRUU_PUBLIC or
 * GRUU_TEMPORARY) */
int gruu_uri_type(struct sip_uri *puri);

/*! \brief opaque result of decoding a temporary GRUU */
typedef struct gruu_temp
{
	str impu; /*!< public user identity, in the buffer below */
	unsigned int cseq;
	unsigned char iv[16];
	char impu_buf[GRUU_IMPU_MAX + 16];
} gruu_temp_t;

/*! \brief decode the user part of a temporary GRUU
 * \return 0 on success, -1 if this is not one of our temporary GRUUs */
int gruu_temp_decode(str *user, gruu_temp_t *t);

/*! \brief 1 if contact c is the binding temporary GRUU t was issued for */
int gruu_temp_match(gruu_temp_t *t, str *instance, ucontact_t *c);

/*! \brief 1 if contact c is the binding the "gr" value of a public GRUU
 * targets */
int gruu_public_match(str *gr, ucontact_t *c);

/*! \brief 1 if uri (a URI or name-addr) is a public or temporary GRUU of
 * contact c; given to ims_usrloc_scscf to link dialogs to bindings */
int gruu_uri_match(str *uri, ucontact_t *c);

#endif /* IMS_REG_SCSCF_GRUU_H */
