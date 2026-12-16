// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_vec.h: a typed growable array. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_VEC_IMPLEMENTATION
//          #include "va_vec.h"
//
//    - Declare a vector type for any element type, and zero-initialise a vector:
//
//          typedef VA_VEC_T(int) int_vec_t;
//          int_vec_t v = VA_VEC_INIT;
//          if (!VA_VEC_PUSH(&v, 42)) { /* out of memory */ }
//          for (size_t i = 0; i < v.len; i++) { use(v.data[i]); }
//          VA_VEC_DESTROY(&v);
//
//      VA_VEC_INIT initialises every field (`= {0}` is fine in C, but C++ compilers warn about
//      it). A zero-initialised vector is a valid empty vector. `data`, `len` and `cap` are public:
//      read and index them directly (`v.data[i]`, i < v.len). Do not write `len` past `cap`.
//
//    Operations (every `v` is a pointer to a vector, and `v` and an index `i` are evaluated more
//    than once, so they must be free of side effects; `item` is evaluated once, after any growth and, for insert, after
//    the tail has shifted):
//    - VA_VEC_PUSH(v, item)         append; false on out of memory
//    - VA_VEC_POP(v)                remove and return the last element (len must be > 0)
//    - VA_VEC_LAST(v)               the last element (len must be > 0)
//    - VA_VEC_INSERT(v, i, item)    insert before index i (i <= len), shifting the tail; false on
//                                   out of memory or i > len
//    - VA_VEC_REMOVE(v, i)          remove index i (i < len), keeping the order
//    - VA_VEC_SWAP_REMOVE(v, i)     remove index i by moving the last element into it, O(1)
//    - VA_VEC_RESERVE(v, n)         make room for n elements in total; false on out of memory
//    - VA_VEC_RESIZE(v, n)          set len to n; new elements are zeroed; false on out of memory
//    - VA_VEC_CLEAR(v)              len = 0, keeps the storage
//    - VA_VEC_DESTROY(v)               release the storage; the vector is empty and reusable
//
//    Growth doubles the capacity (at least 4). Pointers into `data` are invalidated by any
//    operation that can grow (push, insert, reserve, resize) and by free.
//
//    Arena-backed vectors (opt-in):
//    - Define VA_VEC_ARENA before including this header (in every translation unit that shares
//      a vector type, and in the implementation) and link va_arena.h's implementation. Each
//      vector then has an `arena` field: set it with VA_VEC_USE_ARENA(v, arena) before the first
//      push. Growth uses va_arena_realloc (in place while the vector is the arena's most recent
//      allocation) and VA_VEC_DESTROY just empties the vector: the arena owns the memory. With
//      `arena` NULL the vector uses the allocator below. Element alignment is the arena's
//      default alignment, so types that need more are not supported in arena mode.
//
//    Configuration macros:
//
//        #define VA_VEC_MALLOC(sz)      my_alloc(sz)
//        #define VA_VEC_REALLOC(p, sz)  my_realloc(p, sz)
//        #define VA_VEC_FREE(p)         my_free(p)
//        #define VA_VEC_IMPLEMENTATION
//        #include "va_vec.h"
//
//    (override all three or none) and VA_VEC_ARENA, above.
//
//    Errors: operations that allocate return false and leave the vector exactly as it was.
//    Size arithmetic is overflow-checked. Index and length preconditions are programmer errors
//    checked with assert(), so they are undefined behaviour in a build without assertions.
//
//    Memory: through VA_VEC_MALLOC/REALLOC/FREE, or an arena. No global state.
//
//    Thread Safety: NOT thread-safe; synchronise access to a vector yourself.
//
//    Portability: C99, C++11; 32-bit and 64-bit. No typeof or statement expressions.

#ifndef VA_VEC_H
#define VA_VEC_H

#define VA_VEC_VERSION_MAJOR 0
#define VA_VEC_VERSION_MINOR 1
#define VA_VEC_VERSION_PATCH 0
#define VA_VEC_VERSION		 "0.1.0"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef VA_VEC_ARENA
#include "va_arena.h"
#endif

// A vector of `type`. Each use is a distinct struct type: give it a name with typedef.
#ifdef VA_VEC_ARENA
#define VA_VEC_T(type)                                                                                                 \
	struct                                                                                                             \
	{                                                                                                                  \
		type *data;                                                                                                    \
		size_t len;                                                                                                    \
		size_t cap;                                                                                                    \
		va_arena_t *arena;                                                                                             \
	}
#define VA_VEC_INIT			   {NULL, 0, 0, NULL}
#define VA_VEC__ARENA(v)	   ((void *)(v)->arena)
#define VA_VEC_USE_ARENA(v, a) ((v)->arena = (a))
#else
#define VA_VEC_T(type)                                                                                                 \
	struct                                                                                                             \
	{                                                                                                                  \
		type *data;                                                                                                    \
		size_t len;                                                                                                    \
		size_t cap;                                                                                                    \
	}
#define VA_VEC_INIT		 {NULL, 0, 0}
#define VA_VEC_INIT		 {NULL, 0, 0}
#define VA_VEC__ARENA(v) ((void *)0)
#endif

#define VA_VEC__SLOT(v) ((void *)&(v)->data)
#define VA_VEC__ELEM(v) (sizeof(*(v)->data))

#define VA_VEC_RESERVE(v, n) va_vec__reserve(VA_VEC__SLOT(v), &(v)->cap, (n), VA_VEC__ELEM(v), VA_VEC__ARENA(v))

#define VA_VEC_RESIZE(v, n)                                                                                            \
	va_vec__resize(VA_VEC__SLOT(v), &(v)->len, &(v)->cap, (n), VA_VEC__ELEM(v), VA_VEC__ARENA(v))

#define VA_VEC_PUSH(v, item)                                                                                           \
	(va_vec__reserve(VA_VEC__SLOT(v), &(v)->cap, (v)->len + 1, VA_VEC__ELEM(v), VA_VEC__ARENA(v))                      \
		 ? ((v)->data[(v)->len] = (item), (v)->len += 1, true)                                                         \
		 : false)

#define VA_VEC_INSERT(v, i, item)                                                                                      \
	(va_vec__open(VA_VEC__SLOT(v), &(v)->len, &(v)->cap, (i), VA_VEC__ELEM(v), VA_VEC__ARENA(v))                       \
		 ? ((v)->data[(i)] = (item), (v)->len += 1, true)                                                              \
		 : false)

#define VA_VEC_LAST(v) ((v)->data[(assert((v)->len > 0), (v)->len - 1)])

#define VA_VEC_POP(v) ((assert((v)->len > 0), (v)->len -= 1), (v)->data[(v)->len])

#define VA_VEC_REMOVE(v, i) va_vec__remove((v)->data, &(v)->len, (i), VA_VEC__ELEM(v))

#define VA_VEC_SWAP_REMOVE(v, i)                                                                                       \
	do                                                                                                                 \
	{                                                                                                                  \
		assert((size_t)(i) < (v)->len);                                                                                \
		(v)->data[(i)] = (v)->data[(v)->len - 1];                                                                      \
		(v)->len--;                                                                                                    \
	} while (0)

#define VA_VEC_CLEAR(v) ((void)((v)->len = 0))

#define VA_VEC_DESTROY(v) va_vec__free(VA_VEC__SLOT(v), &(v)->len, &(v)->cap, VA_VEC__ARENA(v))

#ifdef __cplusplus
extern "C"
{
#endif

	// The type-erased core behind the macros (va_vec__open makes room at `index` but leaves len
	// alone: the macro bumps it once the item is stored). `slot` is the address of the vector's `data`
	// pointer, `elem` the element size and `arena` a va_arena_t * or NULL. Call the macros.
	bool
	va_vec__reserve(void *slot, size_t *cap, size_t need, size_t elem, void *arena);
	bool
	va_vec__resize(void *slot, size_t *len, size_t *cap, size_t n, size_t elem, void *arena);
	bool
	va_vec__open(void *slot, size_t *len, size_t *cap, size_t index, size_t elem, void *arena);
	void
	va_vec__remove(void *data, size_t *len, size_t index, size_t elem);
	void
	va_vec__free(void *slot, size_t *len, size_t *cap, void *arena);

#ifdef __cplusplus
}
#endif

#endif // VA_VEC_H

// ================== IMPLEMENTATION ==================
#ifdef VA_VEC_IMPLEMENTATION
#ifndef VA_VEC_IMPLEMENTED
#define VA_VEC_IMPLEMENTED

#ifndef VA_VEC_MALLOC
#define VA_VEC_MALLOC(sz)	  malloc(sz)
#define VA_VEC_REALLOC(p, sz) realloc(p, sz)
#define VA_VEC_FREE(p)		  free(p)
#endif

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// The vector's data pointer lives at `slot`; it is read and written through memcpy so that one
// core serves every element type.
static void *
va_vec__get(const void *slot)
{
	void *p;
	memcpy((void *)&p, slot, sizeof p);
	return p;
}

static void
va_vec__set(void *slot, void *p)
{
	memcpy(slot, (const void *)&p, sizeof p);
}

static void *
va_vec__alloc(void *old, size_t old_bytes, size_t new_bytes, void *arena)
{
#ifdef VA_VEC_ARENA
	if (arena != NULL)
	{
		return va_arena_realloc((va_arena_t *)arena, old, old_bytes, new_bytes);
	}
#else
	(void)arena;
#endif
	(void)old_bytes;
	return old == NULL ? VA_VEC_MALLOC(new_bytes) : VA_VEC_REALLOC(old, new_bytes);
}

// Gives the vector room for new_cap elements. On failure the old storage is untouched.
static bool
va_vec__set_cap(void *slot, size_t old_cap, size_t new_cap, size_t elem, void *arena)
{
	if (elem == 0 || new_cap > SIZE_MAX / elem)
	{
		return false;
	}
	void *p = va_vec__alloc(va_vec__get(slot), old_cap * elem, new_cap * elem, arena);
	if (p == NULL)
	{
		return false;
	}
	va_vec__set(slot, p);
	return true;
}

bool
va_vec__reserve(void *slot, size_t *cap, size_t need, size_t elem, void *arena)
{
	if (need <= *cap)
	{
		return true;
	}
	size_t new_cap = *cap > SIZE_MAX / 2 ? need : *cap * 2;
	if (new_cap < 4)
	{
		new_cap = 4;
	}
	if (new_cap < need)
	{
		new_cap = need;
	}
	if (!va_vec__set_cap(slot, *cap, new_cap, elem, arena))
	{
		// The doubled request may be what failed: settle for exactly what is needed.
		if (new_cap == need || !va_vec__set_cap(slot, *cap, need, elem, arena))
		{
			return false;
		}
		new_cap = need;
	}
	*cap = new_cap;
	return true;
}

bool
va_vec__resize(void *slot, size_t *len, size_t *cap, size_t n, size_t elem, void *arena)
{
	if (n > *len)
	{
		if (!va_vec__reserve(slot, cap, n, elem, arena))
		{
			return false;
		}
		memset((unsigned char *)va_vec__get(slot) + *len * elem, 0, (n - *len) * elem);
	}
	*len = n;
	return true;
}

bool
va_vec__open(void *slot, size_t *len, size_t *cap, size_t index, size_t elem, void *arena)
{
	if (index > *len || !va_vec__reserve(slot, cap, *len + 1, elem, arena))
	{
		return false;
	}
	unsigned char *base = (unsigned char *)va_vec__get(slot);
	memmove(base + (index + 1) * elem, base + index * elem, (*len - index) * elem);
	return true;
}

void
va_vec__remove(void *data, size_t *len, size_t index, size_t elem)
{
	assert(index < *len);
	unsigned char *base = (unsigned char *)data;
	memmove(base + index * elem, base + (index + 1) * elem, (*len - index - 1) * elem);
	(*len)--;
}

void
va_vec__free(void *slot, size_t *len, size_t *cap, void *arena)
{
#ifdef VA_VEC_ARENA
	if (arena == NULL)
	{
		VA_VEC_FREE(va_vec__get(slot));
	}
#else
	(void)arena;
	VA_VEC_FREE(va_vec__get(slot));
#endif
	va_vec__set(slot, NULL);
	*len = 0;
	*cap = 0;
}

#endif // VA_VEC_IMPLEMENTED
#endif // VA_VEC_IMPLEMENTATION
