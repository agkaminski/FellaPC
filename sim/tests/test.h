/* FellaPC simulator - minimal test helpers */

#ifndef FELLASIM_TEST_H_
#define FELLASIM_TEST_H_

#include <stdio.h>

static int test_failed;

#define CHECK_EQ(value, expected) do { \
		long long value_ = (long long)(value), expected_ = (long long)(expected); \
		if (value_ != expected_) { \
			fprintf(stderr, "%s:%d: %s is %lld (0x%llx), expected %lld (0x%llx)\n", \
				__FILE__, __LINE__, #value, value_, value_, expected_, expected_); \
			test_failed = 1; \
		} \
	} while (0)

#endif /* FELLASIM_TEST_H_ */
