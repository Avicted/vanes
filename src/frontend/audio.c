// vanes frontend: sound. The emulation writes a frame's samples into a ring buffer through a resampler, and
// raylib's audio thread reads them out. The picture sets the pace (a vsync or a timer); the resampler nudges
// the playback rate by up to 0.5 % to keep the ring about half full, so the small difference between the
// NES's 60.10 Hz and the monitor's 60 Hz (or the sound card's clock) never turns into a click.
#include "fe.h"

#include <stdatomic.h>
#include <stdint.h>

#define AUDIO_PERIOD 1024  // samples raylib's mixer asks for at a time
#define RING_CAP	 16384 // a power of two
#define RING_TARGET                                                                                                    \
	5000				// the fill the rate control aims for: the sound card takes its samples in bursts of
						// up to ~3600 (75 ms) at a time, and the ring has to cover a whole burst
#define RING_PRIME 1000 // below this the ring has run dry: pad it with silence back up to the target
#define RATE_RANGE 0.005f

static struct
{
	AudioStream stream;
	bool ready;
	int16_t ring[RING_CAP];
	atomic_uint head; // written by the emulation thread
	atomic_uint tail; // written by the audio thread
	atomic_uint underruns;
	float pos; // the resampler's position between `prev` and the next sample, in input samples
	float prev;
} au;

// Runs on raylib's audio thread.
static void
audio_callback(void *buffer, unsigned frames)
{
	int16_t *out = buffer;
	unsigned tail = atomic_load_explicit(&au.tail, memory_order_relaxed);
	const unsigned head = atomic_load_explicit(&au.head, memory_order_acquire);
	for (unsigned i = 0; i < frames; i++)
	{
		if (tail != head)
		{
			out[i] = au.ring[tail & (RING_CAP - 1)];
			tail++;
		}
		else
		{
			out[i] = 0; // underrun
			atomic_fetch_add_explicit(&au.underruns, 1, memory_order_relaxed);
		}
	}
	atomic_store_explicit(&au.tail, tail, memory_order_release);
}

bool
audio_init(const settings_t *cfg)
{
	InitAudioDevice();
	if (!IsAudioDeviceReady())
	{
		return false;
	}
	SetAudioStreamBufferSizeDefault(AUDIO_PERIOD);
	au.stream = LoadAudioStream(NES_SAMPLE_RATE, 16, 1);
	SetAudioStreamCallback(au.stream, audio_callback);
	PlayAudioStream(au.stream);
	audio_set_volume(cfg);
	au.ready = true;
	return true;
}

void
audio_set_volume(const settings_t *cfg)
{
	SetMasterVolume(cfg->mute ? 0.0f : (float)cfg->volume / 10.0f);
}

void
audio_close(void)
{
	if (au.ready)
	{
		UnloadAudioStream(au.stream);
		au.ready = false;
	}
	CloseAudioDevice();
}

static void
ring_put(int16_t sample, unsigned *head)
{
	const unsigned tail = atomic_load_explicit(&au.tail, memory_order_acquire);
	if (*head - tail < RING_CAP)
	{
		au.ring[*head & (RING_CAP - 1)] = sample;
		(*head)++;
	}
}

void
audio_discard(nes_t *nes)
{
	int16_t chunk[AUDIO_PERIOD];
	while (nes_apu_drain(&nes->apu, chunk, AUDIO_PERIOD) != 0)
	{
	}
}

void
audio_feed(nes_t *nes)
{
	if (!au.ready)
	{
		audio_discard(nes);
		return;
	}
	unsigned head = atomic_load_explicit(&au.head, memory_order_relaxed);
	const unsigned tail = atomic_load_explicit(&au.tail, memory_order_acquire);
	const unsigned fill = head - tail;
	if (fill < RING_PRIME)
	{
		for (unsigned i = fill; i < RING_TARGET; i++)
		{
			ring_put(0, &head);
		}
	}

	// Fewer output samples per input sample (a step above 1) when the ring is too full, more when it is low.
	float err = ((float)(head - tail) - RING_TARGET) / RING_TARGET;
	err = err > 1.0f ? 1.0f : err < -1.0f ? -1.0f : err;
	const float step = 1.0f + RATE_RANGE * err;

	int16_t chunk[AUDIO_PERIOD];
	size_t n;
	while ((n = nes_apu_drain(&nes->apu, chunk, AUDIO_PERIOD)) != 0)
	{
		for (size_t i = 0; i < n; i++)
		{
			const float x = (float)chunk[i];
			while (au.pos < 1.0f)
			{
				ring_put((int16_t)(au.prev + (x - au.prev) * au.pos), &head);
				au.pos += step;
			}
			au.pos -= 1.0f;
			au.prev = x;
		}
	}
	atomic_store_explicit(&au.head, head, memory_order_release);
}

void
audio_play(const int16_t *samples, size_t n)
{
	if (!au.ready)
	{
		return;
	}
	unsigned head = atomic_load_explicit(&au.head, memory_order_relaxed);
	const unsigned tail = atomic_load_explicit(&au.tail, memory_order_acquire);
	const unsigned fill = head - tail;
	for (unsigned i = fill; i < RING_TARGET && fill < RING_PRIME; i++)
	{
		ring_put(0, &head);
	}
	for (size_t i = 0; i < n; i++)
	{
		ring_put(samples[i], &head);
	}
	atomic_store_explicit(&au.head, head, memory_order_release);
}

void
audio_stats(unsigned *fill, unsigned *underruns)
{
	*fill = atomic_load(&au.head) - atomic_load(&au.tail);
	*underruns = atomic_load(&au.underruns);
}
