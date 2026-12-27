// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the audio output unit

    Communication Bus unit 67 ($43), programmed with register reads and
    writes as the other IO units are.  Its DMA channel reads a circular
    buffer in Main Bus SDRAM and sends the samples out as I2S (SDAT0-2) and
    IEC 958.  Each sample frame in the buffer is two, four or eight 16- or
    32-bit values, the first two the main left and right channels.

      000  ssCtrl: bits 31-30 the sample period in bit clocks (0 64, 1 48,
           2 32); 23-21 mute left/right, surround, centre (set at reset);
           20-14 the prescaler, dividing the audio clock by 2 * (n + 1),
           or 12 to take the audio clock directly; 9-8 the bit clock,
           that divided by 1, 2 or 4
      008  iecCtrl (IEC 958)
      028  dmaMBase: the buffer, aligned to its size
      02c  dmaCtrl: bit 0 DMA on; 7-5 the buffer size, 1K << (n - 1)
           (0 stays at the base); 13 and 4-3 the frame (0 two 16-bit
           values, 1 four, 2 two 32-bit, 3 eight 16-bit, 6 eight 32-bit, 7
           four 32-bit); 8 an interrupt when the fetch pointer wraps, 9
           one when it passes half way
      030  read: dmaMPointer, the offset of the next fetch

    The interrupt is intsrc bit 27 on every MPE.  Software arms one of the
    two at a time: the N501's BIOS sets bit 9, refills the first half when
    it comes, then sets bit 8 and refills the second.

    The sample rate is the audio clock (X_aclk, from the board) through
    the prescaler and the bit clock divider, over the sample period.

    The output is the main left and right channels as the N501's DAC plays
    them.  A 32-bit value goes out whole in a 64-clock period, and the DAC
    takes its last 24 bits: the N501's MP3 and audio CD player puts 24-bit
    samples there, with nothing in the top byte, and they play at their
    full level.  16-bit values come out at full scale.

    TODO:
    - the surround, centre and IEC 958 outputs
    - samples written over the Communication Bus (ssData) and the buffer
      empty interrupt
    - the separate IEC 958 DMA channel, the FIFO, stall and skip, the
      extra wrap interrupt when the base is written
    - audio input
    - the other periods and the data alignment (ssCtrl bit 28), and how the
      DAC is set up for 16-bit samples (its format is the front
      controller's to set)
*/

#include "emu.h"
#include "aries.h"

#define VERBOSE 0
#include "logmacro.h"

namespace {

enum : u32
{
	AUDIO_SS_CTRL = 0x00,
	AUDIO_DMA_BASE = 0x28,
	AUDIO_DMA_CTRL = 0x2c,
	AUDIO_DMA_POINTER = 0x30
};

// ssCtrl
constexpr int SS_PERIOD = 30, SS_LR_MUTE = 23, SS_PRESCALE = 14, SS_CLK_DIRECT = 12, SS_BIT_SCALE = 8;
constexpr u32 SS_MUTES = 7U << 21;

// dmaCtrl
constexpr int DMA_ENABLE = 0, DMA_MODE_LOW = 3, DMA_SIZE = 5, DMA_WRAP_INT = 8, DMA_HALF_INT = 9, DMA_MODE_HIGH = 13;

constexpr u32 INT_AUDIO = 1U << 27;

} // anonymous namespace

void nuon_aries2_device::audio_start()
{
	m_audio_stream = stream_alloc(0, 2, 48000);
	m_audio_timer = timer_alloc(FUNC(nuon_aries2_device::audio_boundary), this);
	save_item(NAME(m_audio_pointer));
	save_item(NAME(m_audio_wrap_next));
	save_item(NAME(m_audio_clock));
}

void nuon_aries2_device::audio_reset()
{
	audio(AUDIO_SS_CTRL) = SS_MUTES;
	m_audio_pointer = 0;
	m_audio_timer->adjust(attotime::never);
	audio_set_rate();
}

void nuon_aries2_device::set_audio_clock(u32 clock)
{
	if (clock == m_audio_clock)
		return;
	m_audio_stream->update();
	m_audio_clock = clock;
	audio_set_rate();
}

u32 nuon_aries2_device::audio_read(u32 reg)
{
	if (reg == AUDIO_DMA_POINTER)
	{
		m_audio_stream->update();
		return m_audio_pointer;
	}
	return audio(reg);
}

void nuon_aries2_device::audio_write(u32 reg, u32 data)
{
	switch (reg)
	{
	case AUDIO_SS_CTRL:
		m_audio_stream->update();
		audio(reg) = data;
		audio_set_rate();
		break;
	case AUDIO_DMA_BASE:
		m_audio_stream->update();
		audio(reg) = data;
		m_audio_pointer = 0;
		audio_schedule();
		break;
	case AUDIO_DMA_CTRL:
		m_audio_stream->update();
		if (!BIT(audio(reg), DMA_ENABLE) && BIT(data, DMA_ENABLE))
			m_audio_pointer = 0;
		audio(reg) = data;
		audio_schedule();
		break;
	default:
		LOG("%s: audio register %x = %08x, not emulated\n", machine().describe_context(), reg, data);
		audio(reg) = data;
		break;
	}
}

// the sample rate the clocks give, or 0 for none
u32 nuon_aries2_device::audio_rate()
{
	u32 const ctrl = audio(AUDIO_SS_CTRL);
	static constexpr u32 PERIOD[4] = { 64, 48, 32, 0 };
	u32 const period = PERIOD[BIT(ctrl, SS_PERIOD, 2)];
	u32 const bit_scale = BIT(ctrl, SS_BIT_SCALE, 2);
	if (!period || bit_scale == 3)
		return 0;
	u32 const clock = BIT(ctrl, SS_CLK_DIRECT) ? m_audio_clock : m_audio_clock / (2 * (BIT(ctrl, SS_PRESCALE, 7) + 1));
	return (clock >> bit_scale) / period;
}

void nuon_aries2_device::audio_set_rate()
{
	u32 const rate = audio_rate();
	if (rate && rate != m_audio_stream->sample_rate())
		m_audio_stream->set_sample_rate(rate);
	audio_schedule();
}

// a frame's size in the buffer, and the size of each value in it, or 0
// for the reserved modes
unsigned nuon_aries2_device::audio_frame(unsigned &value) const
{
	u32 const ctrl = audio(AUDIO_DMA_CTRL);
	switch (BIT(ctrl, DMA_MODE_LOW, 2) | (BIT(ctrl, DMA_MODE_HIGH) << 2))
	{
	case 0: value = 2; return 4;
	case 1: value = 2; return 8;
	case 2: value = 4; return 8;
	case 3: value = 2; return 16;
	case 6: value = 4; return 32;
	case 7: value = 4; return 16;
	default: value = 0; return 0;
	}
}

u32 nuon_aries2_device::audio_buffer_size() const
{
	u32 const size = BIT(audio(AUDIO_DMA_CTRL), DMA_SIZE, 3);
	return size ? 0x200U << size : 0;
}

bool nuon_aries2_device::audio_running()
{
	unsigned value;
	return BIT(audio(AUDIO_DMA_CTRL), DMA_ENABLE) && audio_rate() && audio_frame(value);
}

void nuon_aries2_device::sound_stream_update(sound_stream &stream)
{
	unsigned value;
	unsigned const frame = audio_frame(value);
	if (!BIT(audio(AUDIO_DMA_CTRL), DMA_ENABLE) || !frame || !audio_rate())
	{
		stream.fill(0, 0);
		stream.fill(1, 0);
		return;
	}

	address_space &sdram = space(AS_MAIN_BUS);
	u32 const size = audio_buffer_size();
	u32 const base = audio(AUDIO_DMA_BASE) & ~(std::max<u32>(size, 0x400) - 1);
	bool const mute = BIT(audio(AUDIO_SS_CTRL), SS_LR_MUTE);
	for (int i = 0; i < stream.samples(); i++)
	{
		u32 const addr = base + m_audio_pointer;
		if (mute)
		{
			stream.put(0, i, 0);
			stream.put(1, i, 0);
		}
		else if (value == 2)
		{
			stream.put_int(0, i, s16(sdram.read_word(addr)), 0x8000);
			stream.put_int(1, i, s16(sdram.read_word(addr + 2)), 0x8000);
		}
		else
		{
			// the DAC takes the last 24 bits of each 32-bit value
			stream.put_int(0, i, util::sext(sdram.read_dword(addr), 24), 0x800000);
			stream.put_int(1, i, util::sext(sdram.read_dword(addr + 4), 24), 0x800000);
		}
		if (size)
			m_audio_pointer = (m_audio_pointer + frame) & (size - 1);
	}
}

// Set the timer for the next time the fetch pointer reaches half way or
// the end of the buffer
void nuon_aries2_device::audio_schedule()
{
	u32 const size = audio_buffer_size();
	unsigned value;
	unsigned const frame = audio_frame(value);
	if (!size || !audio_running())
	{
		m_audio_timer->adjust(attotime::never);
		return;
	}
	u32 const half = size / 2;
	m_audio_wrap_next = m_audio_pointer >= half;
	u32 const next = m_audio_wrap_next ? size : half;
	u32 const frames = std::max<u32>((next - m_audio_pointer + frame - 1) / frame, 1);
	m_audio_timer->adjust(attotime::from_ticks(frames, audio_rate()));
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::audio_boundary)
{
	m_audio_stream->update();
	u32 const half = audio_buffer_size() / 2;
	// the stream may stop a sample short of the boundary
	bool const reached = m_audio_wrap_next ? (m_audio_pointer < half) : (m_audio_pointer >= half);
	if (reached && BIT(audio(AUDIO_DMA_CTRL), m_audio_wrap_next ? DMA_WRAP_INT : DMA_HALF_INT))
		for (auto &mpe : m_mpe)
			mpe->raise_interrupt(INT_AUDIO);
	audio_schedule();
}
