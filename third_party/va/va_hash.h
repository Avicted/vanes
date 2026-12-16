// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_hash.h: non-cryptographic hash functions. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_HASH_IMPLEMENTATION
//          #include "va_hash.h"
//
//    - Everywhere else, include "va_hash.h" for the declarations.
//
//    Functions:
//    - va_hash_fnv1a32 / va_hash_fnv1a64: FNV-1a, the published algorithm (stable, easy to
//      reproduce in other languages, e.g. for file formats). Slow on long inputs.
//    - va_hash_bytes: a fast seeded 64-bit hash for hash tables, 8 bytes per step.
//    - va_hash_u64: a bijective 64-bit integer mixer (the splitmix64 finalizer).
//    - va_hash_combine: fold one hash into another (for struct keys).
//
//    The results depend only on the input bytes and the seed: not on the host's endianness,
//    word size or the alignment of the input, so they can be stored and compared across
//    machines. They are NOT cryptographic and NOT collision resistant against an attacker;
//    do not use them for untrusted keys without a secret seed, or for security.
//
//    Configuration macros: none (the library does not allocate or use the C library beyond
//    <stddef.h> and <stdint.h>).
//
//    Errors: none. A zero length with a NULL pointer is valid and hashes the empty input.
//
//    Memory: none.
//
//    Thread Safety: every function is pure, so all of them are thread-safe.
//
//    Portability: C99, C++11; 32-bit and 64-bit; any endianness.

#ifndef VA_HASH_H
#define VA_HASH_H

#define VA_HASH_VERSION_MAJOR 0
#define VA_HASH_VERSION_MINOR 1
#define VA_HASH_VERSION_PATCH 0
#define VA_HASH_VERSION		  "0.1.0"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

	/* FNV-1a over the bytes of data[0..len). */
	uint32_t
	va_hash_fnv1a32(const void *data, size_t len);
	uint64_t
	va_hash_fnv1a64(const void *data, size_t len);

	/* Fast seeded hash of data[0..len). Different seeds give unrelated results. */
	uint64_t
	va_hash_bytes(const void *data, size_t len, uint64_t seed);

	/* Mixes the bits of x so that every output bit depends on every input bit. A bijection, so
	 * distinct inputs never collide; 0 does not map to 0. */
	uint64_t
	va_hash_u64(uint64_t x);

	/* Folds v into the running hash h; order matters: combine(combine(s, a), b) differs from
	 * combine(combine(s, b), a). Start from any seed. */
	uint64_t
	va_hash_combine(uint64_t h, uint64_t v);

#ifdef __cplusplus
}
#endif

#endif // VA_HASH_H

// ================== IMPLEMENTATION ==================
#ifdef VA_HASH_IMPLEMENTATION
#ifndef VA_HASH_IMPLEMENTED
#define VA_HASH_IMPLEMENTED

#define VA_HASH__P1 0x9E3779B185EBCA87ULL
#define VA_HASH__P2 0xC2B2AE3D27D4EB4FULL
#define VA_HASH__P3 0x165667B19E3779F9ULL

static uint64_t
va_hash__rotl(uint64_t x, unsigned r)
{
	return (x << r) | (x >> (64u - r));
}

// Little-endian reads built from bytes: identical on every host, and the compiler folds them
// into a single load where the host allows it.
static uint64_t
va_hash__read64(const unsigned char *p)
{
	uint64_t v = 0;
	for (unsigned i = 0; i < 8; i++)
	{
		v |= (uint64_t)p[i] << (8u * i);
	}
	return v;
}

static uint64_t
va_hash__round(uint64_t h, uint64_t k)
{
	k *= VA_HASH__P2;
	k = va_hash__rotl(k, 31);
	k *= VA_HASH__P1;
	h ^= k;
	return va_hash__rotl(h, 27) * VA_HASH__P1 + VA_HASH__P3;
}

uint32_t
va_hash_fnv1a32(const void *data, size_t len)
{
	const unsigned char *p = (const unsigned char *)data;
	uint32_t h = 0x811C9DC5u;
	for (size_t i = 0; i < len; i++)
	{
		h ^= p[i];
		h *= 0x01000193u;
	}
	return h;
}

uint64_t
va_hash_fnv1a64(const void *data, size_t len)
{
	const unsigned char *p = (const unsigned char *)data;
	uint64_t h = 0xCBF29CE484222325ULL;
	for (size_t i = 0; i < len; i++)
	{
		h ^= p[i];
		h *= 0x100000001B3ULL;
	}
	return h;
}

uint64_t
va_hash_u64(uint64_t x)
{
	x += 0x9E3779B97F4A7C15ULL;
	x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
	x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
	return x ^ (x >> 31);
}

uint64_t
va_hash_combine(uint64_t h, uint64_t v)
{
	return va_hash_u64(h ^ (va_hash__rotl(v, 23) + VA_HASH__P3)) + v;
}

uint64_t
va_hash_bytes(const void *data, size_t len, uint64_t seed)
{
	const unsigned char *p = (const unsigned char *)data;
	// The length goes in as a uint64_t so 32- and 64-bit hosts agree for every length they share.
	uint64_t h = seed ^ ((uint64_t)len * VA_HASH__P2) ^ VA_HASH__P3;
	size_t i = 0;
	for (; len - i >= 8; i += 8)
	{
		h = va_hash__round(h, va_hash__read64(p + i));
	}
	if (i < len)
	{
		uint64_t tail = 0;
		for (unsigned s = 0; i < len; i++, s += 8)
		{
			tail |= (uint64_t)p[i] << s;
		}
		h = va_hash__round(h, tail);
	}
	// Final avalanche.
	h ^= h >> 33;
	h *= VA_HASH__P2;
	h ^= h >> 29;
	h *= VA_HASH__P3;
	h ^= h >> 32;
	return h;
}

#endif // VA_HASH_IMPLEMENTED
#endif // VA_HASH_IMPLEMENTATION
