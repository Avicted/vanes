#include "apu.h"

#include <math.h>
#include <string.h>

static const uint8_t length_table[32] = {10, 254, 20, 2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
										 12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const uint8_t duty_table[4][8] = {
	{0, 1, 0, 0, 0, 0, 0, 0}, {0, 1, 1, 0, 0, 0, 0, 0}, {0, 1, 1, 1, 1, 0, 0, 0}, {1, 0, 0, 1, 1, 1, 1, 1}};
static const uint16_t noise_periods[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
static const uint16_t dmc_rates[16] = {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};

// Frame sequence positions, in CPU cycles.
#define FC_Q1	7457u
#define FC_H1	14913u
#define FC_Q3	22371u
#define FC_END4 29830u
#define FC_H2_5 37281u
#define FC_END5 37282u

// ---- envelope and length ----

static void
envelope_clock(nes_envelope_t *e)
{
	if (e->start)
	{
		e->start = false;
		e->decay = 15;
		e->divider = e->period;
	}
	else if (e->divider == 0)
	{
		e->divider = e->period;
		if (e->decay > 0)
		{
			e->decay--;
		}
		else if (e->loop)
		{
			e->decay = 15;
		}
	}
	else
	{
		e->divider--;
	}
}

static uint8_t
envelope_volume(const nes_envelope_t *e)
{
	return e->constant ? e->period : e->decay;
}

static void
envelope_write(nes_envelope_t *e, uint8_t v)
{
	e->loop = (v & 0x20u) != 0;
	e->constant = (v & 0x10u) != 0;
	e->period = v & 0x0Fu;
}

static void
length_clock(uint8_t *length, bool halt)
{
	if (*length > 0 && !halt)
	{
		(*length)--;
	}
}

// ---- pulse ----

static unsigned
sweep_target(const nes_pulse_t *p)
{
	const unsigned change = (unsigned)p->period >> p->sweep_shift;
	if (!p->sweep_negate)
	{
		return p->period + change;
	}
	const unsigned sub = p->second ? change : change + 1u; // channel 1 uses one's complement
	return p->period > sub ? p->period - sub : 0;
}

static bool
pulse_muted(const nes_pulse_t *p)
{
	return p->period < 8 || sweep_target(p) > 0x7FFu;
}

static void
sweep_clock(nes_pulse_t *p)
{
	if (p->sweep_divider == 0 && p->sweep_on && p->sweep_shift != 0 && !pulse_muted(p))
	{
		p->period = (uint16_t)sweep_target(p);
	}
	if (p->sweep_divider == 0 || p->sweep_reload)
	{
		p->sweep_divider = p->sweep_period;
		p->sweep_reload = false;
	}
	else
	{
		p->sweep_divider--;
	}
}

static unsigned
pulse_out(const nes_pulse_t *p)
{
	if (p->length == 0 || pulse_muted(p) || duty_table[p->duty][p->seq] == 0)
	{
		return 0;
	}
	return envelope_volume(&p->env);
}

static void
pulse_tick(nes_pulse_t *p)
{
	if (p->timer == 0)
	{
		p->timer = p->period;
		p->seq = (uint8_t)((p->seq + 1u) & 7u);
	}
	else
	{
		p->timer--;
	}
}

static void
pulse_write(nes_pulse_t *p, unsigned reg, uint8_t v)
{
	switch (reg)
	{
	case 0:
		p->duty = v >> 6;
		envelope_write(&p->env, v);
		break;
	case 1:
		p->sweep_on = (v & 0x80u) != 0;
		p->sweep_period = (v >> 4) & 7u;
		p->sweep_negate = (v & 0x08u) != 0;
		p->sweep_shift = v & 7u;
		p->sweep_reload = true;
		break;
	case 2:
		p->period = (uint16_t)((p->period & 0x700u) | v);
		break;
	default:
		p->period = (uint16_t)((p->period & 0x0FFu) | ((v & 7u) << 8));
		if (p->enabled)
		{
			p->length = length_table[v >> 3];
		}
		p->seq = 0;
		p->env.start = true;
		break;
	}
}

// ---- triangle ----

static void
triangle_linear_clock(nes_triangle_t *t)
{
	if (t->reload)
	{
		t->linear = t->linear_reload;
	}
	else if (t->linear > 0)
	{
		t->linear--;
	}
	if (!t->control)
	{
		t->reload = false;
	}
}

static unsigned
triangle_out(const nes_triangle_t *t)
{
	return t->seq < 16 ? 15u - t->seq : (unsigned)t->seq - 16u;
}

static void
triangle_tick(nes_triangle_t *t)
{
	if (t->timer == 0)
	{
		t->timer = t->period;
		// Periods under 2 are ultrasonic; real hardware pops, here the level just holds.
		if (t->length > 0 && t->linear > 0 && t->period >= 2)
		{
			t->seq = (uint8_t)((t->seq + 1u) & 31u);
		}
	}
	else
	{
		t->timer--;
	}
}

// ---- noise ----

static void
noise_tick(nes_noise_t *n)
{
	if (n->timer == 0)
	{
		n->timer = n->period;
		const unsigned tap = n->mode ? 6u : 1u;
		const unsigned fb = (n->shift ^ (n->shift >> tap)) & 1u;
		n->shift = (uint16_t)((n->shift >> 1) | (fb << 14));
	}
	else
	{
		n->timer--;
	}
}

static unsigned
noise_out(const nes_noise_t *n)
{
	return (n->length == 0 || (n->shift & 1u) != 0) ? 0 : envelope_volume(&n->env);
}

// ---- DMC ----

static void
dmc_restart(nes_dmc_t *d)
{
	d->addr = d->sample_addr;
	d->length = d->sample_length;
}

// The buffer is empty: ask the machine for a sample byte (the DMA halts the CPU, see nes.c).
static void
dmc_fetch(nes_apu_t *a)
{
	if (!a->dmc.buffer_full && a->dmc.length != 0)
	{
		a->dmc_request = true;
	}
}

void
nes_apu_dmc_complete(nes_apu_t *a)
{
	nes_dmc_t *d = &a->dmc;
	a->dmc_request = false;
	if (d->buffer_full || d->length == 0)
	{
		return;
	}
	d->buffer = a->read(a->read_ctx, d->addr);
	d->buffer_full = true;
	d->addr = (uint16_t)((d->addr + 1u) | 0x8000u);
	if (--d->length == 0)
	{
		if (d->loop)
		{
			dmc_restart(d);
		}
		else if (d->irq_enable)
		{
			a->irq |= NES_IRQ_DMC;
		}
	}
}

static void
dmc_tick(nes_apu_t *a)
{
	nes_dmc_t *d = &a->dmc;
	if (d->timer > 0)
	{
		d->timer--;
		return;
	}
	d->timer = (uint16_t)(d->period - 1u);
	if (!d->silence)
	{
		if ((d->shift & 1u) != 0)
		{
			if (d->level <= 125)
			{
				d->level = (uint8_t)(d->level + 2u);
			}
		}
		else if (d->level >= 2)
		{
			d->level = (uint8_t)(d->level - 2u);
		}
		d->shift >>= 1;
	}
	if (--d->bits == 0)
	{
		d->bits = 8;
		if (d->buffer_full)
		{
			d->silence = false;
			d->shift = d->buffer;
			d->buffer_full = false;
			dmc_fetch(a);
		}
		else
		{
			d->silence = true;
		}
	}
}

// ---- frame sequence ----

static void
clock_quarter(nes_apu_t *a)
{
	envelope_clock(&a->pulse[0].env);
	envelope_clock(&a->pulse[1].env);
	envelope_clock(&a->noise.env);
	triangle_linear_clock(&a->tri);
}

static void
clock_half(nes_apu_t *a)
{
	for (unsigned i = 0; i < 2; i++)
	{
		a->len_clocked |= a->pulse[i].length > 0 ? 1u << i : 0u;
		length_clock(&a->pulse[i].length, a->pulse[i].env.loop);
		sweep_clock(&a->pulse[i]);
	}
	a->len_clocked |= a->tri.length > 0 ? 4u : 0u;
	length_clock(&a->tri.length, a->tri.control);
	a->len_clocked |= a->noise.length > 0 ? 8u : 0u;
	length_clock(&a->noise.length, a->noise.env.loop);
}

static void
frame_tick(nes_apu_t *a)
{
	if (a->fc_delay > 0)
	{
		a->fc_delay--;
		if (a->fc_delay == 0)
		{
			a->fc_cycle = 0;
			if (a->fc_delay_mode5)
			{
				clock_quarter(a);
				clock_half(a);
			}
			return;
		}
	}
	a->fc_cycle++;
	switch (a->fc_cycle)
	{
	case FC_Q1:
	case FC_Q3:
		clock_quarter(a);
		break;
	case FC_H1:
		clock_quarter(a);
		clock_half(a);
		break;
	default:
		break;
	}
	if (!a->five_step)
	{
		if (a->fc_cycle >= FC_END4 - 2 && !a->irq_inhibit)
		{
			a->irq |= NES_IRQ_FRAME;
		}
		if (a->fc_cycle == FC_END4 - 1)
		{
			clock_quarter(a);
			clock_half(a);
		}
		else if (a->fc_cycle >= FC_END4)
		{
			a->fc_cycle = 0;
		}
	}
	else if (a->fc_cycle == FC_H2_5)
	{
		clock_quarter(a);
		clock_half(a);
	}
	else if (a->fc_cycle >= FC_END5)
	{
		a->fc_cycle = 0;
	}
}

// ---- mixer ----

// The exact triangle, noise and DMC term of the nonlinear mixer.
static float
tnd_level(const nes_apu_t *a)
{
	const float sum = (float)triangle_out(&a->tri) / 8227.0f + (float)noise_out(&a->noise) / 12241.0f +
					  (float)a->dmc.level / 22638.0f;
	return sum == 0.0f ? 0.0f : 159.79f / (1.0f / sum + 100.0f);
}

float
nes_apu_mix(const nes_apu_t *a)
{
	const unsigned p = pulse_out(&a->pulse[0]) + pulse_out(&a->pulse[1]);
	return a->pulse_table[p] + tnd_level(a);
}

static void
emit(nes_apu_t *a, float x)
{
	x = va_dsp_biquad_tick(&a->hp37, x);
	x = va_dsp_biquad_tick(&a->hp14, x);
	x = va_dsp_biquad_tick(&a->lp14k, x);
	x *= 1.6f; // the full mix is about 0.6 peak to peak after the high-pass
	va_dsp_clip(&x, 1);
	int16_t s = 0;
	va_dsp_f32_to_s16(&x, &s, 1);
	if (a->head - a->tail >= NES_AUDIO_RING)
	{
		a->tail++; // the frontend fell behind: drop the oldest
	}
	a->ring[a->head++ & (NES_AUDIO_RING - 1u)] = s;
}

// Applies the halt flag writes of the previous cycle (they land after this cycle's length clock).
static void
halt_apply(nes_apu_t *a)
{
	bool *flag[4] = {&a->pulse[0].env.loop, &a->pulse[1].env.loop, &a->tri.control, &a->noise.env.loop};
	uint8_t *length[4] = {&a->pulse[0].length, &a->pulse[1].length, &a->tri.length, &a->noise.length};
	for (unsigned i = 0; i < 4; i++)
	{
		if (a->reload_pending[i])
		{
			if ((a->len_clocked & (1u << i)) == 0)
			{
				*length[i] = a->reload_value[i];
			}
			a->reload_pending[i] = false;
		}
		if (a->halt_pending[i])
		{
			*flag[i] = a->halt_value[i];
			a->halt_pending[i] = false;
		}
	}
}

void
nes_apu_tick(nes_apu_t *a)
{
	a->odd = !a->odd;
	a->len_clocked = 0;
	if (a->odd)
	{
		pulse_tick(&a->pulse[0]);
		pulse_tick(&a->pulse[1]);
		noise_tick(&a->noise);
	}
	triangle_tick(&a->tri);
	dmc_tick(a);
	frame_tick(a);
	halt_apply(a);

	a->acc += nes_apu_mix(a);
	a->acc_n++;
	a->phase += a->sample_rate;
	if (a->phase >= NES_CPU_HZ)
	{
		a->phase -= NES_CPU_HZ;
		emit(a, a->acc / (float)a->acc_n);
		a->acc = 0;
		a->acc_n = 0;
	}
}

// ---- registers ----

uint8_t
nes_apu_read_status(nes_apu_t *a)
{
	uint8_t v = 0;
	v |= a->pulse[0].length > 0 ? 0x01u : 0;
	v |= a->pulse[1].length > 0 ? 0x02u : 0;
	v |= a->tri.length > 0 ? 0x04u : 0;
	v |= a->noise.length > 0 ? 0x08u : 0;
	v |= a->dmc.length > 0 ? 0x10u : 0;
	v |= (a->irq & NES_IRQ_FRAME) != 0 ? 0x40u : 0;
	v |= (a->irq & NES_IRQ_DMC) != 0 ? 0x80u : 0;
	a->irq &= ~NES_IRQ_FRAME;
	return v;
}

static void
write_status(nes_apu_t *a, uint8_t v)
{
	a->pulse[0].enabled = (v & 0x01u) != 0;
	a->pulse[1].enabled = (v & 0x02u) != 0;
	a->tri.enabled = (v & 0x04u) != 0;
	a->noise.enabled = (v & 0x08u) != 0;
	if (!a->pulse[0].enabled)
	{
		a->pulse[0].length = 0;
	}
	if (!a->pulse[1].enabled)
	{
		a->pulse[1].length = 0;
	}
	if (!a->tri.enabled)
	{
		a->tri.length = 0;
	}
	if (!a->noise.enabled)
	{
		a->noise.length = 0;
	}
	memset(a->reload_pending, 0, sizeof a->reload_pending);
	a->irq &= ~NES_IRQ_DMC;
	if ((v & 0x10u) == 0)
	{
		a->dmc.length = 0;
	}
	else if (a->dmc.length == 0)
	{
		dmc_restart(&a->dmc);
		dmc_fetch(a);
	}
}

// Keeps `*flag` at its old value and queues the new one for after the next length clock.
static void
delay_halt(nes_apu_t *a, unsigned ch, bool *flag, bool old)
{
	a->halt_value[ch] = *flag;
	a->halt_pending[ch] = true;
	*flag = old;
}

// Same for a length reload: `*length` keeps its old value until the next cycle's length clock has run.
static void
delay_reload(nes_apu_t *a, unsigned ch, uint8_t *length, uint8_t old)
{
	a->reload_value[ch] = *length;
	a->reload_pending[ch] = true;
	*length = old;
}

void
nes_apu_write(nes_apu_t *a, uint16_t addr, uint8_t v)
{
	switch (addr)
	{
	case 0x4000:
	case 0x4001:
	case 0x4002:
	case 0x4003:
	case 0x4004:
	case 0x4005:
	case 0x4006:
	case 0x4007:
	{
		const unsigned ch = (addr >> 2) & 1u;
		nes_pulse_t *p = &a->pulse[ch];
		const bool halt = p->env.loop;
		const uint8_t length = p->length;
		pulse_write(p, addr & 3u, v);
		if ((addr & 3u) == 0)
		{
			delay_halt(a, ch, &p->env.loop, halt);
		}
		else if ((addr & 3u) == 3 && p->enabled)
		{
			delay_reload(a, ch, &p->length, length);
		}
		break;
	}
	case 0x4008:
	{
		const bool halt = a->tri.control;
		a->tri.control = (v & 0x80u) != 0;
		delay_halt(a, 2, &a->tri.control, halt);
	}
		a->tri.linear_reload = v & 0x7Fu;
		break;
	case 0x400A:
		a->tri.period = (uint16_t)((a->tri.period & 0x700u) | v);
		break;
	case 0x400B:
		a->tri.period = (uint16_t)((a->tri.period & 0x0FFu) | ((v & 7u) << 8));
		if (a->tri.enabled)
		{
			const uint8_t length = a->tri.length;
			a->tri.length = length_table[v >> 3];
			delay_reload(a, 2, &a->tri.length, length);
		}
		a->tri.reload = true;
		break;
	case 0x400C:
	{
		const bool halt = a->noise.env.loop;
		envelope_write(&a->noise.env, v);
		delay_halt(a, 3, &a->noise.env.loop, halt);
		break;
	}
	case 0x400E:
		a->noise.mode = (v & 0x80u) != 0;
		a->noise.period = (uint16_t)(noise_periods[v & 0x0Fu] - 1u);
		break;
	case 0x400F:
		if (a->noise.enabled)
		{
			const uint8_t length = a->noise.length;
			a->noise.length = length_table[v >> 3];
			delay_reload(a, 3, &a->noise.length, length);
		}
		a->noise.env.start = true;
		break;
	case 0x4010:
		a->dmc.irq_enable = (v & 0x80u) != 0;
		a->dmc.loop = (v & 0x40u) != 0;
		a->dmc.period = dmc_rates[v & 0x0Fu];
		if (!a->dmc.irq_enable)
		{
			a->irq &= ~NES_IRQ_DMC;
		}
		break;
	case 0x4011:
		a->dmc.level = v & 0x7Fu;
		break;
	case 0x4012:
		a->dmc.sample_addr = (uint16_t)(0xC000u + v * 64u);
		break;
	case 0x4013:
		a->dmc.sample_length = (uint16_t)(v * 16u + 1u);
		break;
	case 0x4015:
		write_status(a, v);
		break;
	case 0x4017:
		a->five_step = (v & 0x80u) != 0;
		a->irq_inhibit = (v & 0x40u) != 0;
		if (a->irq_inhibit)
		{
			a->irq &= ~NES_IRQ_FRAME;
		}
		a->fc_delay = a->odd ? 3 : 4; // the sequence restarts a few cycles after the write
		a->fc_delay_mode5 = a->five_step;
		break;
	default:
		break;
	}
}

// ---- setup and output ----

void
nes_apu_init(nes_apu_t *a, uint32_t sample_rate, uint8_t (*read)(void *, uint16_t), void *read_ctx)
{
	memset(a, 0, sizeof *a);
	a->read = read;
	a->read_ctx = read_ctx;
	a->sample_rate = sample_rate;
	a->pulse[1].second = true;
	a->noise.shift = 1;
	a->noise.period = noise_periods[0] - 1u;
	a->dmc.period = dmc_rates[0];
	a->dmc.bits = 8;
	a->dmc.silence = true;
	a->dmc.sample_length = 1;
	a->fc_cycle = 7; // as if $4017 = 0 was written 9 to 12 cycles before the first instruction (its delay takes 3 to 4)

	for (unsigned i = 1; i < 31; i++)
	{
		a->pulse_table[i] = 95.88f / (8128.0f / (float)i + 100.0f);
	}

	const float rate = (float)sample_rate;
	va_dsp_biquad_init(&a->hp37);
	va_dsp_biquad_init(&a->hp14);
	va_dsp_biquad_init(&a->lp14k);
	(void)va_dsp_biquad_design(&a->hp37, VA_DSP_BIQUAD_HIGHPASS, rate, 37.0f, 0.7071f, 0.0f);
	(void)va_dsp_biquad_design(&a->hp14, VA_DSP_BIQUAD_HIGHPASS, rate, 14.0f, 0.7071f, 0.0f);
	(void)va_dsp_biquad_design(&a->lp14k, VA_DSP_BIQUAD_LOWPASS, rate, 14000.0f, 0.7071f, 0.0f);
}

void
nes_apu_reset(nes_apu_t *a)
{
	write_status(a, 0);
	a->irq = 0;
	a->dmc.level &= 1u; // the DMC output level keeps only its low bit
	a->fc_cycle = 7;
	a->fc_delay = 0;
	a->tri.reload = false;
}

size_t
nes_apu_available(const nes_apu_t *a)
{
	return (size_t)(a->head - a->tail);
}

size_t
nes_apu_drain(nes_apu_t *a, int16_t *dst, size_t max)
{
	size_t n = 0;
	while (n < max && a->tail != a->head)
	{
		dst[n++] = a->ring[a->tail++ & (NES_AUDIO_RING - 1u)];
	}
	return n;
}
