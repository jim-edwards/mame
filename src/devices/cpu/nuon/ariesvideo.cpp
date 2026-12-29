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
    (modes 0 and 9), with pixel doubling.  Modes 4 to 8 show one map of a
    triple or double buffer map.  How the pixels are kept in SDRAM is the
    DMA controller's: its pixel type for the channel, which for 16-bit
    pixels may come with mode 2 as well as 1, and which picks the map of a
    triple or double buffer as a DMA transfer's would.  An overlay
    pixel's transparency runs from 0 (opaque) to ff (transparent): the
    fourth byte of a 32-bit pixel or color, or one level for all 16-bit
    pixels; a color of all zeros is always transparent.

    The sub-picture unit shows a DVD sub-picture (subtitles, menu buttons)
    between the main channel and the overlay.  It decodes the sub-
    picture's run-length coded pixel data (2 bits a pixel) itself, line by
    line in the window subHstart-subHend, subVstart-subVend, from DMA
    channel 2; the N501's player points it at a field's first line every
    field.  Pixel values 0-3 take a color (the low bits of a CLUT entry,
    whose high bits are subCtrl's CLUT select) and a contrast (0
    transparent to f opaque) from subColor and subContrast.  In the lines
    subCVstart-subCVend (a menu button's highlight) DMA channel 3 gives
    subPcount 48-bit commands, the same for every line, each changing the
    four colors and contrasts from a pixel on: bits 41-32 the pixel, 31-16
    the colors of pixel values 3 to 0 (4 bits each), 15-0 their contrasts.
    The player sets the registers for each field during that field, so
    each field is drawn when it ends.

    A channel's fetch starts each field at the map line in register a
    (bits 23-12) and a fraction in register c (1.14); each line of the
    field adds the step in register d, and each whole line the sum passes
    moves the fetch on register 9's bits 21-20 map lines.  The N501's
    BIOS starts a field map's first field at 0 and its second at 1/2, and
    each field of a frame map at 1/2, from its own line.  The vertical
    filter (register 8 bits 15-13) mixes the line with the map lines
    around it: none (0), the 2-tap filter (2: a linear mix with the next
    map line by the fraction), or the 4-tap filter (7).  On an N501 (shown
    through a video capture) the 2-tap filter mixes a frame map's lines
    with the next frame line, half each, and the 4-tap filter at fraction
    0 takes about 3/16, 10/16 and 3/16 of the lines before, at and after;
    at 1/2 it was seen to take half of each of the two lines, and between
    the two it is taken to move from one to the other.  Registers a and c
    are taken for each field as its first line starts; the others as they
    are when the picture is drawn, so that both fields show the map the
    software gave last (it may be drawing into the one before).

    Main channel modes 16-19 show a decoded MPEG frame (see ariesmcu.cpp):
    a map of Y, a byte a pixel, from register 0, and a map of Cr and Cb
    pairs at half the resolution each way from register 2, both with lines
    of register 8 bits 9-0 times 16 bytes.  Modes 18 and 19 are for
    interlaced pictures, whose chroma lines alternate between the fields.
    Modes 16 and 18 show each line with the nearest chroma line (of its own
    field in mode 18); modes 17 and 19 mix the two nearest, as the manual
    gives them (for mode 19, the approximation it describes, which weighs
    every chroma line the same).

    A vidCtrl write takes effect at once on an N501, as here (within 8
    lines; nuon-probe's vidctl tests, runs 37 and 39): the main channel's
    fetch stops and starts with it.  The N501's BIOS writes its own value
    back during the next vertical blanking.

    TODO:
    - whether modes 4 to 8 pick the map themselves (the BIOS shows a
      channel's pixel type in mode 1, so it is taken that the type does)
    - MPEG-1 doubling (mode 20)
    - the 4-tap vertical filter's coefficients at other fractions, and
      any taps it has that take away (they would not show in a capture)
    - the horizontal filter (pixHscale bit 31 clear): its coefficients
      are not known
    - the fetch length and offsets
    - the sub-picture unit: vidLeftEdge (the change pixels are taken to
      count from the picture's left edge), more than one highlight band
      in a field, the FIFO registers
    - screen timing from the video registers
    - how the fetch holds the Main Bus with the overlay or an MPEG frame
      (only 16 and 32-bit main channels, 720 pixels wide, are measured; the
      probe's attempt at an overlay through _VidConfig was refused), the
      hold every 8 lines with other maps than the probe's, and 32-bit
      pixels through the 4-tap filter, which hold the bus up more in the
      first field than in the second
*/

#include "emu.h"
#include "aries.h"

#include "screen.h"

#include <algorithm>
#include <bit>

#define LOG_VIDEO (1U << 1)
#define LOG_SUB   (1U << 2)

#define VERBOSE 0
#include "logmacro.h"

#define LOGVIDEO(...) LOGMASKED(LOG_VIDEO, __VA_ARGS__)
#define LOGSUB(...)   LOGMASKED(LOG_SUB, __VA_ARGS__)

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
	CLUT = 0x200,         // 256 colors, one a register: Y, Cr, Cb, transparency
	SUB_CTRL = 0x300,     // the sub-picture unit: the CLUT's transparency
	                      // (bit 14), control and data bytes to skip
	                      // (bits 13-9, 8-4), the CLUT's upper bits (3-0)
	SUB_HSTART = 0x304,   // its window, as a channel's
	SUB_HEND = 0x308,
	SUB_VSTART = 0x30c,
	SUB_VEND = 0x310,
	SUB_PCOUNT = 0x314,   // the commands for each highlight line
	SUB_CVSTART = 0x328,  // the highlight's lines
	SUB_CVEND = 0x32c,
	SUB_COLOR = 0x330,    // pixel values 3-0: CLUT entries' lower bits
	SUB_CONTRAST = 0x334, // and contrasts, a byte each
	SUB_DEBUG2 = 0x348    // bit 0 holds the unit in reset
};

// vidCtrl
constexpr u32 CTRL_MAIN_MODE = 0, CTRL_MAIN_ON = 7, CTRL_OVERLAY_ON = 15, CTRL_OVERLAY_MODE = 16, CTRL_SUB_ON = 24, CTRL_CLUT_HIGH = 25;

// a channel's DMA controller registers: the base (in 128-byte units), the
// map's width in columns of tiles (a cluster group counting as one), the
// map lines for each line of a field (register 9 bits 21-20), whether the
// map is in clusters (bit 14) and its pixel type (bits 10-7, numbered as
// in an MPE's pixel DMA), and the vertical step (1.14, bit 0 a flag); the
// bits of register 9 are as the N501's BIOS sets them for maps of each
// kind and type
constexpr u32 CHANNEL_BASE = 0x0, CHANNEL_CHROMA = 0x2, CHANNEL_COLUMNS = 0x8, CHANNEL_FIELD = 0x9, CHANNEL_LINE = 0xa, CHANNEL_START = 0xb, CHANNEL_VFRAC = 0xc, CHANNEL_VSTEP = 0xd;
constexpr int CHANNEL_TYPE = 7;

// where the picture starts: the tick of a line and the line of a field the
// N501's BIOS puts its full-screen windows at
constexpr u32 ACTIVE_HSTART = 0x21f;
constexpr u32 ACTIVE_VSTART = 0x17;

// the ticks, from the start of the window, the main channel's fetch holds
// the bus in a line of the picture
constexpr u32 FETCH_FROM = 16;
constexpr u32 FETCH_TO = 2872;

// how often a fetch of the display's falls due against a transfer, by the
// bytes it fetches for a pixel (2, 4, 8 or 16: a 16 or 32-bit pixel, from
// each of the vertical filter's taps), and the tick of the round it does
constexpr u32 FETCH_DUE_EVERY[4] = { 48, 32, 16, 14 }, FETCH_DUE_AT = 8;

// against a Main Bus transfer: the longs it moves before the display can
// have the bus (by the bytes a pixel, as above), how many fetches it can put
// off without catching up, and the ticks it then takes for those it put
// off, as a base and tenths of a tick a fetch, for a write and a read
constexpr u32 DMA_CHUNK[4] = { 24, 24, 32, 32 };
constexpr u32 FETCH_SLACK = 1;
// the ticks a read takes to open the SDRAM row the display's fetches have
// closed since the bus was last free, in blanking as in the picture
constexpr u32 READ_ROW_CLOSED = 3;
constexpr u32 CATCH_UP_BASE[2] = { 8, 4 }, CATCH_UP_FETCH[2] = { 80, 95 };
// and the ticks more it takes in a line where it fetches more (see
// display_band_line)
constexpr u32 BAND_CATCH_UP = 10;

// the most a cache fill soon after another waits for the display, and what
// a fill waits more in a line where the display fetches more, alone and
// soon after another
constexpr u32 HOLD_SOON_MAX = 10;
constexpr u32 BAND_MISS = 4, BAND_MISS_SOON = 22;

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

// four 4-bit values to a byte each
constexpr u32 nibbles_to_bytes(u32 value)
{
	return field(value, 0, 4, 0) | field(value, 4, 4, 8) | field(value, 8, 4, 16) | field(value, 12, 4, 24);
}

// a transparent VDG pixel
constexpr u32 TRANSPARENT = 0xff;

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

// Whether the display has fetched between a time and an MPE's time: the
// main channel or the overlay is on and the beam has been in the picture
// (the BIOS's full-screen window), not only in blanking.  On an N501 a
// cache miss in that part of a line can wait for the fetches, and the
// fetches close the SDRAM row the cache left open; in blanking a miss
// never waits (nuon-probe's trace and vidbus tests).
bool nuon_aries2_device::display_fetching(u8 mpe, const attotime &since)
{
	u32 const ctrl = vdg(VID_CTRL);
	if (!BIT(ctrl, CTRL_MAIN_ON) && !BIT(ctrl, CTRL_OVERLAY_ON))
		return false;
	u64 const hlen = video_hlen();
	u32 const vlen = video_vlen(), field_lines = (vlen + 1) / 2;
	u64 const from = since.as_ticks(clock() / 2), to = m_mpe[mpe]->local_time().as_ticks(clock() / 2);
	// the vertical blanking is far shorter than this many lines
	for (u64 line = from / hlen; line <= to / hlen && line < from / hlen + 32; line++)
	{
		u32 const l = line % vlen;
		u32 const field_line = l < field_lines ? l : l - field_lines;
		if (field_line >= ACTIVE_VSTART && field_line < ACTIVE_VSTART + 240 && to >= line * hlen + ACTIVE_HSTART)
			return true;
	}
	return to / hlen >= from / hlen + 32;
}

// The ticks a Main Bus line fill starting at an MPE's time waits for the
// display.  In a line of the picture the main channel's fetch takes the bus
// every 16 ticks with 32-bit pixels and every 32 with 16-bit ones, from a
// little after the window starts to a little before it ends, for longer
// the more taps its vertical filter has, and a fill waits for it as these
// tables have, by its start's tick from the window's start; one fetch in
// 64 ticks holds a fill longer.  With 32-bit pixels through the 4-tap
// filter the display has the bus nearly all the time.  Measured with
// pictures 720 pixels wide (nuon-probe's vidmap tests, runs 19, 34 and
// 42), leaving out the first 60 ticks or so, where the fetch takes the bus
// more often.
// A fill soon after the last one (see nuoncache.cpp) is held at most
// HOLD_SOON_MAX, and in a line where the fetch does more (see
// display_band_line) BAND_MISS more, or BAND_MISS_SOON soon after another.
u32 nuon_aries2_device::display_hold(u8 mpe, bool soon)
{
	u64 const tick = m_mpe[mpe]->local_time().as_ticks(clock() / 2);
	u32 hold = display_hold_at(tick);
	if (soon)
		hold = std::min(hold, HOLD_SOON_MAX);
	if (display_wide() && display_band_line(tick))
		hold += soon ? BAND_MISS_SOON : BAND_MISS;
	return hold;
}

// whether the main channel's fetch has the bus at a tick, and the tick of
// the line
bool nuon_aries2_device::display_window(u64 tick, u32 &h)
{
	if (!BIT(vdg(VID_CTRL), CTRL_MAIN_ON))
		return false;
	u64 const hlen = video_hlen();
	u32 const vlen = video_vlen();
	u32 const l = (tick / hlen) % vlen;
	h = tick % hlen;
	u32 const field_line = l < (vlen + 1) / 2 ? l : l - (vlen + 1) / 2;
	return field_line >= ACTIVE_VSTART && field_line < ACTIVE_VSTART + 240
			&& h >= ACTIVE_HSTART + FETCH_FROM && h < ACTIVE_HSTART + FETCH_TO;
}

// whether the main channel's pixels are 32-bit (MPEG frames and other
// sizes are taken to be fetched as 16-bit ones are)
bool nuon_aries2_device::display_wide()
{
	u32 const type = BIT(m_dmac_channel[0][CHANNEL_FIELD], CHANNEL_TYPE, 4);
	return BIT(vdg(VID_CTRL), CTRL_MAIN_MODE + 4) == 0 && (type == 4 || type == 6);
}

// Whether a line is one of those in which the main channel fetches more
// than its usual 16 bytes every 16 ticks: on an N501 with a 32-bit frame
// map in clusters, shown a field at a time through the 2-tap filter, one
// line in 8 of the second field (picture lines 7, 15, ...), whose two taps
// fall in two bands of 16 map lines (nuon-probe's dmaline tests, run 35).
// Other maps are taken to have none.
bool nuon_aries2_device::display_band_line(u64 tick)
{
	u32 const *const dmac = m_dmac_channel[0];
	if (BIT(dmac[CHANNEL_COLUMNS], 13, 3) != 2 || BIT(dmac[CHANNEL_FIELD], 20, 2) != 2 || !BIT(dmac[CHANNEL_FIELD], 14))
		return false;
	u64 const hlen = video_hlen();
	u32 const vlen = video_vlen(), field_lines = (vlen + 1) / 2;
	u32 const l = (tick / hlen) % vlen;
	if (l < field_lines + ACTIVE_VSTART)
		return false;
	u32 const line = l - field_lines - ACTIVE_VSTART;
	return (2 * line + 2) % 16 == 0;
}

// the main channel's vertical filter, as an index: none, 2-tap or 4-tap
int nuon_aries2_device::display_taps()
{
	switch (BIT(m_dmac_channel[0][CHANNEL_COLUMNS], 13, 3))
	{
	case 2: return 1;
	case 7: return 2;
	default: return 0;
	}
}

u32 nuon_aries2_device::display_hold_at(u64 tick)
{
	// by the vertical filter (none, 2-tap, 4-tap) and the pixels (16 and
	// 32-bit)
	static u8 const hold[3][2][64] = {
		{
			{
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 0, 0, 3, 6, 0, 4, 0, 2, 0, 0, 0, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 0, 0, 0, 6, 5, 4, 0, 0, 1, 0, 0, 0, 0, 0 },
			{
				0, 0, 10, 7, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0,
				0, 0, 10, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 10, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 10, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
		{
			{
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 14, 8, 3, 9, 8, 7, 6, 5, 4, 3, 2, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 14, 8, 3, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0 },
			{
				0, 0, 14, 11, 6, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 0,
				0, 0, 14, 8, 3, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0,
				0, 0, 14, 8, 3, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0,
				0, 0, 14, 8, 3, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0 } },
		{
			{
				3, 3, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 22, 7, 6, 14, 16, 15, 14, 12, 15, 9, 10, 9, 6, 7,
				4, 5, 2, 3, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 22, 4, 3, 14, 13, 12, 11, 10, 11, 10, 8, 6, 5, 4 },
			{
				45, 78, 65, 62, 50, 57, 60, 60, 39, 44, 63, 62, 64, 57, 34, 42,
				50, 48, 52, 67, 64, 46, 37, 55, 74, 46, 69, 66, 58, 48, 65, 43,
				55, 68, 41, 48, 63, 55, 68, 60, 62, 82, 74, 46, 64, 42, 34, 54,
				34, 33, 37, 69, 44, 59, 48, 60, 39, 40, 69, 44, 64, 69, 38, 43 } } };
	u32 h;
	if (!display_window(tick, h))
		return 0;
	return hold[display_taps()][display_wide()][(h - ACTIVE_HSTART) % 64];
}

// The ticks the display adds to a Main Bus transfer of so many longs that
// has the bus for so many ticks from a time, the bus having been free
// since another.  A read waits for a fetch under way, as a cache fill
// does, and opens the SDRAM row again if the display has fetched since.
// Then the transfer keeps the bus for each 32 longs (24 with fewer bytes a
// pixel) while the display's fetches that fall due wait; between one part
// and the next the display has the bus for all but one of those it has put
// off, and for those that fall due while it does.  The fetches fall due
// the more often the more bytes the display reads a pixel (its size times
// the filter's taps), so a long transfer in the picture takes up to twice
// as long as in blanking with 32-bit pixels through the 2-tap filter, 1.4
// times with 16-bit ones, and three times with 32-bit ones through the
// 4-tap filter (nuon-probe's dmaplace and dmaline tests, runs 29, 34 and
// 42).
u32 nuon_aries2_device::display_dma_hold(const attotime &start, const attotime &since, u32 bus, u32 longs, bool read)
{
	if (!BIT(vdg(VID_CTRL), CTRL_MAIN_ON))
		return 0;
	u64 const hlen = video_hlen();
	bool const wide = display_wide();
	int const bytes = display_taps() + (wide ? 1 : 0); // 2 << bytes a pixel
	u32 const every = FETCH_DUE_EVERY[bytes], chunk = DMA_CHUNK[bytes];
	// the display's fetches that fall due after one tick, up to and with
	// another: every 16 or 32 ticks from the window's start, in the picture
	auto const due = [this, hlen, every] (u64 after, u64 upto)
	{
		u32 n = 0;
		for (u64 f = after + 1; f <= upto; )
		{
			u32 h;
			if (!display_window(f, h))
			{
				// on to this line's window, or the next line's
				f += (h < ACTIVE_HSTART + FETCH_FROM ? 0 : hlen) + ACTIVE_HSTART + FETCH_FROM - h;
				continue;
			}
			u32 const wait = (every - (h - ACTIVE_HSTART - FETCH_DUE_AT) % every) % every;
			if (wait)
			{
				f += wait;
				continue;
			}
			n++;
			f += every;
		}
		return n;
	};

	u64 const from = start.as_ticks(clock() / 2);
	u64 t = from;
	if (read)
	{
		// the row is closed if the display has fetched since the bus was
		// last free
		u64 const last = std::min(since.as_ticks(clock() / 2), from);
		t += display_hold_at(t) + (from - last >= hlen || due(last, from) ? READ_ROW_CLOSED : 0);
	}
	u32 const chunks = std::max<u32>(1, (longs + chunk - 1) / chunk);
	u32 put_off = 0;
	for (u32 i = 0; i < chunks; i++)
	{
		u64 const begin = t;
		t += bus * (i + 1) / chunks - bus * i / chunks;
		put_off += due(begin, t);
		if (i < chunks - 1 && put_off > FETCH_SLACK)
		{
			// the display's turn, with the fetches that fall due before it
			// ends (a fetch takes less than the time between them)
			u32 const owed = put_off - FETCH_SLACK;
			u32 fetches = owed, took;
			// (a fetch can take longer than the time between them, with the
			// 4-tap filter and 32-bit pixels: the display then has the bus
			// almost all the time, and this stops after a few turns)
			for (int turn = 0; ; turn++)
			{
				took = CATCH_UP_BASE[read] + CATCH_UP_FETCH[read] * fetches / 10;
				if (wide && display_band_line(t))
					took += BAND_CATCH_UP;
				u32 const all = owed + due(t, t + took);
				if (all == fetches || turn == 8)
					break;
				fetches = all;
			}
			t += took;
			put_off = FETCH_SLACK;
		}
	}
	return t - from - bus;
}

void nuon_aries2_device::video_out_write(u32 reg, u32 data)
{
	LOGVIDEO("video output register %03x = %08x\n", reg, data);
	vdg(reg) = data;
	switch (reg)
	{
	case VID_HLEN:
	case VID_VLEN:
		start_sub_field();
		[[fallthrough]];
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

// The sub-picture unit draws each field when it ends: the first (lines 0
// to 262 of NTSC's 525, the picture's even lines) at line 263, the second
// at line 0.
void nuon_aries2_device::start_sub_field()
{
	u64 const hlen = video_hlen(), vlen = video_vlen(), frame = hlen * vlen;
	u32 const tick_rate = clock() / 2;
	u64 const now = machine().time().as_ticks(tick_rate);
	u64 const half = (vlen + 1) / 2 * hlen;
	// the field ends after now: a tick's time converts back to the tick
	// before it, so compare times
	u64 next = now - now % frame;
	int field = 1;
	while (attotime::from_ticks(next, tick_rate) <= machine().time())
	{
		next += field ? half : frame - half;
		field ^= 1;
	}
	m_sub_field_timer->adjust(attotime::from_ticks(next, tick_rate) - machine().time(), field);
}

// Where the main and overlay channels' fetches start (registers a and c)
// is taken for a field as the line before the main channel's first starts
// (the N501's BIOS sets them some lines before that, in each field).  It
// is taken when next needed: before a write to them, and before a picture
// is drawn.
void nuon_aries2_device::field_fetch()
{
	u64 const hlen = video_hlen(), vlen = video_vlen(), frame = hlen * vlen;
	u64 const now = machine().time().as_ticks(clock() / 2);
	u64 const half = (vlen + 1) / 2 * hlen;
	u64 const line = (std::max<u32>(vdg(MAIN_VSTART), 1) - 1) * hlen;
	for (int field = 0; field < 2; field++)
	{
		// the last time this field's registers were taken
		u64 t = now - now % frame + (field ? half : 0) + line;
		if (t > now)
			t = t >= frame ? t - frame : 0;
		if (t > m_field_fetched)
			for (int channel = 0; channel < 2; channel++)
			{
				m_field_start[field][channel][0] = m_dmac_channel[channel][CHANNEL_LINE];
				m_field_start[field][channel][1] = m_dmac_channel[channel][CHANNEL_VFRAC];
			}
	}
	m_field_fetched = now;
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::sub_field_end)
{
	sub_decode(param);
	start_sub_field();
}

void nuon_aries2_device::sub_decode(int field)
{
	for (int y = field; y < m_sub_picture.height(); y += 2)
		std::fill_n(&m_sub_picture.pix(y), m_sub_picture.width(), TRANSPARENT);
	if (!BIT(vdg(VID_CTRL), CTRL_SUB_ON) || BIT(vdg(SUB_DEBUG2), 0))
		return;

	address_space &sdram = space(AS_MAIN_BUS);
	u32 const ctrl = vdg(SUB_CTRL);
	int const x0 = (int(vdg(SUB_HSTART)) - int(ACTIVE_HSTART)) / 4;
	int const width = (int(vdg(SUB_HEND)) + 3 - int(vdg(SUB_HSTART))) / 4;
	// a channel's address: its base in 128s, then 16-byte units in register
	// b bits 17-14, then the bytes subCtrl says to skip
	auto const address = [this] (int channel, u32 skip)
	{
		return (m_dmac_channel[channel][CHANNEL_BASE] << 7) + BIT(m_dmac_channel[channel][CHANNEL_START], 14, 4) * 16 + skip;
	};
	u32 data = address(2, BIT(ctrl, 4, 5)) * 2; // in 4-bit units
	auto const nibble = [&sdram, &data] () { u8 const b = sdram.read_byte(data >> 1); return (data++ & 1) ? b & 15 : b >> 4; };

	// the highlight's commands: the pixel they start at, colors, contrasts
	struct command { int x; u16 color, contrast; };
	command commands[16];
	int const count = BIT(vdg(SUB_PCOUNT), 0, 4);
	u32 const control = address(3, BIT(ctrl, 9, 5));
	for (int i = 0; i < count; i++)
	{
		u64 c = 0;
		for (int b = 0; b < 6; b++)
			c = (c << 8) | sdram.read_byte(control + i * 6 + b);
		commands[i] = command{ int(BIT(c, 32, 10)), u16(BIT(c, 16, 16)), u16(BIT(c, 0, 16)) };
	}
	LOGSUB("sub-picture field %d: lines %d-%d, x %d, %d pixels from %08x; highlight lines %d-%d, %d commands from %08x\n",
			field, vdg(SUB_VSTART), vdg(SUB_VEND), x0, width, data >> 1, vdg(SUB_CVSTART), vdg(SUB_CVEND), count, control);

	u32 const clut = BIT(ctrl, 0, 4) << 4;
	u32 const color = vdg(SUB_COLOR), contrast = vdg(SUB_CONTRAST);
	for (u32 line = vdg(SUB_VSTART); line < vdg(SUB_VEND); line++)
	{
		int const y = (int(line) - int(ACTIVE_VSTART)) * 2 + field;
		bool const highlight = line >= vdg(SUB_CVSTART) && line < vdg(SUB_CVEND);
		u32 *const dest = (y >= 0 && y < m_sub_picture.height()) ? &m_sub_picture.pix(y) : nullptr;
		int next = 0; // the next command to take
		u32 colors = color, contrasts = contrast;
		for (int i = 0; i < width; )
		{
			// a run: 1-3 pixels in 4 bits, 4-15 in 8, 16-63 in 12, 64-255
			// in 16, or 0 in 16 for the rest of the line
			u32 code = nibble();
			if (code < 0x4)
			{
				code = (code << 4) | nibble();
				if (code < 0x10)
				{
					code = (code << 4) | nibble();
					if (code < 0x40)
						code = (code << 4) | nibble();
				}
			}
			int const run = (code >> 2) ? (code >> 2) : width - i;
			u32 const value = code & 3;
			for (int end = std::min(i + run, width); i < end; i++)
			{
				int const x = x0 + i;
				if (highlight)
					for ( ; next < count && commands[next].x <= x; next++)
					{
						colors = nibbles_to_bytes(commands[next].color);
						contrasts = nibbles_to_bytes(commands[next].contrast);
					}
				u32 const level = BIT(contrasts, value * 8, 4);
				if (!dest || x < 0 || x >= m_sub_picture.width() || !level)
					continue;
				u32 const entry = vdg(CLUT + (clut | BIT(colors, value * 8, 4)));
				// the contrast runs the other way from the transparency
				dest[x] = (entry & ~0xffU) | (BIT(ctrl, 14) ? entry & 0xff : (15 - level) * 0x11);
			}
		}
		// each line starts on a byte
		data = (data + 1) & ~1U;
	}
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
	case 0x36: // subColor and subContrast: 4 bits each
	case 0x37:
		value = nibbles_to_bytes(data);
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
		field_fetch();
		m_dmac_channel[BIT(command, 28, 2)][BIT(command, 24, 4)] = data;
		if (BIT(command, 28, 2) == 0 && BIT(command, 24, 4) == CHANNEL_LINE)
			main_line_write(data);
	}
	return false;
}

// The N501's player can steer the main channel's fetch a line at a time:
// in each line it writes register a, bits 23-12 the map line the next line
// shows (it does so for a DVD-Video test disc made with ffmpeg and
// dvdauthor, giving the frame's lines in turn to the two fields).  Each
// such line is kept for a frame.
void nuon_aries2_device::main_line_write(u32 data)
{
	u32 const vlen = video_vlen(), half = (vlen + 1) / 2;
	u32 const vcount = (machine().time().as_ticks(clock() / 2) / video_hlen()) % vlen;
	u32 const field = vcount >= half;
	u32 const line = vcount - (field ? half : 0) + 1;
	if (line < std::size(m_main_line[0]))
	{
		m_main_line[field][line] = BIT(data, 12, 12);
		m_main_line_time[field][line] = machine().time();
	}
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
	u32 group = 128;          // the bytes of a tile of pixels with its Zs
	u32 plane = 0;            // and other maps, and where the pixels are
	bool cluster = false;
	u32 base = 0, xsize = 0;  // the map: base address, width in 8 pixels
	int x0 = 0, x1 = 0;       // the window: first pixel and the one after
	int y0 = 0, y1 = 0;       // and first and last line, both fields
	u32 vstart = 0;           // the first line of a field
	u32 hstep = 0x800;        // map pixels to a screen pixel, 3.11
	u32 vlines = 1;           // map lines a field line moves on: 2 when
	u32 vstep = 0x4000;       // the fields are interleaved, then scaled
	u32 vline = 0;            // the field's first map line and the
	u32 vfrac = 0;            // fraction it starts at, 1.14
	int taps = 1;             // the vertical filter: 1 (none), 2 or 4
	u32 hfirst = 0;           // the first pixel's position, 2.11
	u32 clut_high = 0;        // the upper bits of a 4-bit pixel's color
	u8 alpha16 = 0;           // a 16-bit overlay's transparency
	bool mpeg = false;        // an MPEG frame: Y, and Cr and Cb at half
	u32 chroma = 0;           // resolution, laid out as the MCU writes
	u32 width_mb = 0;         // them, this many macroblocks wide
	bool interlaced = false;  // chroma lines belong to fields
	bool chroma_mix = false;  // chroma mixed from the two nearest lines
};

nuon_aries2_device::video_channel nuon_aries2_device::video_setup(bool overlay, int field)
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
	case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: break;
	case 16: case 17: case 18: case 19:
		if (overlay)
			return c;
		c.mpeg = true;
		c.interlaced = mode >= 18;
		c.chroma_mix = BIT(mode, 0);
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
	case 5: case 9: case 10: case 11: case 13: case 14: c.bits = 16; break;
	case 6: c.bits = 32; break;
	default:
		LOGVIDEO("%s channel DMA type %d not shown\n", overlay ? "overlay" : "main", type);
		return c;
	}
	if (!c.mpeg && c.clut != (c.bits <= 8))
	{
		LOGVIDEO("%s channel mode %d with DMA type %d not shown\n", overlay ? "overlay" : "main", mode, type);
		return c;
	}
	map_planes(type, c.group, c.plane);
	c.cluster = BIT(dmac[CHANNEL_FIELD], 14);
	if (c.mpeg)
	{
		// register 2 is the chroma map, register 8 the width in 16s
		c.chroma = dmac[CHANNEL_CHROMA] << 7;
		c.width_mb = BIT(dmac[CHANNEL_COLUMNS], 0, 10);
	}
	int const tile_width = 128 / c.bits; // pixels across a tile row
	c.on = true;
	c.base = dmac[CHANNEL_BASE] << 7;
	c.xsize = BIT(dmac[CHANNEL_COLUMNS], 0, 10) * tile_width * (c.cluster ? 2 : 1) / 8;
	c.x0 = (int(vdg(overlay ? OVERLAY_HSTART : MAIN_HSTART)) - int(ACTIVE_HSTART)) / 4;
	c.x1 = (int(vdg(overlay ? OVERLAY_HEND : MAIN_HEND)) - int(ACTIVE_HSTART)) / 4;
	c.vstart = vdg(overlay ? OVERLAY_VSTART : MAIN_VSTART);
	c.y0 = (int(c.vstart) - int(ACTIVE_VSTART)) * 2;
	c.y1 = (int(vdg(overlay ? OVERLAY_VEND : MAIN_VEND)) - int(ACTIVE_VSTART)) * 2 + 1;
	// a map of whole frames, fetched a field at a time, moves on two lines
	// for each line of a field (the software sets 2 in register 9, and
	// starts the second field a line down); a map of one field, one line
	if (BIT(dmac[CHANNEL_FIELD], 20, 2))
		c.vlines = BIT(dmac[CHANNEL_FIELD], 20, 2);
	if (dmac[CHANNEL_VSTEP] & ~1U)
		c.vstep = dmac[CHANNEL_VSTEP] & ~1U;
	c.vline = BIT(m_field_start[field][overlay ? 1 : 0][0], 12, 12);
	c.vfrac = BIT(m_field_start[field][overlay ? 1 : 0][1], 0, 14);
	switch (BIT(dmac[CHANNEL_COLUMNS], 13, 3))
	{
	case 0: break;
	case 2: c.taps = 2; break;
	case 7: c.taps = 4; break;
	default:
		LOGVIDEO("%s channel vertical filter %d not known\n", overlay ? "overlay" : "main", BIT(dmac[CHANNEL_COLUMNS], 13, 3));
		break;
	}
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
		// a frame line 2k (the first field's line k) or 2k + 1 (the
		// second's): the chroma line nearest, of the same field for
		// interlaced pictures, or the two nearest mixed
		auto const pair = [&] (u32 cy)
		{
			return u32(sdram.read_byte(c.chroma + mpeg_chroma_offset(c.width_mb, mx >> 1, cy, true)) << 16
					| sdram.read_byte(c.chroma + mpeg_chroma_offset(c.width_mb, mx >> 1, cy, false)) << 8);
		};
		auto const mix = [] (u32 a, u32 b, u32 wa, u32 wb)
		{
			u32 const n = wa + wb;
			return ((BIT(a, 16, 8) * wa + BIT(b, 16, 8) * wb + n / 2) / n) << 16 | ((BIT(a, 8, 8) * wa + BIT(b, 8, 8) * wb + n / 2) / n) << 8;
		};
		u32 const k = my >> 1;
		bool const second = BIT(my, 0);
		u32 crcb;
		if (!c.chroma_mix)
			crcb = pair(c.interlaced ? ((my >> 2) << 1) | (my & 1) : k);
		else if (!c.interlaced)
			// the first line of each field is the manual's special case
			crcb = !k ? pair(second) : second ? mix(pair(k), pair(k + 1), 3, 1) : mix(pair(k - 1), pair(k), 1, 3);
		else if (!second)
			// the first field's chroma lines 0, 2, 4 ...
			crcb = BIT(k, 0) ? mix(pair(k - 1), pair(k + 1), 1, 1) : pair(k);
		else
		{
			// the second field's 1, 3, 5 ...
			u32 const i = (k - 1) >> 1;
			crcb = !k ? pair(1) : BIT(k - 1, 0) ? mix(pair(2 * i + 1), pair(2 * i + 3), 1, 3) : mix(pair(2 * i + 1), pair(2 * i + 3), 3, 1);
		}
		return (sdram.read_byte(c.base + mpeg_luma_offset(c.width_mb, mx, my)) << 24) | crcb;
	}
	bool low;
	u32 const addr = c.base + pixel_offset(c.xsize, mx, my, c.bits, c.cluster, c.group, c.plane, low);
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
	// a pixel over what is drawn: transparency 0 shows the pixel, ff what
	// is under it
	auto const blend = [] (u32 &dest, u32 pixel, u32 alpha)
	{
		if (!alpha)
			dest = ycrcb_to_rgb(pixel);
		else if (alpha != 0xff)
		{
			rgb_t const over = ycrcb_to_rgb(pixel), under = dest;
			auto const mix = [alpha] (u8 a, u8 b) { return u8((a * (255 - alpha) + b * alpha) / 255); };
			dest = rgb_t(mix(over.r(), under.r()), mix(over.g(), under.g()), mix(over.b(), under.b()));
		}
	};
	bitmap.fill(ycrcb_to_rgb(vdg(VID_BORDER) << 8), cliprect);
	field_fetch();
	attotime const frame = attotime::from_ticks(u64(video_hlen()) * video_vlen(), clock() / 2);
	for (int overlay = 0; overlay < 2; overlay++)
	{
		// the sub-picture goes between the main channel and the overlay
		if (overlay)
			for (int y = cliprect.min_y; y <= std::min(cliprect.max_y, m_sub_picture.height() - 1); y++)
				for (int x = cliprect.min_x; x <= std::min(cliprect.max_x, m_sub_picture.width() - 1); x++)
					blend(bitmap.pix(y, x), m_sub_picture.pix(y, x), m_sub_picture.pix(y, x) & 0xff);

		video_channel const fields[2] = { video_setup(overlay, 0), video_setup(overlay, 1) };
		for (int field = 0; field < 2; field++)
		{
			video_channel const &c = fields[field];
			if (!c.on)
				continue;
			int const top = std::max(cliprect.min_y, c.y0), bottom = std::min(cliprect.max_y, c.y1);
			int const left = std::max(cliprect.min_x, c.x0), right = std::min(cliprect.max_x, c.x1 - 1);
			for (int y = top + ((top - c.y0 + field) & 1); y <= bottom; y += 2)
			{
				u32 *const dest = &bitmap.pix(y);
				// both fields at once: the line of the field, where its
				// fetch is and the filter's taps (in 1/16384s) on the map
				// lines from the one before it to the one after next
				u32 const line = (y - c.y0) >> 1;
				u32 const position = c.vfrac + line * c.vstep, frac = BIT(position, 0, 14);
				u32 my = c.vline + (position >> 14) * c.vlines;
				u32 const vline = c.vstart + line;
				if (!overlay && vline < std::size(m_main_line[0]) && !m_main_line_time[field][vline].is_never()
						&& m_main_line_time[field][vline] + frame > machine().time())
					my = m_main_line[field][vline];
				u32 taps[4] = { 0, 0x4000, 0, 0 };
				if (c.taps == 2)
				{
					taps[1] = 0x4000 - frac;
					taps[2] = frac;
				}
				else if (c.taps == 4)
				{
					// from 3/16, 10/16, 3/16 at 0 to a half each at 1/2,
					// and the same the other way to the next line
					u32 const t = frac <= 0x2000 ? frac * 2 : (0x4000 - frac) * 2;
					u32 const outer = 3 * (0x4000 - t) / 16, inner = (10 * (0x4000 - t) + 8 * t) / 16;
					taps[frac <= 0x2000 ? 0 : 3] = outer;
					taps[frac <= 0x2000 ? 1 : 2] = inner;
					taps[frac <= 0x2000 ? 2 : 1] = 0x4000 - outer - inner;
				}
				for (int x = left; x <= right; x++)
				{
					u32 const mx = (c.hfirst + (x - c.x0) * c.hstep) >> 11;
					u32 pixel = video_pixel(c, mx, my, overlay);
					if (c.taps > 1)
					{
						// each byte mixed; of an MPEG frame, Y alone (as the
						// manual's list of chip bugs says)
						u32 sum[4] = { };
						for (int i = 0; i < 4; i++)
							if (taps[i])
							{
								u32 const p = i == 1 ? pixel : video_pixel(c, mx, (i || my) ? my + i - 1 : 0, overlay);
								for (int b = 0; b < 4; b++)
									sum[b] += BIT(p, b * 8, 8) * taps[i];
							}
						u32 mixed = 0;
						for (int b = 0; b < 4; b++)
							mixed |= std::min<u32>((sum[b] + 0x2000) >> 14, 0xff) << (b * 8);
						pixel = c.mpeg ? (mixed & 0xff000000) | (pixel & 0xffffff) : mixed;
					}
					// in the overlay, a color of all zeros is transparent
					blend(dest[x], pixel, (overlay && !(pixel & ~0xffU)) ? 0xff : pixel & 0xff);
				}
			}
		}
	}
	return 0;
}
