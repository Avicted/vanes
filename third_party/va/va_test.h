// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_test.h: a small unit-test harness with no dependencies. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_TEST_IMPLEMENTATION
//          #include "va_test.h"
//
//    - A test is a `void fn(va_test_t *t)`. List the tests and run them from main:
//
//          static void test_add(va_test_t *t) { VA_TEST_INT_EQ(t, 1 + 1, 2); }
//
//          int main(void)
//          {
//              const va_test_case_t cases[] = {VA_TEST_CASE(test_add)};
//              return VA_TEST_RUN(cases);
//          }
//
//    Assertions (all take the context `t` first; each evaluates its arguments once):
//    - VA_TEST_TRUE / VA_TEST_FALSE (cond)
//    - VA_TEST_INT_EQ (a, b): compared as long long, both values are printed on failure
//    - VA_TEST_PTR_EQ (a, b), VA_TEST_NULL (p), VA_TEST_NOT_NULL (p)
//    - VA_TEST_STR_EQ (a, b): NULL-safe (two NULLs are equal)
//    - VA_TEST_MEM_EQ (a, b, n): reports the first differing offset
//
//    A failed assertion prints file:line and the values, marks the test as failed and returns from
//    the function it is in, so a test never carries on with a broken premise. Inside a helper
//    function that takes `t`, the helper returns and the calling test is still marked failed (it
//    keeps going, so check `t->failed` in the caller if that matters). Use the assertions only in
//    functions that return void.
//
//    There is no setjmp, no global state and no allocation, so it works on any target that has
//    <stdio.h>, including freestanding-ish embedded ports.
//
//    Configuration macros:
//    - VA_TEST_PRINTF(...): where the report goes. Defaults to printf. It is called with a
//      printf format string.
//
//    Errors: va_test_run returns 0 when every test passed, 1 otherwise. This is the one library
//    in the set that prints, because reporting is its job.
//
//    Memory: none.
//
//    Thread Safety: a va_test_t belongs to one test at a time; do not share it between threads.
//
//    Portability: C99, C++11; 32-bit and 64-bit.

#ifndef VA_TEST_H
#define VA_TEST_H

#define VA_TEST_VERSION_MAJOR 0
#define VA_TEST_VERSION_MINOR 1
#define VA_TEST_VERSION_PATCH 0
#define VA_TEST_VERSION		  "0.1.0"

#include <stddef.h>
#include <string.h>

#ifndef VA_TEST_PRINTF
#include <stdio.h>
#define VA_TEST_PRINTF printf
#endif

#if defined(__GNUC__) || defined(__clang__)
#if defined(__MINGW32__) && !defined(__clang__)
#define VA_TEST__PRINTF(fmt, args) __attribute__((format(gnu_printf, fmt, args)))
#else
#define VA_TEST__PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#endif
#else
#define VA_TEST__PRINTF(fmt, args)
#endif

#ifdef __cplusplus
extern "C"
{
#endif

	/* The state of the running test. Tests receive it and pass it to the assertions. */
	typedef struct va_test_s
	{
		const char *name;	  /* the running test */
		int failed;			  /* non-zero once any assertion of this test has failed */
		unsigned long checks; /* assertions evaluated by this test */
	} va_test_t;

	typedef struct va_test_case_s
	{
		const char *name;
		void (*fn)(va_test_t *t);
	} va_test_case_t;

/* One entry of a case list: VA_TEST_CASE(test_foo) */
#define VA_TEST_CASE(fn) {#fn, fn}

	/* Runs cases[0..n), printing one line per test and a summary. Returns 0 if all passed. */
	int
	va_test_run(const va_test_case_t *cases, size_t n);

/* Runs a case array declared in the same scope. */
#define VA_TEST_RUN(cases) va_test_run((cases), sizeof(cases) / sizeof((cases)[0]))

	/* Used by the assertions: records a failure and prints "file:line: message". */
	void
	va_test_fail(va_test_t *t, const char *file, int line, const char *fmt, ...) VA_TEST__PRINTF(4, 5);

#ifdef __cplusplus
}
#endif

#define VA_TEST__CHECK(t) ((t)->checks++)

#define VA_TEST_TRUE(t, cond)                                                                                          \
	do                                                                                                                 \
	{                                                                                                                  \
		VA_TEST__CHECK(t);                                                                                             \
		if (!(cond))                                                                                                   \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "expected true: %s", #cond);                                         \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_FALSE(t, cond)                                                                                         \
	do                                                                                                                 \
	{                                                                                                                  \
		VA_TEST__CHECK(t);                                                                                             \
		if (cond)                                                                                                      \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "expected false: %s", #cond);                                        \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_INT_EQ(t, a, b)                                                                                        \
	do                                                                                                                 \
	{                                                                                                                  \
		const long long va_test__a = (long long)(a);                                                                   \
		const long long va_test__b = (long long)(b);                                                                   \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__a != va_test__b)                                                                                  \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "%s == %s: %lld != %lld", #a, #b, va_test__a, va_test__b);           \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_PTR_EQ(t, a, b)                                                                                        \
	do                                                                                                                 \
	{                                                                                                                  \
		const void *va_test__a = (const void *)(a);                                                                    \
		const void *va_test__b = (const void *)(b);                                                                    \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__a != va_test__b)                                                                                  \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "%s == %s: %p != %p", #a, #b, va_test__a, va_test__b);               \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_NULL(t, p)                                                                                             \
	do                                                                                                                 \
	{                                                                                                                  \
		const void *va_test__p = (const void *)(p);                                                                    \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__p != NULL)                                                                                        \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "expected NULL: %s is %p", #p, va_test__p);                          \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_NOT_NULL(t, p)                                                                                         \
	do                                                                                                                 \
	{                                                                                                                  \
		const void *va_test__p = (const void *)(p);                                                                    \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__p == NULL)                                                                                        \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "expected non-NULL: %s", #p);                                        \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_STR_EQ(t, a, b)                                                                                        \
	do                                                                                                                 \
	{                                                                                                                  \
		const char *va_test__a = (a);                                                                                  \
		const char *va_test__b = (b);                                                                                  \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__a != va_test__b && (va_test__a == NULL || va_test__b == NULL || strcmp(va_test__a, va_test__b)))  \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "%s == %s: \"%s\" != \"%s\"", #a, #b,                                \
						 va_test__a ? va_test__a : "(null)", va_test__b ? va_test__b : "(null)");                      \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#define VA_TEST_MEM_EQ(t, a, b, n)                                                                                     \
	do                                                                                                                 \
	{                                                                                                                  \
		const unsigned char *va_test__a = (const unsigned char *)(a);                                                  \
		const unsigned char *va_test__b = (const unsigned char *)(b);                                                  \
		const size_t va_test__n = (size_t)(n);                                                                         \
		size_t va_test__i = 0;                                                                                         \
		VA_TEST__CHECK(t);                                                                                             \
		if (va_test__n > 0 && (va_test__a == NULL || va_test__b == NULL))                                              \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "%s == %s: NULL buffer", #a, #b);                                    \
			return;                                                                                                    \
		}                                                                                                              \
		while (va_test__i < va_test__n && va_test__a[va_test__i] == va_test__b[va_test__i])                            \
		{                                                                                                              \
			va_test__i++;                                                                                              \
		}                                                                                                              \
		if (va_test__i < va_test__n)                                                                                   \
		{                                                                                                              \
			va_test_fail((t), __FILE__, __LINE__, "%s == %s: differ at byte %lu (0x%02x != 0x%02x)", #a, #b,           \
						 (unsigned long)va_test__i, (unsigned)va_test__a[va_test__i],                                  \
						 (unsigned)va_test__b[va_test__i]);                                                            \
			return;                                                                                                    \
		}                                                                                                              \
	} while (0)

#endif // VA_TEST_H

// ================== IMPLEMENTATION ==================
#ifdef VA_TEST_IMPLEMENTATION
#ifndef VA_TEST_IMPLEMENTED
#define VA_TEST_IMPLEMENTED

#include <stdarg.h>
#include <stdio.h>

void
va_test_fail(va_test_t *t, const char *file, int line, const char *fmt, ...)
{
	char msg[512];
	va_list ap;

	va_start(ap, fmt);
	(void)vsnprintf(msg, sizeof msg, fmt, ap);
	va_end(ap);

	if (t != NULL)
	{
		t->failed = 1;
	}
	VA_TEST_PRINTF("%s:%d: %s\n", file, line, msg);
}

int
va_test_run(const va_test_case_t *cases, size_t n)
{
	size_t failed = 0;

	for (size_t i = 0; i < n; i++)
	{
		va_test_t t;
		t.name = cases[i].name;
		t.failed = 0;
		t.checks = 0;

		VA_TEST_PRINTF("[ RUN      ] %s\n", t.name);
		cases[i].fn(&t);
		if (t.failed)
		{
			failed++;
			VA_TEST_PRINTF("[  FAILED  ] %s\n", t.name);
		}
		else
		{
			VA_TEST_PRINTF("[       OK ] %s (%lu checks)\n", t.name, t.checks);
		}
	}

	VA_TEST_PRINTF("%lu tests, %lu passed, %lu failed\n", (unsigned long)n, (unsigned long)(n - failed),
				   (unsigned long)failed);
	return failed != 0;
}

#endif // VA_TEST_IMPLEMENTED
#endif // VA_TEST_IMPLEMENTATION
