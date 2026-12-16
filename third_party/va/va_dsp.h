// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Victor Anderssén
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0.
// If a copy of the MPL was not distributed with this file, You can obtain one at
// https://mozilla.org/MPL/2.0/.

// va_dsp.h: building blocks for audio signals: levels, mixing, sample formats, biquad filters and a
// parameter smoother. Single-header, stb-style.
//
//    Version: 0.1.0
//
//    Usage:
//    - In exactly one translation unit:
//
//          #define VA_DSP_IMPLEMENTATION
//          #include "va_dsp.h"
//
//    - Everywhere else, include "va_dsp.h" for the declarations. Link with -lm.
//
//    Samples are 32-bit `float`, nominally in [-1, 1]. Buffers are plain arrays that the caller
//    owns; every function takes a pointer and a count of samples (or frames) and works in place
//    where it makes sense. Nothing here allocates.
//
//    Levels and mixing:
//    - va_dsp_db_to_gain(db) / va_dsp_gain_to_db(gain): decibels <-> linear amplitude (20 log10).
//      A gain at or below 1e-10, and NaN, maps to VA_DSP_SILENCE_DB (-200).
//    - va_dsp_gain(buf, n, g): multiply every sample by g.
//    - va_dsp_gain_ramp(buf, n, g0, g1): a gain that moves linearly from g0 (first sample) towards
//      g1, which it reaches at sample n, i.e. at the start of the next block. Chain blocks by using
//      the previous g1 as the next g0 and there is no zipper noise.
//    - va_dsp_mix(dst, src, n, g): dst[i] += src[i] * g.
//    - va_dsp_pan(pan, &left, &right): constant-power pan; pan is clamped to [-1, 1] (-1 hard left,
//      0 centre, 1 hard right, NaN as 0); the gains satisfy left^2 + right^2 = 1.
//    - va_dsp_clip(buf, n): hard limit to [-1, 1]. va_dsp_soft_clip(buf, n): a cubic that has unit
//      gain for small signals, bends smoothly and reaches exactly +-1 at +-1.5 (flat from there).
//      Both turn NaN into 0.
//    - va_dsp_peak(buf, n): the largest absolute sample. va_dsp_rms(buf, n): root mean square
//      (accumulated in double). Both return 0 for n == 0.
//
//    Sample formats. Integer to float divides by 2^(bits-1); float to integer multiplies by it,
//    rounds to nearest and clamps to the format's range (so 1.0f gives the maximum value), with
//    NaN becoming silence. Converting integer to float and back is exact for u8, s16 and s24 (not
//    for s32, which has more bits than a float).
//    - va_dsp_u8_to_f32 / va_dsp_f32_to_u8: unsigned 8-bit, 128 is zero.
//    - va_dsp_s16_to_f32 / va_dsp_f32_to_s16: int16_t.
//    - va_dsp_s24le_to_f32 / va_dsp_f32_to_s24le: packed 3-byte little-endian samples (3 * n
//      bytes), the same on every host.
//    - va_dsp_s32_to_f32 / va_dsp_f32_to_s32: int32_t.
//    - va_dsp_interleave(src, dst, channels, frames): `src` is an array of `channels` pointers to
//      planar buffers; dst gets frame-major LRLR... samples. va_dsp_deinterleave is the reverse.
//
//    Biquad filter (va_dsp_biquad_t), transposed direct form II, one filter per channel:
//    - va_dsp_biquad_init(bq): a pass-through filter (also clears the state).
//    - va_dsp_biquad_design(bq, type, sample_rate, freq, q, gain_db): sets the coefficients from
//      the RBJ "Audio EQ Cookbook" formulas, computed in double. type is one of
//      VA_DSP_BIQUAD_LOWPASS, HIGHPASS, BANDPASS (0 dB at the centre), NOTCH, PEAK (bell),
//      LOWSHELF, HIGHSHELF, ALLPASS. freq is the cutoff or centre in Hz, q the quality factor
//      (0.7071 is Butterworth for low and high pass), gain_db the boost for PEAK, LOWSHELF and
//      HIGHSHELF (ignored by the others). The filter state is kept, so parameters can change while
//      audio runs. It returns false and leaves the filter untouched when an argument is not
//      finite, sample_rate <= 0, freq is not in (0, sample_rate / 2), q <= 0, type is unknown, or
//      the coefficients would not fit a float.
//    - va_dsp_biquad_reset(bq): clear the state, keep the coefficients.
//    - va_dsp_biquad_tick(bq, x): one sample. va_dsp_biquad_process(bq, buf, n): n samples in
//      place; it also flushes a state that has decayed below 1e-30 to zero, so a filter running on
//      silence never falls into slow denormal arithmetic.
//
//    Smoother (va_dsp_smooth_t): a one-pole low pass for control values (volume, cutoff) that
//    turns jumps into short exponential glides.
//    - va_dsp_smooth_init(s, sample_rate, time_ms, initial): time_ms is the time constant (the
//      value covers 63% of a step in that time); 0 makes it follow instantly. Returns false for a
//      non-finite argument, sample_rate <= 0 or time_ms < 0.
//    - va_dsp_smooth_tick(s, target): advance one sample towards target, return the new value.
//      va_dsp_smooth_set(s, value): jump to a value.
//
//    Errors: the designers return false as described. Argument preconditions (a NULL buffer with a
//    non-zero count, zero channels, a NULL object) are programmer errors checked with assert(), so
//    they are undefined behaviour in a build without assertions. Nothing else can fail.
//
//    Memory: none allocated; the filter and smoother state lives in the caller's structs. No
//    global state.
//
//    Thread Safety: every function touches only its arguments, so separate buffers and filters can
//    be used from separate threads. One filter or buffer must not be shared without locking.
//
//    Portability: C99, C++11; 32-bit and 64-bit; any endianness. Needs libm (sinf, cosf, powf,
//    log10f, sqrt, floor) and nothing else. Results can differ in the last bits between targets
//    (fused multiply-add, x87 excess precision).

#ifndef VA_DSP_H
#define VA_DSP_H

#define VA_DSP_VERSION_MAJOR 0
#define VA_DSP_VERSION_MINOR 1
#define VA_DSP_VERSION_PATCH 0
#define VA_DSP_VERSION		 "0.1.0"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The gain_to_db result for silence.
#define VA_DSP_SILENCE_DB (-200.0f)

#ifdef __cplusplus
extern "C"
{
#endif

	typedef enum va_dsp_biquad_type_e
	{
		VA_DSP_BIQUAD_LOWPASS,
		VA_DSP_BIQUAD_HIGHPASS,
		VA_DSP_BIQUAD_BANDPASS,
		VA_DSP_BIQUAD_NOTCH,
		VA_DSP_BIQUAD_PEAK,
		VA_DSP_BIQUAD_LOWSHELF,
		VA_DSP_BIQUAD_HIGHSHELF,
		VA_DSP_BIQUAD_ALLPASS
	} va_dsp_biquad_type_t;

	// y = b0 x + z1; z1 = b1 x - a1 y + z2; z2 = b2 x - a2 y (a0 is normalised to 1).
	typedef struct va_dsp_biquad_s
	{
		float b0;
		float b1;
		float b2;
		float a1;
		float a2;
		float z1;
		float z2;
	} va_dsp_biquad_t;

	typedef struct va_dsp_smooth_s
	{
		float coef;
		float y;
	} va_dsp_smooth_t;

	// ---- levels ----

	static inline float
	va_dsp_db_to_gain(float db)
	{
		return powf(10.0f, db / 20.0f);
	}

	static inline float
	va_dsp_gain_to_db(float gain)
	{
		if (!(gain > 1e-10f))
		{
			return VA_DSP_SILENCE_DB;
		}
		return 20.0f * log10f(gain);
	}

	void
	va_dsp_gain(float *buf, size_t n, float g);

	void
	va_dsp_gain_ramp(float *buf, size_t n, float g0, float g1);

	void
	va_dsp_mix(float *dst, const float *src, size_t n, float g);

	void
	va_dsp_pan(float pan, float *left, float *right);

	void
	va_dsp_clip(float *buf, size_t n);

	void
	va_dsp_soft_clip(float *buf, size_t n);

	float
	va_dsp_peak(const float *buf, size_t n);

	float
	va_dsp_rms(const float *buf, size_t n);

	// ---- sample formats ----

	void
	va_dsp_u8_to_f32(const uint8_t *src, float *dst, size_t n);

	void
	va_dsp_f32_to_u8(const float *src, uint8_t *dst, size_t n);

	void
	va_dsp_s16_to_f32(const int16_t *src, float *dst, size_t n);

	void
	va_dsp_f32_to_s16(const float *src, int16_t *dst, size_t n);

	void
	va_dsp_s24le_to_f32(const uint8_t *src, float *dst, size_t n);

	void
	va_dsp_f32_to_s24le(const float *src, uint8_t *dst, size_t n);

	void
	va_dsp_s32_to_f32(const int32_t *src, float *dst, size_t n);

	void
	va_dsp_f32_to_s32(const float *src, int32_t *dst, size_t n);

	void
	va_dsp_interleave(const float *const *src, float *dst, size_t channels, size_t frames);

	void
	va_dsp_deinterleave(const float *src, float *const *dst, size_t channels, size_t frames);

	// ---- biquad filter ----

	void
	va_dsp_biquad_init(va_dsp_biquad_t *bq);

	bool
	va_dsp_biquad_design(va_dsp_biquad_t *bq, va_dsp_biquad_type_t type, float sample_rate, float freq, float q,
						 float gain_db);

	static inline void
	va_dsp_biquad_reset(va_dsp_biquad_t *bq)
	{
		assert(bq != NULL);
		bq->z1 = 0.0f;
		bq->z2 = 0.0f;
	}

	static inline float
	va_dsp_biquad_tick(va_dsp_biquad_t *bq, float x)
	{
		assert(bq != NULL);
		const float y = bq->b0 * x + bq->z1;
		bq->z1 = bq->b1 * x - bq->a1 * y + bq->z2;
		bq->z2 = bq->b2 * x - bq->a2 * y;
		return y;
	}

	void
	va_dsp_biquad_process(va_dsp_biquad_t *bq, float *buf, size_t n);

	// ---- smoother ----

	bool
	va_dsp_smooth_init(va_dsp_smooth_t *s, float sample_rate, float time_ms, float initial);

	static inline void
	va_dsp_smooth_set(va_dsp_smooth_t *s, float value)
	{
		assert(s != NULL);
		s->y = value;
	}

	static inline float
	va_dsp_smooth_tick(va_dsp_smooth_t *s, float target)
	{
		assert(s != NULL);
		s->y = target + s->coef * (s->y - target);
		return s->y;
	}

#ifdef __cplusplus
}
#endif

#endif // VA_DSP_H

// ================== IMPLEMENTATION ==================
#ifdef VA_DSP_IMPLEMENTATION
#ifndef VA_DSP_IMPLEMENTED
#define VA_DSP_IMPLEMENTED

#include <float.h>

#define VA_DSP__PI 3.14159265358979323846

// ---- levels ----

void
va_dsp_gain(float *buf, size_t n, float g)
{
	assert(n == 0 || buf != NULL);
	for (size_t i = 0; i < n; i++)
	{
		buf[i] *= g;
	}
}

void
va_dsp_gain_ramp(float *buf, size_t n, float g0, float g1)
{
	assert(n == 0 || buf != NULL);
	const float step = n > 0 ? (g1 - g0) / (float)n : 0.0f;
	for (size_t i = 0; i < n; i++)
	{
		buf[i] *= g0 + step * (float)i;
	}
}

void
va_dsp_mix(float *dst, const float *src, size_t n, float g)
{
	assert(n == 0 || (dst != NULL && src != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] += src[i] * g;
	}
}

void
va_dsp_pan(float pan, float *left, float *right)
{
	assert(left != NULL && right != NULL);
	if (pan != pan)
	{
		pan = 0.0f;
	}
	else if (pan < -1.0f)
	{
		pan = -1.0f;
	}
	else if (pan > 1.0f)
	{
		pan = 1.0f;
	}
	const float angle = (pan + 1.0f) * (float)(VA_DSP__PI / 4.0);
	*left = cosf(angle);
	*right = sinf(angle);
}

void
va_dsp_clip(float *buf, size_t n)
{
	assert(n == 0 || buf != NULL);
	for (size_t i = 0; i < n; i++)
	{
		const float x = buf[i];
		buf[i] = x != x ? 0.0f : (x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x));
	}
}

void
va_dsp_soft_clip(float *buf, size_t n)
{
	assert(n == 0 || buf != NULL);
	// y = x - (4/27) x^3 has slope 1 at 0 and reaches y = 1 with slope 0 at x = 1.5.
	for (size_t i = 0; i < n; i++)
	{
		const float x = buf[i];
		if (x != x)
		{
			buf[i] = 0.0f;
		}
		else if (x >= 1.5f)
		{
			buf[i] = 1.0f;
		}
		else if (x <= -1.5f)
		{
			buf[i] = -1.0f;
		}
		else
		{
			buf[i] = x - (4.0f / 27.0f) * x * x * x;
		}
	}
}

float
va_dsp_peak(const float *buf, size_t n)
{
	assert(n == 0 || buf != NULL);
	float peak = 0.0f;
	for (size_t i = 0; i < n; i++)
	{
		const float a = fabsf(buf[i]);
		if (a > peak)
		{
			peak = a;
		}
	}
	return peak;
}

float
va_dsp_rms(const float *buf, size_t n)
{
	assert(n == 0 || buf != NULL);
	if (n == 0)
	{
		return 0.0f;
	}
	double sum = 0.0;
	for (size_t i = 0; i < n; i++)
	{
		sum += (double)buf[i] * (double)buf[i];
	}
	return (float)sqrt(sum / (double)n);
}

// ---- sample formats ----

// x * scale rounded to nearest and clamped to [-scale, scale - 1]; NaN gives 0.
static int32_t
va_dsp__quant(float x, double scale)
{
	const double v = (double)x * scale;
	if (v != v)
	{
		return 0;
	}
	if (v >= scale - 1.0)
	{
		return (int32_t)(scale - 1.0);
	}
	if (v <= -scale)
	{
		return (int32_t)(-scale);
	}
	return (int32_t)floor(v + 0.5);
}

void
va_dsp_u8_to_f32(const uint8_t *src, float *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = (float)((int)src[i] - 128) / 128.0f;
	}
}

void
va_dsp_f32_to_u8(const float *src, uint8_t *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = (uint8_t)(va_dsp__quant(src[i], 128.0) + 128);
	}
}

void
va_dsp_s16_to_f32(const int16_t *src, float *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = (float)src[i] / 32768.0f;
	}
}

void
va_dsp_f32_to_s16(const float *src, int16_t *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = (int16_t)va_dsp__quant(src[i], 32768.0);
	}
}

void
va_dsp_s24le_to_f32(const uint8_t *src, float *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		const uint8_t *p = src + 3 * i;
		int32_t v = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
		if (v >= 0x800000)
		{
			v -= 0x1000000;
		}
		dst[i] = (float)v / 8388608.0f;
	}
}

void
va_dsp_f32_to_s24le(const float *src, uint8_t *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		const uint32_t v = (uint32_t)va_dsp__quant(src[i], 8388608.0);
		dst[3 * i] = (uint8_t)(v & 0xFFu);
		dst[3 * i + 1] = (uint8_t)((v >> 8) & 0xFFu);
		dst[3 * i + 2] = (uint8_t)((v >> 16) & 0xFFu);
	}
}

void
va_dsp_s32_to_f32(const int32_t *src, float *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = (float)((double)src[i] / 2147483648.0);
	}
}

void
va_dsp_f32_to_s32(const float *src, int32_t *dst, size_t n)
{
	assert(n == 0 || (src != NULL && dst != NULL));
	for (size_t i = 0; i < n; i++)
	{
		dst[i] = va_dsp__quant(src[i], 2147483648.0);
	}
}

void
va_dsp_interleave(const float *const *src, float *dst, size_t channels, size_t frames)
{
	assert(channels > 0 && src != NULL);
	assert(frames == 0 || dst != NULL);
	for (size_t c = 0; c < channels; c++)
	{
		assert(frames == 0 || src[c] != NULL);
		for (size_t f = 0; f < frames; f++)
		{
			dst[f * channels + c] = src[c][f];
		}
	}
}

void
va_dsp_deinterleave(const float *src, float *const *dst, size_t channels, size_t frames)
{
	assert(channels > 0 && dst != NULL);
	assert(frames == 0 || src != NULL);
	for (size_t c = 0; c < channels; c++)
	{
		assert(frames == 0 || dst[c] != NULL);
		for (size_t f = 0; f < frames; f++)
		{
			dst[c][f] = src[f * channels + c];
		}
	}
}

// ---- biquad filter ----

void
va_dsp_biquad_init(va_dsp_biquad_t *bq)
{
	assert(bq != NULL);
	bq->b0 = 1.0f;
	bq->b1 = 0.0f;
	bq->b2 = 0.0f;
	bq->a1 = 0.0f;
	bq->a2 = 0.0f;
	bq->z1 = 0.0f;
	bq->z2 = 0.0f;
}

// Finite and small enough to be stored in a float.
static bool
va_dsp__fits_float(double v)
{
	return v == v && v >= -(double)FLT_MAX && v <= (double)FLT_MAX;
}

bool
va_dsp_biquad_design(va_dsp_biquad_t *bq, va_dsp_biquad_type_t type, float sample_rate, float freq, float q,
					 float gain_db)
{
	assert(bq != NULL);
	if (!va_dsp__fits_float((double)sample_rate) || !va_dsp__fits_float((double)freq) ||
		!va_dsp__fits_float((double)q) || !va_dsp__fits_float((double)gain_db))
	{
		return false;
	}
	if (!(sample_rate > 0.0f) || !(freq > 0.0f) || !(freq < sample_rate * 0.5f) || !(q > 0.0f))
	{
		return false;
	}

	const double w0 = 2.0 * VA_DSP__PI * (double)freq / (double)sample_rate;
	const double c = cos(w0);
	const double alpha = sin(w0) / (2.0 * (double)q);
	const double amp = pow(10.0, (double)gain_db / 40.0);
	double b0;
	double b1;
	double b2;
	double a0;
	double a1;
	double a2;

	switch (type)
	{
	case VA_DSP_BIQUAD_LOWPASS:
		b0 = (1.0 - c) / 2.0;
		b1 = 1.0 - c;
		b2 = b0;
		a0 = 1.0 + alpha;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha;
		break;
	case VA_DSP_BIQUAD_HIGHPASS:
		b0 = (1.0 + c) / 2.0;
		b1 = -(1.0 + c);
		b2 = b0;
		a0 = 1.0 + alpha;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha;
		break;
	case VA_DSP_BIQUAD_BANDPASS:
		b0 = alpha;
		b1 = 0.0;
		b2 = -alpha;
		a0 = 1.0 + alpha;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha;
		break;
	case VA_DSP_BIQUAD_NOTCH:
		b0 = 1.0;
		b1 = -2.0 * c;
		b2 = 1.0;
		a0 = 1.0 + alpha;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha;
		break;
	case VA_DSP_BIQUAD_ALLPASS:
		b0 = 1.0 - alpha;
		b1 = -2.0 * c;
		b2 = 1.0 + alpha;
		a0 = 1.0 + alpha;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha;
		break;
	case VA_DSP_BIQUAD_PEAK:
		b0 = 1.0 + alpha * amp;
		b1 = -2.0 * c;
		b2 = 1.0 - alpha * amp;
		a0 = 1.0 + alpha / amp;
		a1 = -2.0 * c;
		a2 = 1.0 - alpha / amp;
		break;
	case VA_DSP_BIQUAD_LOWSHELF:
	{
		const double t = 2.0 * sqrt(amp) * alpha;
		b0 = amp * ((amp + 1.0) - (amp - 1.0) * c + t);
		b1 = 2.0 * amp * ((amp - 1.0) - (amp + 1.0) * c);
		b2 = amp * ((amp + 1.0) - (amp - 1.0) * c - t);
		a0 = (amp + 1.0) + (amp - 1.0) * c + t;
		a1 = -2.0 * ((amp - 1.0) + (amp + 1.0) * c);
		a2 = (amp + 1.0) + (amp - 1.0) * c - t;
		break;
	}
	case VA_DSP_BIQUAD_HIGHSHELF:
	{
		const double t = 2.0 * sqrt(amp) * alpha;
		b0 = amp * ((amp + 1.0) + (amp - 1.0) * c + t);
		b1 = -2.0 * amp * ((amp - 1.0) + (amp + 1.0) * c);
		b2 = amp * ((amp + 1.0) + (amp - 1.0) * c - t);
		a0 = (amp + 1.0) - (amp - 1.0) * c + t;
		a1 = 2.0 * ((amp - 1.0) - (amp + 1.0) * c);
		a2 = (amp + 1.0) - (amp - 1.0) * c - t;
		break;
	}
	default:
		return false;
	}

	if (!(a0 > 0.0) || !va_dsp__fits_float(a0))
	{
		return false;
	}
	b0 /= a0;
	b1 /= a0;
	b2 /= a0;
	a1 /= a0;
	a2 /= a0;
	if (!va_dsp__fits_float(b0) || !va_dsp__fits_float(b1) || !va_dsp__fits_float(b2) || !va_dsp__fits_float(a1) ||
		!va_dsp__fits_float(a2))
	{
		return false;
	}
	bq->b0 = (float)b0;
	bq->b1 = (float)b1;
	bq->b2 = (float)b2;
	bq->a1 = (float)a1;
	bq->a2 = (float)a2;
	return true;
}

void
va_dsp_biquad_process(va_dsp_biquad_t *bq, float *buf, size_t n)
{
	assert(bq != NULL);
	assert(n == 0 || buf != NULL);
	for (size_t i = 0; i < n; i++)
	{
		buf[i] = va_dsp_biquad_tick(bq, buf[i]);
	}
	if (fabsf(bq->z1) < 1e-30f)
	{
		bq->z1 = 0.0f;
	}
	if (fabsf(bq->z2) < 1e-30f)
	{
		bq->z2 = 0.0f;
	}
}

// ---- smoother ----

bool
va_dsp_smooth_init(va_dsp_smooth_t *s, float sample_rate, float time_ms, float initial)
{
	assert(s != NULL);
	if (!va_dsp__fits_float((double)sample_rate) || !va_dsp__fits_float((double)time_ms) ||
		!va_dsp__fits_float((double)initial) || !(sample_rate > 0.0f) || !(time_ms >= 0.0f))
	{
		return false;
	}
	const double samples = (double)time_ms * 0.001 * (double)sample_rate;
	s->coef = samples > 0.0 ? (float)exp(-1.0 / samples) : 0.0f;
	s->y = initial;
	return true;
}

#endif // VA_DSP_IMPLEMENTED
#endif // VA_DSP_IMPLEMENTATION
