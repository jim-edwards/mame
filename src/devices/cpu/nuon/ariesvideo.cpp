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

    The picture is the border color with the main channel over it, then
    the overlay, each in its window, one pixel to four ticks of the 54 MHz
    video clock, both fields drawn together.  The main channel shows 16-
    or 32-bit pixels (modes 1 to 3), scaled across by pixHscale; the
    overlay those, or 4- or 8-bit pixels through the color lookup table
    (modes 0 and 9), with pixel doubling.  How the pixels are kept in
    SDRAM is the DMA controller's: its pixel type for the channel, which
    for 16-bit pixels may come with mode 2 as well as 1.  An overlay pixel's transparency
    runs from 0 (opaque) to ff (transparent): the fourth byte of a 32-bit
    pixel or color, or one level for all 16-bit pixels; a color of all
    zeros is always transparent.

    Main channel modes 16-19 show a decoded MPEG frame (see ariesmcu.cpp):
    a map of Y, a byte a pixel, from register 0, and a map of Cr and Cb
    pairs at half the resolution each way from register 2, both with lines
    of register 8 bits 9-0 times 16 bytes.  Modes 18 and 19 are for
    interlaced pictures, whose chroma lines alternate between the fields.

    TODO:
    - the triple and double buffer modes (4 to 8), MPEG chroma
      interpolation (modes 17 and 19) and MPEG-1 doubling (mode 20)
    - which line each field starts at (the software's own choices are
      assumed), the fetch length and offsets, filtering
    - the sub-picture unit
    - screen timing from the video registers
*/

#include "emu.h"
#include "aries.h"

#include "screen.h"

#include <algorithm>
#include <bit>

#define LOG_VIDEO (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGVIDEO(...) LOGMASKED(LOG_VIDEO, __VA_ARGS__)

namespace {

enum : u32
{
	VID_CTRL = 0x000,
	PIX_HSCALE = 0x014,
	VID_BORDER = 0x080,
	VID_HCNT = 0x084,
	VID_HLEN = 0x088,
	VID_VCNT = 0x08c,
	VID_VLEN = 0x090,
	VID_HINT = 0x128,
	VID_VINT = 0x12c,
	MAIN_HSTART = 0x094, // a channel's window: first and end tick of a
	MAIN_HEND = 0x098,   // line, first and last line of a field
	OVERLAY_HSTART = 0x09c,
	OVERLAY_HEND = 0x0a0,
	MAIN_VSTART = 0x0ac,
	MAIN_VEND = 0x0b0,
	OVERLAY_VSTART = 0x0b4,
	OVERLAY_VEND = 0x0b8,
	OVERLAY_CTRL = 0x150, // pixel doubling, a 16-bit overlay's transparency
	CLUT = 0x200          // 256 colors, one a register: Y, Cr, Cb, transparency
};

// vidCtrl
constexpr u32 CTRL_MAIN_MODE = 0, CTRL_MAIN_ON = 7, CTRL_OVERLAY_ON = 15, CTRL_OVERLAY_MODE = 16, CTRL_CLUT_HIGH = 25;

// a channel's DMA controller registers: the base (in 128-byte units), the
// map's width in columns of tiles (a cluster group counting as one), the
// map lines for each line of a field (register 9 bits 21-20), whether the
// map is in clusters (bit 14) and its pixel type (bits 10-7, numbered as
// in an MPE's pixel DMA), and the vertical step (1.14, bit 0 a flag); the
// bits of register 9 are as the N501's BIOS sets them for maps of each
// kind and type
constexpr u32 CHANNEL_BASE = 0x0, CHANNEL_CHROMA = 0x2, CHANNEL_COLUMNS = 0x8, CHANNEL_FIELD = 0x9, CHANNEL_VSTEP = 0xd;
constexpr int CHANNEL_TYPE = 7;

// where the picture starts: the tick of a line and the line of a field the
// N501's BIOS puts its full-screen windows at
constexpr u32 ACTIVE_HSTART = 0x21f;
constexpr u32 ACTIVE_VSTART = 0x17;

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

// One long of a packet to the DMA controller.  With bits 30-27 set it is a
// command for the motion compensation unit (see mcu_command).  Otherwise,
// with bit 31 clear it is a register write; with bit 31 set the controller
// answers with a packet whose first long is the result, taken to be the
// register's value (the N501's NUON kernel asks for e0000000, its own
// register 20, and the use it makes of it is not known).
bool nuon_aries2_device::dmac_command(u32 command, u32 &result)
{
	u32 const data = BIT(command, 0, 24);
	if (BIT(command, 27, 4) == 0xf)
		return mcu_command(command, result);
	if (BIT(command, 31))
	{
		result = BIT(command, 30) ? m_dmac[BIT(command, 24, 6)] : m_dmac_channel[BIT(command, 28, 2)][BIT(command, 24, 4)];
		return true;
	}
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

// BT.601, video levels
u32 nuon_aries2_device::ycrcb_to_rgb(u32 ycrcb)
{
	int const y = (int(BIT(ycrcb, 24, 8)) - 16) * 298;
	int const cr = int(BIT(ycrcb, 16, 8)) - 128;
	int const cb = int(BIT(ycrcb, 8, 8)) - 128;
	auto const clamp = [] (int v) { return u8(std::clamp((v + 128) >> 8, 0, 255)); };
	return rgb_t(clamp(y + 409 * cr), clamp(y - 100 * cb - 208 * cr), clamp(y + 516 * cb));
}

// One channel's setup for a picture: the map it shows and where
struct nuon_aries2_device::video_channel
{
	bool on = false;
	int bits = 0;             // bits per pixel in SDRAM
	bool clut = false;        // 4 and 8 bits: through the color lookup table
	bool z = false;           // pixels with Z (mode 3)
	bool cluster = false;
	u32 base = 0, xsize = 0;  // the map: base address, width in 8 pixels
	int x0 = 0, x1 = 0;       // the window: first pixel and the one after
	int y0 = 0, y1 = 0;       // and first and last line, both fields
	u32 hstep = 0x800;        // map pixels to a screen pixel, 3.11
	u32 vlines = 1;           // map lines a field line moves on: 2 when
	u32 vstep = 0x4000;       // the fields are interleaved, then scaled
	u32 hfirst = 0;           // the first pixel's position, 2.11
	u32 clut_high = 0;        // the upper bits of a 4-bit pixel's color
	u8 alpha16 = 0;           // a 16-bit overlay's transparency
	bool mpeg = false;        // an MPEG frame: Y, and Cr/Cb pairs at
	u32 chroma = 0;           // half resolution, in raster maps of
	u32 stride = 0;           // this many bytes a line
	bool interlaced = false;  // chroma lines belong to fields
};

nuon_aries2_device::video_channel nuon_aries2_device::video_setup(bool overlay)
{
	video_channel c;
	u32 const ctrl = vdg(VID_CTRL);
	if (!BIT(ctrl, overlay ? CTRL_OVERLAY_ON : CTRL_MAIN_ON))
		return c;
	u32 const mode = BIT(ctrl, overlay ? CTRL_OVERLAY_MODE : CTRL_MAIN_MODE, 5);
	u32 const *const dmac = m_dmac_channel[overlay ? 1 : 0];
	switch (mode)
	{
	case 0: case 9: c.clut = true; break;
	case 1: case 2: case 3: break;
	case 16: case 17: case 18: case 19:
		if (overlay)
			return c;
		c.mpeg = true;
		c.interlaced = mode >= 18;
		break;
	default:
		LOGVIDEO("%s channel mode %d not shown\n", overlay ? "overlay" : "main", mode);
		return c;
	}
	// the main channel takes neither CLUT mode
	if (!overlay && c.clut)
		return c;

	// the pixels in SDRAM are the channel's DMA type, whatever the mode:
	// the N501's BIOS shows its 16-bit NUON logo in mode 2
	u32 const type = BIT(dmac[CHANNEL_FIELD], CHANNEL_TYPE, 4);
	switch (c.mpeg ? ~0U : type)
	{
	case ~0U: c.bits = 8; break;
	case 1: c.bits = 4; break;
	case 2: case 8: c.bits = 16; break;
	case 3: c.bits = 8; break;
	case 4: c.bits = 32; break;
	case 5: c.bits = 16; c.z = true; break;
	case 6: c.bits = 32; c.z = true; break;
	default:
		LOGVIDEO("%s channel DMA type %d not shown\n", overlay ? "overlay" : "main", type);
		return c;
	}
	if (!c.mpeg && c.clut != (c.bits <= 8))
	{
		LOGVIDEO("%s channel mode %d with DMA type %d not shown\n", overlay ? "overlay" : "main", mode, type);
		return c;
	}
	c.cluster = BIT(dmac[CHANNEL_FIELD], 14);
	if (c.mpeg)
	{
		// register 2 is the chroma map, register 8 the line length in 16s
		c.chroma = dmac[CHANNEL_CHROMA] << 7;
		c.stride = BIT(dmac[CHANNEL_COLUMNS], 0, 10) * 16;
	}
	int const tile_width = 128 / c.bits; // pixels across a tile row
	c.on = true;
	c.base = dmac[CHANNEL_BASE] << 7;
	c.xsize = BIT(dmac[CHANNEL_COLUMNS], 0, 10) * tile_width * (c.cluster ? 2 : 1) / 8;
	c.x0 = (int(vdg(overlay ? OVERLAY_HSTART : MAIN_HSTART)) - int(ACTIVE_HSTART)) / 4;
	c.x1 = (int(vdg(overlay ? OVERLAY_HEND : MAIN_HEND)) - int(ACTIVE_HSTART)) / 4;
	c.y0 = (int(vdg(overlay ? OVERLAY_VSTART : MAIN_VSTART)) - int(ACTIVE_VSTART)) * 2;
	c.y1 = (int(vdg(overlay ? OVERLAY_VEND : MAIN_VEND)) - int(ACTIVE_VSTART)) * 2 + 1;
	// a map of whole frames, fetched a field at a time, moves on two lines
	// for each line of a field (the software sets 2 in register 9, and
	// starts the second field a line down); a map of one field, one line
	if (BIT(dmac[CHANNEL_FIELD], 20, 2))
		c.vlines = BIT(dmac[CHANNEL_FIELD], 20, 2);
	if (dmac[CHANNEL_VSTEP] & ~1U)
		c.vstep = dmac[CHANNEL_VSTEP] & ~1U;
	if (overlay)
	{
		c.hstep = BIT(vdg(OVERLAY_CTRL), 8) ? 0x400 : 0x800; // pixel doubling
		c.clut_high = BIT(ctrl, CTRL_CLUT_HIGH, 4) << 4;
		c.alpha16 = BIT(vdg(OVERLAY_CTRL), 0, 8);
	}
	else
	{
		u32 const hscale = vdg(PIX_HSCALE);
		if (BIT(hscale, 16, 14))
			c.hstep = BIT(hscale, 16, 14);
		c.hfirst = BIT(hscale, 0, 13);
	}
	return c;
}

// a channel's pixel at (mx, my) of its map: Y, Cr, Cb and transparency
// (0 opaque, ff transparent) in bytes 3 to 0
u32 nuon_aries2_device::video_pixel(const video_channel &c, u32 mx, u32 my, bool overlay)
{
	address_space &sdram = space(AS_MAIN_BUS);
	if (c.mpeg)
	{
		// the chroma line nearest, of the same field for interlaced
		// pictures
		u32 const cy = c.interlaced ? ((my >> 2) << 1) | (my & 1) : my >> 1;
		u32 const pair = c.chroma + cy * c.stride + (mx & ~1U);
		return (sdram.read_byte(c.base + my * c.stride + mx) << 24) | (sdram.read_byte(pair) << 16) | (sdram.read_byte(pair + 1) << 8);
	}
	bool low;
	u32 const addr = c.base + pixel_offset(c.xsize, mx, my, c.bits, c.cluster, c.z, low);
	switch (c.bits)
	{
	case 4:
	{
		u8 const byte = sdram.read_byte(addr);
		return vdg(CLUT + (c.clut_high | (low ? byte & 15 : byte >> 4)));
	}
	case 8:
		return vdg(CLUT + sdram.read_byte(addr));
	case 16:
	{
		// expanded with zeros below; an overlay's 16-bit pixels take one
		// transparency for all
		u16 const p = sdram.read_word(addr);
		u32 const ycrcb = (BIT(p, 10, 6) << 26) | (BIT(p, 5, 5) << 19) | (BIT(p, 0, 5) << 11);
		return overlay ? ycrcb | c.alpha16 : ycrcb;
	}
	default:
	{
		u32 const p = sdram.read_dword(addr);
		u32 const pixel = BIT(mx, 0) ? std::rotl<u32>(p, 16) : p;
		return overlay ? pixel : pixel & ~0xffU;
	}
	}
}

u32 nuon_aries2_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	bitmap.fill(ycrcb_to_rgb(vdg(VID_BORDER) << 8), cliprect);
	for (int overlay = 0; overlay < 2; overlay++)
	{
		video_channel const c = video_setup(overlay);
		if (!c.on)
			continue;
		int const top = std::max(cliprect.min_y, c.y0), bottom = std::min(cliprect.max_y, c.y1);
		int const left = std::max(cliprect.min_x, c.x0), right = std::min(cliprect.max_x, c.x1 - 1);
		for (int y = top; y <= bottom; y++)
		{
			u32 *const dest = &bitmap.pix(y);
			// both fields at once: the line of the field, and the field
			u32 const line = (y - c.y0) >> 1, field = (y - c.y0) & 1;
			u32 const my = u32(u64(line) * c.vlines * c.vstep / 0x4000) + (c.vlines > 1 ? field : 0);
			for (int x = left; x <= right; x++)
			{
				u32 const mx = (c.hfirst + (x - c.x0) * c.hstep) >> 11;
				u32 const pixel = video_pixel(c, mx, my, overlay);
				// in the overlay, a color of all zeros is transparent
				u32 const alpha = (overlay && !(pixel & ~0xffU)) ? 0xff : pixel & 0xff;
				if (!alpha)
					dest[x] = ycrcb_to_rgb(pixel);
				else if (alpha != 0xff)
				{
					// transparency: 0 shows the pixel, ff what is under it
					rgb_t const over = ycrcb_to_rgb(pixel), under = dest[x];
					auto const mix = [alpha] (u8 a, u8 b) { return u8((a * (255 - alpha) + b * alpha) / 255); };
					dest[x] = rgb_t(mix(over.r(), under.r()), mix(over.g(), under.g()), mix(over.b(), under.b()));
				}
			}
		}
	}
	return 0;
}
