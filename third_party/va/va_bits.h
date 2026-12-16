// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_bits.h: bit operations, byte order, bit fields and a bitset. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_BITS_IMPLEMENTATION
//          #include "va_bits.h"
//
//    - Everywhere else, include "va_bits.h" for the declarations.
//
//    Everything except the bitset is a `static inline` function in the public part: it needs no
//    implementation and compiles to the machine instruction where the compiler has one (GCC and
//    Clang builtins, MSVC intrinsics) and to portable C everywhere else.
//
//    Bit operations (`32` and `64` variants, on uint32_t and uint64_t):
//    - va_bits_popcount: number of set bits.
//    - va_bits_clz / va_bits_ctz: leading / trailing zero bits. Both return the width (32 or 64)
//      for 0, unlike the compiler builtins.
//    - va_bits_rotl / va_bits_rotr: rotate. The count is taken modulo the width, so any count is
//      defined (0 included).
//    - va_bits_is_pow2: true for 1, 2, 4, ...; false for 0.
//    - va_bits_next_pow2: the smallest power of two >= x (1 for 0); 0 if it does not fit.
//    - va_bits_log2: floor(log2(x)); x must not be 0.
//
//    Byte order:
//    - va_bits_bswap16 / 32 / 64: reverse the bytes of a value.
//    - va_bits_load_le / load_be / store_le / store_be (`16`, `32`, `64`): read or write an
//      integer at a byte pointer in a fixed byte order. The pointer needs no alignment and the
//      result does not depend on the host's endianness.
//
//    Bit fields (on uint64_t; bit 0 is the least significant):
//    - va_bits_mask64(width): the low `width` bits set, width 0..64.
//    - va_bits_extract64(x, pos, width): the `width` bits of x starting at bit `pos`.
//    - va_bits_insert64(x, pos, width, value): x with that field replaced by the low `width`
//      bits of value. pos + width must not exceed 64.
//    - va_bits_test64 / set64 / clear64 / toggle64(x, bit): one bit, bit 0..63. The set, clear
//      and toggle forms take and return the value.
//
//    Bitset (va_bits_set_t): a growable array of bits stored in 64-bit words.
//    - va_bits_set_init(s): an empty set; it holds no memory until va_bits_set_resize.
//    - va_bits_set_resize(s, nbits): the set holds bits 0..nbits-1. New bits are 0. Growing
//      allocates exactly the words needed (call it with the final size, not once per bit);
//      shrinking keeps the memory, never fails and clears the dropped bits, so growing again
//      sees zeros. `s->nbits` is the current size.
//    - va_bits_set_put / unset / flip(s, i): set, clear or toggle bit i. va_bits_set_get(s, i)
//      reads it. i must be < nbits.
//    - va_bits_set_fill(s) sets every bit, va_bits_set_clear(s) clears every bit,
//      va_bits_set_count(s) counts the set bits.
//    - va_bits_set_next(s, from, &i): finds the first set bit at or after `from`, stores its
//      index in *i (may be NULL) and returns true; false when there is none. To visit every set
//      bit: `for (size_t i = 0; va_bits_set_next(s, i, &i); i++)`.
//    - va_bits_set_free(s): release the memory; the set is empty and can be used again.
//
//    Arena-backed sets (opt-in):
//    - Define VA_BITS_ARENA before including this header (and in the implementation TU) and
//      link va_arena.h's implementation. va_bits_set_use_arena(s, arena) then makes the set take
//      its storage from the arena (call it on an empty set). Growth is va_arena_realloc, in
//      place while the set is the arena's most recent allocation, otherwise the old storage is
//      abandoned inside the arena. va_bits_set_free just empties the set.
//
//    Configuration macros:
//
//        #define VA_BITS_MALLOC(sz)      my_alloc(sz)
//        #define VA_BITS_REALLOC(p, sz)  my_realloc(p, sz)
//        #define VA_BITS_FREE(p)         my_free(p)
//        #define VA_BITS_IMPLEMENTATION
//        #include "va_bits.h"
//
//    (override all three or none), VA_BITS_ARENA (above), and VA_BITS_NO_BUILTINS, which
//    forces the portable C code instead of compiler builtins (for testing, or an odd compiler).
//
//    Errors: va_bits_set_resize returns false when allocation fails and leaves the set exactly as
//    it was. Argument preconditions (bit index in range, field inside
//    64 bits, log2 of 0) are programmer errors checked with assert(), so they are undefined
//    behaviour in a build without assertions. The scalar functions never fail.
//
//    Memory: only the bitset allocates, through VA_BITS_MALLOC/REALLOC/FREE or an arena. No
//    global state.
//
//    Thread Safety: the scalar functions are pure and thread-safe. A bitset is NOT thread-safe;
//    synchronise access to it yourself.
//
//    Portability: C99, C++11; 32-bit and 64-bit; any endianness. The MSVC intrinsics path is
//    written from the documentation and has not been compiled by this project's test suite.

#ifndef VA_BITS_H
#define VA_BITS_H

#define VA_BITS_VERSION_MAJOR 0
#define VA_BITS_VERSION_MINOR 1
#define VA_BITS_VERSION_PATCH 0
#define VA_BITS_VERSION		  "0.1.0"

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef VA_BITS_ARENA
#include "va_arena.h"
#endif

// Which fast path, if any. The GNU builtins are used only where unsigned int and unsigned long
// long are exactly 32 and 64 bits, which is what __builtin_clz and friends are defined on.
#if !defined(VA_BITS_NO_BUILTINS) && (defined(__GNUC__) || defined(__clang__)) && UINT_MAX == 0xFFFFFFFFu &&           \
	ULLONG_MAX == 0xFFFFFFFFFFFFFFFFu
#define VA_BITS__GNU 1
#elif !defined(VA_BITS_NO_BUILTINS) && defined(_MSC_VER)
#define VA_BITS__MSVC 1
#include <intrin.h>
#include <stdlib.h>
#endif

#ifdef __cplusplus
extern "C"
{
#endif

	// ---- bit operations ----

	static inline unsigned
	va_bits_popcount32(uint32_t x)
	{
#ifdef VA_BITS__GNU
		return (unsigned)__builtin_popcount(x);
#else
	x = x - ((x >> 1) & 0x55555555u);
	x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
	x = (x + (x >> 4)) & 0x0F0F0F0Fu;
	return (unsigned)((x * 0x01010101u) >> 24);
#endif
	}

	static inline unsigned
	va_bits_popcount64(uint64_t x)
	{
#ifdef VA_BITS__GNU
		return (unsigned)__builtin_popcountll(x);
#else
	x = x - ((x >> 1) & 0x5555555555555555ULL);
	x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
	x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
	return (unsigned)((x * 0x0101010101010101ULL) >> 56);
#endif
	}

	static inline unsigned
	va_bits_clz32(uint32_t x)
	{
		if (x == 0)
		{
			return 32;
		}
#if defined(VA_BITS__GNU)
		return (unsigned)__builtin_clz(x);
#elif defined(VA_BITS__MSVC)
	unsigned long i;
	_BitScanReverse(&i, x);
	return 31u - (unsigned)i;
#else
	unsigned n = 0;
	if ((x & 0xFFFF0000u) == 0)
	{
		n += 16;
		x <<= 16;
	}
	if ((x & 0xFF000000u) == 0)
	{
		n += 8;
		x <<= 8;
	}
	if ((x & 0xF0000000u) == 0)
	{
		n += 4;
		x <<= 4;
	}
	if ((x & 0xC0000000u) == 0)
	{
		n += 2;
		x <<= 2;
	}
	if ((x & 0x80000000u) == 0)
	{
		n += 1;
	}
	return n;
#endif
	}

	static inline unsigned
	va_bits_clz64(uint64_t x)
	{
		if (x == 0)
		{
			return 64;
		}
#if defined(VA_BITS__GNU)
		return (unsigned)__builtin_clzll(x);
#elif defined(VA_BITS__MSVC) && (defined(_M_X64) || defined(_M_ARM64))
	unsigned long i;
	_BitScanReverse64(&i, x);
	return 63u - (unsigned)i;
#else
	const uint32_t hi = (uint32_t)(x >> 32);
	return hi != 0 ? va_bits_clz32(hi) : 32u + va_bits_clz32((uint32_t)x);
#endif
	}

	static inline unsigned
	va_bits_ctz32(uint32_t x)
	{
		if (x == 0)
		{
			return 32;
		}
#if defined(VA_BITS__GNU)
		return (unsigned)__builtin_ctz(x);
#elif defined(VA_BITS__MSVC)
	unsigned long i;
	_BitScanForward(&i, x);
	return (unsigned)i;
#else
	// The bits below the lowest set bit, counted.
	return va_bits_popcount32(~x & (x - 1u));
#endif
	}

	static inline unsigned
	va_bits_ctz64(uint64_t x)
	{
		if (x == 0)
		{
			return 64;
		}
#if defined(VA_BITS__GNU)
		return (unsigned)__builtin_ctzll(x);
#elif defined(VA_BITS__MSVC) && (defined(_M_X64) || defined(_M_ARM64))
	unsigned long i;
	_BitScanForward64(&i, x);
	return (unsigned)i;
#else
	return va_bits_popcount64(~x & (x - 1u));
#endif
	}

	static inline uint32_t
	va_bits_rotl32(uint32_t x, unsigned r)
	{
		r &= 31u;
		return r == 0 ? x : (x << r) | (x >> (32u - r));
	}

	static inline uint32_t
	va_bits_rotr32(uint32_t x, unsigned r)
	{
		r &= 31u;
		return r == 0 ? x : (x >> r) | (x << (32u - r));
	}

	static inline uint64_t
	va_bits_rotl64(uint64_t x, unsigned r)
	{
		r &= 63u;
		return r == 0 ? x : (x << r) | (x >> (64u - r));
	}

	static inline uint64_t
	va_bits_rotr64(uint64_t x, unsigned r)
	{
		r &= 63u;
		return r == 0 ? x : (x >> r) | (x << (64u - r));
	}

	static inline bool
	va_bits_is_pow2_32(uint32_t x)
	{
		return x != 0 && (x & (x - 1u)) == 0;
	}

	static inline bool
	va_bits_is_pow2_64(uint64_t x)
	{
		return x != 0 && (x & (x - 1u)) == 0;
	}

	static inline uint32_t
	va_bits_next_pow2_32(uint32_t x)
	{
		if (x <= 1)
		{
			return 1;
		}
		if (x > 0x80000000u)
		{
			return 0;
		}
		return (uint32_t)1 << (32u - va_bits_clz32(x - 1u));
	}

	static inline uint64_t
	va_bits_next_pow2_64(uint64_t x)
	{
		if (x <= 1)
		{
			return 1;
		}
		if (x > 0x8000000000000000ULL)
		{
			return 0;
		}
		return (uint64_t)1 << (64u - va_bits_clz64(x - 1u));
	}

	static inline unsigned
	va_bits_log2_32(uint32_t x)
	{
		assert(x != 0);
		return 31u - va_bits_clz32(x);
	}

	static inline unsigned
	va_bits_log2_64(uint64_t x)
	{
		assert(x != 0);
		return 63u - va_bits_clz64(x);
	}

	// ---- byte order ----

	static inline uint16_t
	va_bits_bswap16(uint16_t x)
	{
		return (uint16_t)((x << 8) | (x >> 8));
	}

	static inline uint32_t
	va_bits_bswap32(uint32_t x)
	{
#if defined(VA_BITS__GNU)
		return __builtin_bswap32(x);
#elif defined(VA_BITS__MSVC)
	return (uint32_t)_byteswap_ulong(x);
#else
	return (x << 24) | ((x & 0x0000FF00u) << 8) | ((x >> 8) & 0x0000FF00u) | (x >> 24);
#endif
	}

	static inline uint64_t
	va_bits_bswap64(uint64_t x)
	{
#if defined(VA_BITS__GNU)
		return __builtin_bswap64(x);
#elif defined(VA_BITS__MSVC)
	return _byteswap_uint64(x);
#else
	return ((uint64_t)va_bits_bswap32((uint32_t)x) << 32) | va_bits_bswap32((uint32_t)(x >> 32));
#endif
	}

	// Built from single bytes, so the pointer needs no alignment and the host's byte order does
	// not matter; the compilers fold these into one load or store (plus a bswap) where they can.
	static inline uint16_t
	va_bits_load_le16(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return (uint16_t)(b[0] | (b[1] << 8));
	}

	static inline uint32_t
	va_bits_load_le32(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
	}

	static inline uint64_t
	va_bits_load_le64(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return (uint64_t)va_bits_load_le32(b) | ((uint64_t)va_bits_load_le32(b + 4) << 32);
	}

	static inline uint16_t
	va_bits_load_be16(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return (uint16_t)((b[0] << 8) | b[1]);
	}

	static inline uint32_t
	va_bits_load_be32(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | (uint32_t)b[3];
	}

	static inline uint64_t
	va_bits_load_be64(const void *p)
	{
		const unsigned char *b = (const unsigned char *)p;
		return ((uint64_t)va_bits_load_be32(b) << 32) | va_bits_load_be32(b + 4);
	}

	static inline void
	va_bits_store_le16(void *p, uint16_t v)
	{
		unsigned char *b = (unsigned char *)p;
		b[0] = (unsigned char)v;
		b[1] = (unsigned char)(v >> 8);
	}

	static inline void
	va_bits_store_le32(void *p, uint32_t v)
	{
		unsigned char *b = (unsigned char *)p;
		b[0] = (unsigned char)v;
		b[1] = (unsigned char)(v >> 8);
		b[2] = (unsigned char)(v >> 16);
		b[3] = (unsigned char)(v >> 24);
	}

	static inline void
	va_bits_store_le64(void *p, uint64_t v)
	{
		va_bits_store_le32(p, (uint32_t)v);
		va_bits_store_le32((unsigned char *)p + 4, (uint32_t)(v >> 32));
	}

	static inline void
	va_bits_store_be16(void *p, uint16_t v)
	{
		unsigned char *b = (unsigned char *)p;
		b[0] = (unsigned char)(v >> 8);
		b[1] = (unsigned char)v;
	}

	static inline void
	va_bits_store_be32(void *p, uint32_t v)
	{
		unsigned char *b = (unsigned char *)p;
		b[0] = (unsigned char)(v >> 24);
		b[1] = (unsigned char)(v >> 16);
		b[2] = (unsigned char)(v >> 8);
		b[3] = (unsigned char)v;
	}

	static inline void
	va_bits_store_be64(void *p, uint64_t v)
	{
		va_bits_store_be32(p, (uint32_t)(v >> 32));
		va_bits_store_be32((unsigned char *)p + 4, (uint32_t)v);
	}

	// ---- bit fields ----

	static inline uint64_t
	va_bits_mask64(unsigned width)
	{
		assert(width <= 64);
		return width >= 64 ? ~(uint64_t)0 : ((uint64_t)1 << width) - 1u;
	}

	static inline uint64_t
	va_bits_extract64(uint64_t x, unsigned pos, unsigned width)
	{
		assert(pos <= 64 && width <= 64 - pos);
		return pos >= 64 ? 0 : (x >> pos) & va_bits_mask64(width);
	}

	static inline uint64_t
	va_bits_insert64(uint64_t x, unsigned pos, unsigned width, uint64_t value)
	{
		assert(pos <= 64 && width <= 64 - pos);
		if (pos >= 64)
		{
			return x;
		}
		const uint64_t m = va_bits_mask64(width);
		return (x & ~(m << pos)) | ((value & m) << pos);
	}

	static inline bool
	va_bits_test64(uint64_t x, unsigned bit)
	{
		assert(bit < 64);
		return ((x >> bit) & 1u) != 0;
	}

	static inline uint64_t
	va_bits_set64(uint64_t x, unsigned bit)
	{
		assert(bit < 64);
		return x | ((uint64_t)1 << bit);
	}

	static inline uint64_t
	va_bits_clear64(uint64_t x, unsigned bit)
	{
		assert(bit < 64);
		return x & ~((uint64_t)1 << bit);
	}

	static inline uint64_t
	va_bits_toggle64(uint64_t x, unsigned bit)
	{
		assert(bit < 64);
		return x ^ ((uint64_t)1 << bit);
	}

	// ---- bitset ----

	typedef struct va_bits_set_s
	{
		uint64_t *words; // cap words; every bit at index >= nbits is 0
		size_t nbits;
		size_t nwords; // words in use: ceil(nbits / 64)
		size_t cap;	   // words allocated
#ifdef VA_BITS_ARENA
		va_arena_t *arena;
#endif
	} va_bits_set_t;

	void
	va_bits_set_init(va_bits_set_t *s);

	bool
	va_bits_set_resize(va_bits_set_t *s, size_t nbits);

	void
	va_bits_set_free(va_bits_set_t *s);

	void
	va_bits_set_put(va_bits_set_t *s, size_t i);
	void
	va_bits_set_unset(va_bits_set_t *s, size_t i);
	void
	va_bits_set_flip(va_bits_set_t *s, size_t i);
	bool
	va_bits_set_get(const va_bits_set_t *s, size_t i);

	void
	va_bits_set_fill(va_bits_set_t *s);
	void
	va_bits_set_clear(va_bits_set_t *s);
	size_t
	va_bits_set_count(const va_bits_set_t *s);

	bool
	va_bits_set_next(const va_bits_set_t *s, size_t from, size_t *out);

#ifdef VA_BITS_ARENA
	// Take the set's storage from `arena`. Call it on an empty set.
	void
	va_bits_set_use_arena(va_bits_set_t *s, va_arena_t *arena);
#endif

#ifdef __cplusplus
}
#endif

#endif // VA_BITS_H

// ================== IMPLEMENTATION ==================
#ifdef VA_BITS_IMPLEMENTATION
#ifndef VA_BITS_IMPLEMENTED
#define VA_BITS_IMPLEMENTED

#ifndef VA_BITS_MALLOC
#define VA_BITS_MALLOC(sz)	   malloc(sz)
#define VA_BITS_REALLOC(p, sz) realloc(p, sz)
#define VA_BITS_FREE(p)		   free(p)
#endif

#include <stdlib.h>
#include <string.h>

#define VA_BITS__WORD 64u

static size_t
va_bits__words_for(size_t nbits)
{
	return nbits / VA_BITS__WORD + (nbits % VA_BITS__WORD != 0);
}

// The bits of the last word that lie at or past nbits.
static uint64_t
va_bits__tail_mask(size_t nbits)
{
	const unsigned used = (unsigned)(nbits % VA_BITS__WORD);
	return used == 0 ? ~(uint64_t)0 : ((uint64_t)1 << used) - 1u;
}

// Resizes the word array to new_cap words. On failure the old storage is untouched.
static uint64_t *
va_bits__alloc(const va_bits_set_t *s, size_t new_cap)
{
#ifdef VA_BITS_ARENA
	if (s->arena != NULL)
	{
		return (uint64_t *)va_arena_realloc(s->arena, s->words, s->cap * sizeof(uint64_t), new_cap * sizeof(uint64_t));
	}
#endif
	return (uint64_t *)(s->words == NULL ? VA_BITS_MALLOC(new_cap * sizeof(uint64_t))
										 : VA_BITS_REALLOC(s->words, new_cap * sizeof(uint64_t)));
}

void
va_bits_set_init(va_bits_set_t *s)
{
	assert(s != NULL);
	memset(s, 0, sizeof *s);
}

#ifdef VA_BITS_ARENA
void
va_bits_set_use_arena(va_bits_set_t *s, va_arena_t *arena)
{
	assert(s != NULL);
	s->arena = arena;
}
#endif

bool
va_bits_set_resize(va_bits_set_t *s, size_t nbits)
{
	assert(s != NULL);
	const size_t need = va_bits__words_for(nbits);
	if (need > s->cap)
	{
		// need * 8 bytes is about nbits / 8, so it cannot overflow size_t.
		uint64_t *p = va_bits__alloc(s, need);
		if (p == NULL)
		{
			return false;
		}
		memset(p + s->cap, 0, (need - s->cap) * sizeof(uint64_t));
		s->words = p;
		s->cap = need;
	}
	else if (nbits < s->nbits)
	{
		// Shrinking: clear what is dropped, so that growing again sees zeros.
		if (need < s->nwords)
		{
			memset(s->words + need, 0, (s->nwords - need) * sizeof(uint64_t));
		}
		if (need > 0)
		{
			s->words[need - 1] &= va_bits__tail_mask(nbits);
		}
	}
	s->nbits = nbits;
	s->nwords = need;
	return true;
}

void
va_bits_set_free(va_bits_set_t *s)
{
	assert(s != NULL);
#ifdef VA_BITS_ARENA
	if (s->arena == NULL)
	{
		VA_BITS_FREE(s->words);
	}
	va_arena_t *arena = s->arena;
	memset(s, 0, sizeof *s);
	s->arena = arena;
#else
	VA_BITS_FREE(s->words);
	memset(s, 0, sizeof *s);
#endif
}

void
va_bits_set_put(va_bits_set_t *s, size_t i)
{
	assert(s != NULL && i < s->nbits);
	s->words[i / VA_BITS__WORD] |= (uint64_t)1 << (i % VA_BITS__WORD);
}

void
va_bits_set_unset(va_bits_set_t *s, size_t i)
{
	assert(s != NULL && i < s->nbits);
	s->words[i / VA_BITS__WORD] &= ~((uint64_t)1 << (i % VA_BITS__WORD));
}

void
va_bits_set_flip(va_bits_set_t *s, size_t i)
{
	assert(s != NULL && i < s->nbits);
	s->words[i / VA_BITS__WORD] ^= (uint64_t)1 << (i % VA_BITS__WORD);
}

bool
va_bits_set_get(const va_bits_set_t *s, size_t i)
{
	assert(s != NULL && i < s->nbits);
	return ((s->words[i / VA_BITS__WORD] >> (i % VA_BITS__WORD)) & 1u) != 0;
}

void
va_bits_set_fill(va_bits_set_t *s)
{
	assert(s != NULL);
	for (size_t w = 0; w < s->nwords; w++)
	{
		s->words[w] = ~(uint64_t)0;
	}
	if (s->nwords > 0)
	{
		s->words[s->nwords - 1] &= va_bits__tail_mask(s->nbits);
	}
}

void
va_bits_set_clear(va_bits_set_t *s)
{
	assert(s != NULL);
	if (s->nwords > 0)
	{
		memset(s->words, 0, s->nwords * sizeof(uint64_t));
	}
}

size_t
va_bits_set_count(const va_bits_set_t *s)
{
	assert(s != NULL);
	size_t n = 0;
	for (size_t w = 0; w < s->nwords; w++)
	{
		n += va_bits_popcount64(s->words[w]);
	}
	return n;
}

bool
va_bits_set_next(const va_bits_set_t *s, size_t from, size_t *out)
{
	assert(s != NULL);
	if (from >= s->nbits)
	{
		return false;
	}
	size_t w = from / VA_BITS__WORD;
	uint64_t word = s->words[w] & (~(uint64_t)0 << (from % VA_BITS__WORD));
	for (;;)
	{
		if (word != 0)
		{
			if (out != NULL)
			{
				*out = w * VA_BITS__WORD + va_bits_ctz64(word);
			}
			return true;
		}
		if (++w >= s->nwords)
		{
			return false;
		}
		word = s->words[w];
	}
}

#endif // VA_BITS_IMPLEMENTED
#endif // VA_BITS_IMPLEMENTATION
