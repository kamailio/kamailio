/*
 * Standalone test for the core connection URL masker
 * (src/core/url_mask.h).
 *
 * Compile with: gcc -Wall -o url_mask_test url_mask_test.c
 * Run: ./url_mask_test -- exits 0 when every case passes.
 */

#include <stdio.h>
#include <string.h>

#include "../../../src/core/url_mask.h"

static int failures = 0;

static void check(const char *input, const char *expected)
{
	char buf[1024];
	int len = url_mask_password(input, (int)strlen(input), buf, sizeof(buf));

	if(len < 0 || strcmp(buf, expected) != 0) {
		printf("FAIL: '%s' -> '%s', expected '%s'\n", input,
				len < 0 ? "<buffer too small>" : buf, expected);
		failures++;
	} else {
		printf("ok:   '%s' -> '%s'\n", input, buf);
	}
}

int main(void)
{
	char small[16];

	/* plain URL with a password */
	check("postgres://kamailio:secret@127.0.0.1:5432/kamailio",
			"postgres://kamailio:xxxx@127.0.0.1:5432/kamailio");
	/* no password at all: byte-identical */
	check("postgres://kamailio@127.0.0.1:5432/kamailio",
			"postgres://kamailio@127.0.0.1:5432/kamailio");
	/* no userinfo: byte-identical */
	check("postgres://127.0.0.1:5432/kamailio",
			"postgres://127.0.0.1:5432/kamailio");
	/* username only is the same as no password */
	check("mysql://kamailio@localhost/kamailio",
			"mysql://kamailio@localhost/kamailio");
	/* empty password: nothing to mask */
	check("mysql://kamailio:@localhost/kamailio",
			"mysql://kamailio:@localhost/kamailio");
	/* '@' inside the password: masked up to the last '@' */
	check("nats://user1:p@ss1@127.0.0.1:4222",
			"nats://user1:xxxx@127.0.0.1:4222");
	/* IPv6 host */
	check("postgres://kamailio:secret@[2001:db8::1]:5432/kamailio",
			"postgres://kamailio:xxxx@[2001:db8::1]:5432/kamailio");
	/* query parameters stay readable */
	check("postgres://kamailio:secret@db.example.com/kamailio?sslmode=require",
			"postgres://kamailio:xxxx@db.example.com/kamailio?sslmode=require");
	/* my.cnf group form carries no credentials: byte-identical */
	check("mysql://[client]/kamailio", "mysql://[client]/kamailio");
	/* cluster URL carries no credentials: byte-identical */
	check("cluster://kamailio", "cluster://kamailio");
	/* malformed input without a scheme separator: byte-identical */
	check("kamailio:secret@localhost", "kamailio:secret@localhost");
	/* a string that carries nothing at all */
	check("", "");

	/* a buffer too small is an error, never a truncated leak */
	if(url_mask_password("postgres://kamailio:secret@127.0.0.1:5432/kamailio",
			   47, small, sizeof(small))
			!= -1) {
		printf("FAIL: small buffer was not reported as an error\n");
		failures++;
	} else {
		printf("ok:   small buffer reported as an error\n");
	}

	if(failures != 0) {
		printf("%d case(s) failed\n", failures);
		return 1;
	}
	printf("all cases passed\n");
	return 0;
}
