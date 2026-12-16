// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_map.h: a hash map with fixed-size keys and values. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_MAP_IMPLEMENTATION
//          #include "va_map.h"
//
//    - Keys and values are byte blobs of a size fixed at init. Keys and values are copied in;
//      get returns a pointer to the stored value:
//
//          va_map_t m;
//          va_map_init(&m, sizeof(uint32_t), sizeof(float), NULL, NULL);
//          uint32_t id = 7;
//          float hp = 99.5f;
//          if (!va_map_put(&m, &id, &hp)) { /* out of memory */ }
//          float *found = (float *)va_map_get(&m, &id);   // NULL when absent
//          va_map_del(&m, &id);
//          va_map_free(&m);
//
//    Functions:
//    - va_map_init(m, key_size, val_size, hash, eq): hash and eq may be NULL, which hashes and
//      compares the key's bytes: right for integers, enums and padding-free structs, wrong for
//      keys with padding or pointer-to-text keys (use va_map_hash_cstr / va_map_eq_cstr for a
//      `const char *` key, or write your own). val_size may be 0 (a set).
//    - va_map_put(m, key, val): insert, or overwrite the value of an existing key. val may be
//      NULL to store zeros. false on out of memory (the map is unchanged).
//    - va_map_get(m, key): pointer to the value, or NULL. Valid until the next put, reserve,
//      del, clear or free.
//    - va_map_del(m, key): true if the key was present.
//    - va_map_reserve(m, n): room for n entries without further allocation; false on out of
//      memory.
//    - va_map_next(m, &it, &key, &val): iterate in an unspecified order; start with it = 0 and
//      stop when it returns false. key and val may be NULL. Do not modify the map meanwhile.
//    - va_map_clear(m): remove every entry, keep the storage. va_map_free(m): release it; the
//      map is empty and can be used again. `m->len` is the number of entries.
//
//    Layout: open addressing with linear probing and backward-shift deletion (no tombstones),
//    power-of-two capacity, at most 3/4 full. Keys and values live in one allocation, aligned
//    to 8 bytes. Growth rehashes into a new allocation, so pointers from get do not survive it.
//
//    Arena-backed maps (opt-in):
//    - Define VA_MAP_ARENA before including this header (and in the implementation TU) and link
//      va_arena.h's implementation. va_map_use_arena(m, arena) then makes the map take its
//      storage from the arena. Growth abandons the old storage inside the arena (it is reclaimed
//      when the arena is reset or destroyed), so reserve() up front for a map that will grow a
//      lot. va_map_free just empties the map.
//
//    Configuration macros:
//
//        #define VA_MAP_MALLOC(sz)  my_alloc(sz)
//        #define VA_MAP_FREE(p)     my_free(p)
//        #define VA_MAP_IMPLEMENTATION
//        #include "va_map.h"
//
//    (override both or neither) and VA_MAP_ARENA, above.
//
//    Errors: functions that allocate return false and leave the map exactly as it was. Size
//    arithmetic is overflow-checked. A zero key_size and a NULL key are programmer errors
//    checked with assert().
//
//    Memory: through VA_MAP_MALLOC/VA_MAP_FREE, or an arena. No global state.
//
//    Thread Safety: NOT thread-safe, not even get: synchronise access to a map yourself.
//
//    Portability: C99, C++11; 32-bit and 64-bit.

#ifndef VA_MAP_H
#define VA_MAP_H

#define VA_MAP_VERSION_MAJOR 0
#define VA_MAP_VERSION_MINOR 1
#define VA_MAP_VERSION_PATCH 0
#define VA_MAP_VERSION		 "0.1.0"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef VA_MAP_ARENA
#include "va_arena.h"
#endif

#ifdef __cplusplus
extern "C"
{
#endif

	// Hashes / compares the key at `key` (key_size bytes, or whatever your keys point to).
	typedef uint64_t (*va_map_hash_t)(const void *key, size_t key_size);
	typedef bool (*va_map_eq_t)(const void *a, const void *b, size_t key_size);

	typedef struct va_map_s
	{
		unsigned char *ctrl; // cap bytes: 1 = slot in use
		unsigned char *keys;
		unsigned char *vals;
		size_t len; // entries
		size_t cap; // slots: 0 or a power of two
		size_t key_size;
		size_t val_size;
		va_map_hash_t hash;
		va_map_eq_t eq;
#ifdef VA_MAP_ARENA
		va_arena_t *arena;
#endif
	} va_map_t;

	void
	va_map_init(va_map_t *m, size_t key_size, size_t val_size, va_map_hash_t hash, va_map_eq_t eq);

	bool
	va_map_put(va_map_t *m, const void *key, const void *val);

	void *
	va_map_get(va_map_t *m, const void *key);

	bool
	va_map_del(va_map_t *m, const void *key);

	bool
	va_map_reserve(va_map_t *m, size_t n);

	bool
	va_map_next(const va_map_t *m, size_t *it, void **key, void **val);

	void
	va_map_clear(va_map_t *m);

	void
	va_map_free(va_map_t *m);

	// The default hash (over the key bytes) and equality (memcmp), usable inside your own.
	uint64_t
	va_map_hash_bytes(const void *key, size_t key_size);
	bool
	va_map_eq_bytes(const void *a, const void *b, size_t key_size);

	// For a key that is a `const char *` (the map stores the pointer, so the text must outlive
	// the entry). Pass key_size = sizeof(const char *).
	uint64_t
	va_map_hash_cstr(const void *key, size_t key_size);
	bool
	va_map_eq_cstr(const void *a, const void *b, size_t key_size);

#ifdef VA_MAP_ARENA
	// Take the map's storage from `arena`. Call it on an empty map.
	void
	va_map_use_arena(va_map_t *m, va_arena_t *arena);
#endif

#ifdef __cplusplus
}
#endif

#endif // VA_MAP_H

// ================== IMPLEMENTATION ==================
#ifdef VA_MAP_IMPLEMENTATION
#ifndef VA_MAP_IMPLEMENTED
#define VA_MAP_IMPLEMENTED

#ifndef VA_MAP_MALLOC
#define VA_MAP_MALLOC(sz) malloc(sz)
#define VA_MAP_FREE(p)	  free(p)
#endif

#include <stdlib.h>
#include <string.h>

#define VA_MAP__ALIGN	  8
#define VA_MAP__MIN_SLOTS 8

#define VA_MAP__P1 0x9E3779B185EBCA87ULL
#define VA_MAP__P2 0xC2B2AE3D27D4EB4FULL
#define VA_MAP__P3 0x165667B19E3779F9ULL

static uint64_t
va_map__rotl(uint64_t x, unsigned r)
{
	return (x << r) | (x >> (64u - r));
}

static uint64_t
va_map__round(uint64_t h, uint64_t k)
{
	k *= VA_MAP__P2;
	k = va_map__rotl(k, 31);
	k *= VA_MAP__P1;
	h ^= k;
	return va_map__rotl(h, 27) * VA_MAP__P1 + VA_MAP__P3;
}

uint64_t
va_map_hash_bytes(const void *key, size_t key_size)
{
	const unsigned char *p = (const unsigned char *)key;
	uint64_t h = ((uint64_t)key_size * VA_MAP__P2) ^ VA_MAP__P3;
	size_t i = 0;
	for (; key_size - i >= 8; i += 8)
	{
		uint64_t k = 0;
		for (unsigned b = 0; b < 8; b++)
		{
			k |= (uint64_t)p[i + b] << (8u * b);
		}
		h = va_map__round(h, k);
	}
	if (i < key_size)
	{
		uint64_t tail = 0;
		for (unsigned s = 0; i < key_size; i++, s += 8)
		{
			tail |= (uint64_t)p[i] << s;
		}
		h = va_map__round(h, tail);
	}
	return h;
}

bool
va_map_eq_bytes(const void *a, const void *b, size_t key_size)
{
	return memcmp(a, b, key_size) == 0;
}

static const char *
va_map__cstr(const void *key)
{
	const char *s;
	memcpy((void *)&s, key, sizeof s);
	return s;
}

uint64_t
va_map_hash_cstr(const void *key, size_t key_size)
{
	(void)key_size;
	const char *s = va_map__cstr(key);
	return va_map_hash_bytes(s, strlen(s));
}

bool
va_map_eq_cstr(const void *a, const void *b, size_t key_size)
{
	(void)key_size;
	return strcmp(va_map__cstr(a), va_map__cstr(b)) == 0;
}

// The table index of a key: the user's hash goes through a final mix, so a weak hash (small
// integers, say) still spreads over the low bits that select the slot.
static size_t
va_map__home(const va_map_t *m, const void *key)
{
	uint64_t h = m->hash(key, m->key_size);
	h ^= h >> 32;
	h *= 0xD6E8FEB86659FD93ULL;
	h ^= h >> 32;
	return (size_t)h & (m->cap - 1);
}

static unsigned char *
va_map__key(const va_map_t *m, size_t slot)
{
	return m->keys + slot * m->key_size;
}

static unsigned char *
va_map__val(const va_map_t *m, size_t slot)
{
	return m->vals + slot * m->val_size;
}

static size_t
va_map__align_up(size_t n)
{
	return (n + (VA_MAP__ALIGN - 1)) & ~(size_t)(VA_MAP__ALIGN - 1);
}

// Entries a table of `cap` slots may hold before it must grow: 3/4, never all of them.
static size_t
va_map__limit(size_t cap)
{
	return cap - cap / 4;
}

// Offsets of the key and value arrays inside one allocation of `cap` slots, and its size.
static bool
va_map__layout(size_t cap, size_t key_size, size_t val_size, size_t *keys_off, size_t *vals_off, size_t *total)
{
	// Bytes per slot: the control byte, the key and the value.
	size_t per_slot = key_size + 1;
	if (per_slot < key_size || val_size > SIZE_MAX - per_slot)
	{
		return false;
	}
	per_slot += val_size;
	if (cap > (SIZE_MAX - 3 * VA_MAP__ALIGN) / per_slot)
	{
		return false;
	}
	size_t k = va_map__align_up(cap);
	size_t v = va_map__align_up(k + cap * key_size);
	*keys_off = k;
	*vals_off = v;
	*total = v + cap * val_size;
	return true;
}

static void *
va_map__alloc(va_map_t *m, size_t bytes)
{
#ifdef VA_MAP_ARENA
	if (m->arena != NULL)
	{
		return va_arena_alloc(m->arena, bytes);
	}
#else
	(void)m;
#endif
	return VA_MAP_MALLOC(bytes);
}

static void
va_map__release(va_map_t *m)
{
#ifdef VA_MAP_ARENA
	if (m->arena != NULL)
	{
		return;
	}
#endif
	VA_MAP_FREE(m->ctrl);
}

void
va_map_init(va_map_t *m, size_t key_size, size_t val_size, va_map_hash_t hash, va_map_eq_t eq)
{
	assert(m != NULL && key_size > 0);
	memset(m, 0, sizeof *m);
	m->key_size = key_size;
	m->val_size = val_size;
	m->hash = hash != NULL ? hash : va_map_hash_bytes;
	m->eq = eq != NULL ? eq : va_map_eq_bytes;
}

#ifdef VA_MAP_ARENA
void
va_map_use_arena(va_map_t *m, va_arena_t *arena)
{
	m->arena = arena;
}
#endif

// Inserts a key known to be absent into a table that has a free slot. Returns the slot.
static size_t
va_map__place(va_map_t *m, const void *key)
{
	size_t i = va_map__home(m, key);
	while (m->ctrl[i])
	{
		i = (i + 1) & (m->cap - 1);
	}
	m->ctrl[i] = 1;
	memcpy(va_map__key(m, i), key, m->key_size);
	return i;
}

// Rebuilds the table with new_cap slots (a power of two, enough for every entry).
static bool
va_map__rehash(va_map_t *m, size_t new_cap)
{
	size_t keys_off;
	size_t vals_off;
	size_t total;
	if (!va_map__layout(new_cap, m->key_size, m->val_size, &keys_off, &vals_off, &total))
	{
		return false;
	}
	unsigned char *block = (unsigned char *)va_map__alloc(m, total);
	if (block == NULL)
	{
		return false;
	}
	memset(block, 0, new_cap);

	va_map_t old = *m;
	m->ctrl = block;
	m->keys = block + keys_off;
	m->vals = block + vals_off;
	m->cap = new_cap;
	for (size_t i = 0; i < old.cap; i++)
	{
		if (old.ctrl[i])
		{
			size_t slot = va_map__place(m, va_map__key(&old, i));
			memcpy(va_map__val(m, slot), va_map__val(&old, i), m->val_size);
		}
	}
	if (old.ctrl != NULL)
	{
		va_map__release(&old);
	}
	return true;
}

bool
va_map_reserve(va_map_t *m, size_t n)
{
	assert(m != NULL);
	if (n <= va_map__limit(m->cap))
	{
		return true;
	}
	size_t cap = m->cap != 0 ? m->cap : VA_MAP__MIN_SLOTS;
	while (va_map__limit(cap) < n)
	{
		if (cap > SIZE_MAX / 2)
		{
			return false;
		}
		cap *= 2;
	}
	return va_map__rehash(m, cap);
}

// The slot holding `key`, or SIZE_MAX.
static size_t
va_map__find(const va_map_t *m, const void *key)
{
	if (m->len == 0)
	{
		return SIZE_MAX;
	}
	size_t i = va_map__home(m, key);
	while (m->ctrl[i])
	{
		if (m->eq(va_map__key(m, i), key, m->key_size))
		{
			return i;
		}
		i = (i + 1) & (m->cap - 1);
	}
	return SIZE_MAX;
}

void *
va_map_get(va_map_t *m, const void *key)
{
	assert(m != NULL && key != NULL);
	size_t i = va_map__find(m, key);
	return i == SIZE_MAX ? NULL : va_map__val(m, i);
}

bool
va_map_put(va_map_t *m, const void *key, const void *val)
{
	assert(m != NULL && key != NULL);
	size_t i = va_map__find(m, key);
	if (i == SIZE_MAX)
	{
		if (!va_map_reserve(m, m->len + 1))
		{
			return false;
		}
		i = va_map__place(m, key);
		m->len++;
	}
	if (val != NULL)
	{
		memcpy(va_map__val(m, i), val, m->val_size);
	}
	else
	{
		memset(va_map__val(m, i), 0, m->val_size);
	}
	return true;
}

bool
va_map_del(va_map_t *m, const void *key)
{
	assert(m != NULL && key != NULL);
	size_t hole = va_map__find(m, key);
	if (hole == SIZE_MAX)
	{
		return false;
	}
	size_t mask = m->cap - 1;
	size_t j = hole;
	for (;;)
	{
		j = (j + 1) & mask;
		if (!m->ctrl[j])
		{
			break;
		}
		// Move the entry back into the hole unless its home lies cyclically in (hole, j].
		size_t home = va_map__home(m, va_map__key(m, j));
		if (((j - home) & mask) >= ((j - hole) & mask))
		{
			memcpy(va_map__key(m, hole), va_map__key(m, j), m->key_size);
			memcpy(va_map__val(m, hole), va_map__val(m, j), m->val_size);
			hole = j;
		}
	}
	m->ctrl[hole] = 0;
	m->len--;
	return true;
}

bool
va_map_next(const va_map_t *m, size_t *it, void **key, void **val)
{
	assert(m != NULL && it != NULL);
	for (; *it < m->cap; (*it)++)
	{
		if (m->ctrl[*it])
		{
			if (key != NULL)
			{
				*key = va_map__key(m, *it);
			}
			if (val != NULL)
			{
				*val = va_map__val(m, *it);
			}
			(*it)++;
			return true;
		}
	}
	return false;
}

void
va_map_clear(va_map_t *m)
{
	assert(m != NULL);
	if (m->cap != 0)
	{
		memset(m->ctrl, 0, m->cap);
	}
	m->len = 0;
}

void
va_map_free(va_map_t *m)
{
	assert(m != NULL);
	if (m->ctrl != NULL)
	{
		va_map__release(m);
	}
	m->ctrl = NULL;
	m->keys = NULL;
	m->vals = NULL;
	m->len = 0;
	m->cap = 0;
}

#endif // VA_MAP_IMPLEMENTED
#endif // VA_MAP_IMPLEMENTATION
