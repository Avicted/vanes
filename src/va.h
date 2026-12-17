// Every translation unit includes the va_c_libs headers through this file, so they all agree on the
// arena-backed struct layouts (VA_*_ARENA change the size of the vector, map, bitset and builder).
#ifndef NES_VA_H
#define NES_VA_H

#define VA_STR_ARENA
#define VA_VEC_ARENA
#define VA_MAP_ARENA
#define VA_BITS_ARENA

// IWYU pragma: begin_exports
#include "va_arena.h"
#include "va_bits.h"
#include "va_dsp.h"
#include "va_hash.h"
#include "va_map.h"
#include "va_string.h"
#include "va_vec.h"
// IWYU pragma: end_exports

#endif
