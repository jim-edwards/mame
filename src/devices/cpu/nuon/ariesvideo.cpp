// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the video output unit (VDG)

    The VDG fetches a main channel, an overlay channel and a sub-picture
    from Main Bus SDRAM, scales and blends them over a border color, and
    sends the result out as an interlaced CCIR 656 stream.  It also keeps
    the video time base: a pixel counter running on the 54 MHz video clock
    and a line counter, which software reads to keep time.  Its registers
    are reached over the Communication Bus (unit 65).

    A register is written either in full (mode 1, by its address) or in
    24-bit parts, four to a packet (mode 2, by a register number in bits
    29-24 of each long).  Two registers are split in two parts in mode 2:
    vidCtrl (display, then sync and output control) and pixHscale (the
    increment, then the start value and flags).

    The display fetch itself belongs to the DMA controller (unit 71),
    which holds a set of registers for each video channel.  A packet to it
    carries four commands, one a long: with bit 31 clear, a register write,
    with bit 30 set to one of its own registers (number in bits 29-24, data
    in 23-0; the BIOS sets SDRAM up this way) and with it clear to a
    channel's register (channel in bits 29-28, register in 27-24, data in
    23-0).  Register 0 is the channel's base address in units of 128 bytes.
    With bit 31 set, the controller answers (see dmac_command).

    The beam position interrupt (intsrc bit 31 on every MPE) comes when
    the counters reach vidVint and vidHint, once a frame.

    TODO:
    - the display fetch, scaling, blending and the screen
    - the sub-picture unit
*/

#include "emu.h"
#include "aries.h"

#define LOG_VIDEO (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGVIDEO(...) LOGMASKED(LOG_VIDEO, __VA_ARGS__)

namespace {

enum : u32
{
	VID_CTRL = 0x000,
	PIX_HSCALE = 0x014,
	VID_HCNT = 0x084,
	VID_HLEN = 0x088,
	VID_VCNT = 0x08c,
	VID_VLEN = 0x090,
	VID_HINT = 0x128,
	VID_VINT = 0x12c
};

// the register each mode 2 number writes (mode 1 address), or ~0 for
// numbers with no register; 0x01 and 0x03 are the second parts of
// vidCtrl and pixHscale
u32 const MODE2_REGISTER[64] = {
	0x000, 0x000, 0x014, 0x014, 0x020, 0x024, 0x028, 0x02c,
	0x080, 0x084, 0x088, 0x08c, 0x090, 0x094, 0x098, 0x09c,
	0x0a0, 0x0a4, 0x0a8, 0x0ac, 0x0b0, 0x0b4, 0x0b8, 0x0bc,
	0x0c0, 0x100, 0x104, 0x108, 0x10c, ~0U,   0x114, 0x118,
	0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130, 0x134, 0x138,
	0x140, 0x144, 0x148, 0x150, 0x160, 0x170, 0x300, 0x304,
	0x308, 0x30c, 0x310, 0x314, 0x328, 0x32c, 0x330, 0x334,
	0x338, 0x340, 0x344, 0x348, 0x018, 0x154, ~0U,   ~0U };

// the video timing an N501's BIOS sets (NTSC): 54 MHz ticks per line,
// lines per frame; the counters use these until software sets its own
constexpr u32 DEFAULT_HLEN = 3432;
constexpr u32 DEFAULT_VLEN = 525;

// move a field of bits from one position to another
constexpr u32 field(u32 value, int from, int width, int to)
{
	return BIT(value, from, width) << to;
}

} // anonymous namespace

u32 nuon_aries2_device::video_hlen()
{
	return vdg(VID_HLEN) ? vdg(VID_HLEN) : DEFAULT_HLEN;
}

u32 nuon_aries2_device::video_vlen()
{
	return vdg(VID_VLEN) ? vdg(VID_VLEN) : DEFAULT_VLEN;
}

// The counters run on the video clock from power on; a read gives their
// value at the moment the sender asked.
u32 nuon_aries2_device::video_out_read(u8 from, u32 reg)
{
	u32 const hlen = video_hlen();
	u32 const vlen = video_vlen();
	u64 const ticks = (from < 4 ? m_mpe[from]->local_time() : machine().time()).as_ticks(clock() / 2);
	switch (reg)
	{
	case VID_HCNT:
		return ticks % hlen;
	case VID_VCNT:
		return (ticks / hlen) % vlen;
	default:
		return vdg(reg);
	}
}

void nuon_aries2_device::video_out_write(u32 reg, u32 data)
{
	LOGVIDEO("video output register %03x = %08x\n", reg, data);
	vdg(reg) = data;
	switch (reg)
	{
	case VID_HLEN:
	case VID_VLEN:
	case VID_HINT:
	case VID_VINT:
		start_video_beam();
		break;
	}
}

// the next time the counters reach the interrupt position
void nuon_aries2_device::start_video_beam()
{
	u64 const hlen = video_hlen(), frame = hlen * video_vlen();
	u64 const target = (vdg(VID_VINT) % video_vlen()) * hlen + vdg(VID_HINT) % hlen;
	u32 const tick_rate = clock() / 2;
	u64 const now = machine().time().as_ticks(tick_rate);
	u64 next = now - now % frame + target;
	// a tick's time converts back to the tick before it, so compare times
	if (attotime::from_ticks(next, tick_rate) <= machine().time())
		next += frame;
	m_video_beam->adjust(attotime::from_ticks(next, tick_rate) - machine().time());
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::video_beam)
{
	for (auto &mpe : m_mpe)
		mpe->raise_interrupt(1U << 31);
	start_video_beam();
}

void nuon_aries2_device::video_out_write_mode2(u32 packed)
{
	u32 const number = BIT(packed, 24, 6);
	u32 const data = BIT(packed, 0, 24);
	u32 const reg = MODE2_REGISTER[number];
	if (reg == ~0U)
	{
		LOGVIDEO("video output mode 2 register %02x = %06x, no such register\n", number, data);
		return;
	}

	u32 value;
	switch (number)
	{
	case 0x00: // vidCtrl: expand, video enable, active low hsync, sync mode
		value = (vdg(reg) & ~0x40001b00U) | field(data, 5, 1, 9) | field(data, 4, 1, 8) | field(data, 2, 1, 30)
				| field(data, 0, 2, 11);
		break;
	case 0x01: // vidCtrl: sub-picture, 4bpp CLUT offset, overlay, main, display mode
		value = (vdg(reg) & 0x40001b00U) | field(data, 23, 1, 24) | field(data, 16, 4, 25) | field(data, 15, 1, 15)
				| field(data, 8, 5, 16) | field(data, 7, 1, 7) | field(data, 0, 5, 0);
		break;
	case 0x02: // pixHscale: the increment
		value = (vdg(reg) & ~0x3fff0000U) | field(data, 0, 14, 16);
		break;
	case 0x03: // pixHscale: no filter, expand, linear filter, underflow, start
		value = (vdg(reg) & 0x3fff0000U) | field(data, 17, 1, 31) | field(data, 16, 1, 30) | (data & 0xdfff);
		break;
	default:
		value = data;
		break;
	}
	video_out_write(reg, value);
}

// One long of a packet to the DMA controller.  With bit 31 clear it is a
// register write; with bit 31 set, a command the controller answers with
// a packet whose first long is the result.  Commands 78-7b (in bits 31-25)
// test bits (mask in bits 7-0) of one of 256 semaphores (number in bits
// 23-16) or of the semaphore register and set (78, 7a) or clear (79, 7b)
// them, answering with the bits as they were; the others answer 0.
bool nuon_aries2_device::dmac_command(u32 command, u32 &result)
{
	u32 const data = BIT(command, 0, 24);
	if (!BIT(command, 31))
	{
		if (BIT(command, 30))
		{
			LOGVIDEO("DMA controller register %02x = %06x\n", BIT(command, 24, 6), data);
			m_dmac[BIT(command, 24, 6)] = data;
		}
		else
		{
			LOGVIDEO("DMA controller channel %d register %x = %06x\n", BIT(command, 28, 2), BIT(command, 24, 4), data);
			m_dmac_channel[BIT(command, 28, 2)][BIT(command, 24, 4)] = data;
		}
		return false;
	}

	u8 const mask = BIT(command, 0, 8);
	u8 &bits = BIT(command, 26) ? m_dmac_semaphore_reg : m_dmac_semaphore[BIT(command, 16, 8)];
	switch (BIT(command, 25, 7))
	{
	case 0x78:
	case 0x7a:
		result = bits & mask;
		bits |= mask;
		break;
	case 0x79:
	case 0x7b:
		result = bits & mask;
		bits &= ~mask;
		break;
	default:
		LOGVIDEO("DMA controller command %08x\n", command);
		result = 0;
		break;
	}
	return true;
}
