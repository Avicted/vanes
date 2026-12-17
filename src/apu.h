// The 2A03's audio unit: two pulse channels, triangle, noise and DMC, stepped once per CPU cycle.
// The core never touches an audio device: it mixes into a ring of int16_t samples that the frontend
// drains.
#ifndef NES_APU_H
#define NES_APU_H

#include "va.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NES_CPU_HZ		1789773u // NTSC
#define NES_SAMPLE_RATE 48000u
#define NES_AUDIO_RING	16384u // samples; a power of two
#define NES_IRQ_FRAME	0x01u  // bits of apu.irq (and of cpu.irq)
#define NES_IRQ_DMC		0x02u
#define NES_IRQ_MAPPER	0x04u // the cartridge's line, copied in by the console

typedef struct nes_envelope_s
{
	bool start;
	bool loop;	   // also the length counter halt
	bool constant; // volume is `period`, not the decay level
	uint8_t period;
	uint8_t divider;
	uint8_t decay;
} nes_envelope_t;

typedef struct nes_pulse_s
{
	bool enabled;
	bool second; // channel 2 negates the sweep with two's complement
	uint8_t duty;
	uint8_t seq;
	uint16_t timer;
	uint16_t period;
	uint8_t length;
	nes_envelope_t env;
	bool sweep_on;
	bool sweep_negate;
	bool sweep_reload;
	uint8_t sweep_period;
	uint8_t sweep_shift;
	uint8_t sweep_divider;
} nes_pulse_t;

typedef struct nes_triangle_s
{
	bool enabled;
	bool control; // also the length counter halt
	bool reload;
	uint8_t linear_reload;
	uint8_t linear;
	uint8_t seq;
	uint16_t timer;
	uint16_t period;
	uint8_t length;
} nes_triangle_t;

typedef struct nes_noise_s
{
	bool enabled;
	bool mode; // short sequence
	uint16_t shift;
	uint16_t timer;
	uint16_t period;
	uint8_t length;
	nes_envelope_t env;
} nes_noise_t;

typedef struct nes_dmc_s
{
	bool irq_enable;
	bool loop;
	bool silence;
	bool buffer_full;
	uint8_t buffer;
	uint8_t shift;
	uint8_t bits;
	uint8_t level;
	uint16_t timer;
	uint16_t period;
	uint16_t addr;
	uint16_t length;
	uint16_t sample_addr;
	uint16_t sample_length;
} nes_dmc_t;

typedef struct nes_apu_s
{
	nes_pulse_t pulse[2];
	nes_triangle_t tri;
	nes_noise_t noise;
	nes_dmc_t dmc;

	bool five_step;
	bool irq_inhibit;
	uint32_t fc_cycle;	 // CPU cycles into the frame sequence
	int fc_delay;		 // cycles until a $4017 write restarts the sequence (0: none)
	bool fc_delay_mode5; // the pending write selected 5-step mode
	bool odd;			 // the pulse and noise timers run on every second CPU cycle
	// A write to a length halt flag or length reload (pulse 1, pulse 2, triangle, noise) takes effect after the next
	// cycle's length clock. A reload of a non-zero length counter in the cycle that clocks it is ignored
	// (`len_clocked` bits).
	bool halt_pending[4];
	bool halt_value[4];
	bool reload_pending[4];
	uint8_t reload_value[4];
	uint8_t len_clocked;
	uint32_t irq; // NES_IRQ_* bits asserted right now

	// The DMC reads sample bytes through this. An empty buffer raises `dmc_request`; the machine halts the CPU,
	// reads the byte (`nes_apu_dmc_complete`) and counts the cycles that costs.
	uint8_t (*read)(void *ctx, uint16_t addr);
	void *read_ctx;
	bool dmc_request;

	// Mixer and output chain.
	float pulse_table[31];
	uint32_t sample_rate;
	uint32_t phase;
	float acc;
	uint32_t acc_n;
	va_dsp_biquad_t hp37, hp14, lp14k;
	int16_t ring[NES_AUDIO_RING];
	uint32_t head; // free-running write and read positions
	uint32_t tail;
} nes_apu_t;

// Does the DMC's sample fetch that `dmc_request` asked for: reads the byte at the sample address.
void
nes_apu_dmc_complete(nes_apu_t *a);

// `read` fetches DMC sample bytes. sample_rate is the output rate of the sample ring.
void
nes_apu_init(nes_apu_t *a, uint32_t sample_rate, uint8_t (*read)(void *, uint16_t), void *read_ctx);

// What the reset line does: $4015 = 0, and the frame counter is restarted with its last mode.
void
nes_apu_reset(nes_apu_t *a);

// One CPU cycle.
void
nes_apu_tick(nes_apu_t *a);

uint8_t
nes_apu_read_status(nes_apu_t *a);

// $4000-$4013, $4015 and $4017.
void
nes_apu_write(nes_apu_t *a, uint16_t addr, uint8_t value);

// Mixer output in 0..1 for the current channel levels (before the filters).
float
nes_apu_mix(const nes_apu_t *a);

// Samples waiting in the ring.
size_t
nes_apu_available(const nes_apu_t *a);

// Moves up to `max` samples out of the ring; returns how many.
size_t
nes_apu_drain(nes_apu_t *a, int16_t *dst, size_t max);

#endif
