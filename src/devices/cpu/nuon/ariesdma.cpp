// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: DMA

    An MPE builds a command in its data RAM and writes its address to
    mdmacptr (Main Bus) or odmacptr (Other Bus).  A linear command moves
    longs between a base address anywhere on that bus and an internal
    address in MPE memory: the requesting MPE's own unless the REMOTE flag
    says it is a bus address.  DUP repeats the first long; DIRECT carries
    that long in the command.
    A write can be sparse: each long goes to every second, fourth or
    eighth long, or each half of it to every second, fourth or eighth
    halfword (the HAL writes eight interleaved runs this way at start-up).
    A read gathers the same longs or halfwords.  Started from a halfword
    that is not a long's, an N501 writes every eighth halfword as it
    should, but nothing near for every second or fourth.  Mode 1 moves
    bytes or halfwords (see dma_bytes).

    On an N501 a transfer to or from a part of an MPE's local window with
    nothing fitted writes nothing.

    A pixel command moves a block of pixels between MPE memory, where they
    are packed in order, and a pixel map in SDRAM.  An N501 keeps pixel maps
    in 128-byte tiles, 8 rows tall (nuon-probe measured every address bit):

      pixels  tile    byte address bits within the tile
      32-bit  4 x 8   word: x1^y0^y1^y2, y0, x0, y1, y2; odd x swaps halves
      16-bit  8 x 8   halfword: x0, x1^x2^y1^y2, x1, y0, y1, y2
      8-bit   16 x 8  byte: x0, x1, x2^x3^y1^y2, x2, y0, y1, y2
      4-bit   32 x 8  byte: x1, x2, x3^x4^y1^y2, x3, y0, y1, y2; even x
                      in the high nibble

    Tiles run across, then down, as many to a row as the map's width
    needs, counted mod 128.  With the cluster bit, groups of 2 x 2 tiles
    run across and down instead, the tiles in a group in the order
    (x ^ y, y), and it is the groups in a row that are counted mod 128 (a
    720-wide 32-bit map needs this: the N501's player draws its start-up
    screen in one).  Pixels with Z (types 5 and 6) have a tile of Zs before
    each tile of pixels, each Z where its pixel is with byte address bit 2
    inverted, and a 32-bit Z's halves swapped as its pixel's are.  A
    triple buffer map (types 9 to 12) has a tile of Zs and then tiles of
    16-bit pixels for its maps A, B and C, in 512 bytes; a double buffer
    map (types 13 to 15) the Zs and maps A and B, in 384.  Type 9 moves
    map C's pixels and the Zs, 10 map B's, 11 map A's, and 12 only the
    Zs; 13 moves map B's, 14 map A's, 15 only the Zs.  Types 0 and 7 move
    only the Zs of a type 5 or type 6 map.  The map's base is added.

    A transfer runs across x, then down y; with V, down y first.  A counts
    x (with V, y) down from the start instead of up, B the other one; x
    wraps at 1024.  A chained command goes on to more blocks of the same
    height, one for each long after it up to one with LAST, each giving its
    x (with V, y) and width and whether the block is a line below the last
    one's start, above it, or level with it.  A read fills the rest of its
    last long in MPE memory with zeros.

    A transfer takes a fixed time plus a time per long, by bus and
    direction, and keeps its bus busy a little longer after the MPE sees it
    done, so transfers one after another cost more a long than one alone.
    Transfers on the Main Bus wait for each other's, whichever MPE asked;
    on the Other Bus they wait only for the same MPE's.  A linear Main Bus
    transfer takes the time it does with the display off, measured to the
    tick (nuon-probe's dmavid tests); with the display on a read takes 3
    ticks more to open the SDRAM row its fetches closed, and in a line of
    the picture the fetches hold a transfer up, a long one to twice that
    time with 32-bit pixels (see display_dma_hold in ariesvideo.cpp).  Fitted to nuon-probe on an N501:
    one transfer at a time (dmatick, runs 14 and 15; dmavid and dmaplace,
    runs 28 and 29), back to back (T5, runs 12 and 15), and against
    another MPE's.  Pixel transfers of 8, 16 and 32-bit pixels cost what
    a linear one of as many longs does, a read a tick more and a write a
    little more a long, and the display holds them up the same way
    (pixplace, run 30).  The others have their own times, by the longs
    their pixels fill in MPE memory, fitted to one at a time (pixtick):
    moving Zs with the pixels costs about 1.7 ticks a long to write and
    4.4 to read.  Type 8 seems to cost little more than its fixed time
    whatever its length (measured to 32 pixels): it is costed by the
    SDRAM longs it fills, which overstates it.  The display does not hold
    up the Other Bus, and the MPEs all see it the same way (run 30).

    Cache fills share SDRAM with the transfers there: a fill waits for the
    end of the part of a transfer under way (16 longs of a Main Bus one, 8
    of one with System Bus SDRAM) and puts the transfer back 10 or 45
    ticks, and a Main Bus transfer waits up to 20 ticks for a fill under
    way.  Fitted to MPE 1's transfers against MPE 0 missing without a
    break (nuon-probe's vsmiss tests, run 38): long reads from System Bus
    SDRAM take up to twice as long, Other Bus writes into another MPE's
    memory are not held up.

    An Other Bus transfer alone is done in 23 or 16 ticks and 1.75 a long
    (otherplace, run 31, with the runner off the buses: until then other
    traffic held about half of them up by up to 75 ticks), and the bus
    stays busy about 40 ticks more, as transfers back to back show.

    mdmactl's done counters (see nuon.cpp) count a batch as a read or a
    write by its last command.

    mdmactl and odmactl count the commands taken and not finished (bits
    3-0) and say when the pointer must not be written (pending, bit 4).
    On an N501 pending is set for about 8 ticks after each write, while the
    controller takes the command, and while the Main Bus has five commands
    active or the Other Bus two.  Ballistic's picture decoders write
    commands as fast as pending allows.

    TODO:
    - contention from the other units on the buses; between cache fills
      and transfers it is fitted to one MPE missing against another's
      transfers, and short writes into MPE memory then come out much
      slower on the player now and then, for a reason not known
    - linear Main Bus transfers a little over 100 ticks slower than the
      rest now and then, in the picture
    - pixel transfer timing on a busy bus (one at a time was measured),
      by the block's shape (8 x 8 blocks of 64 longs took 67 to 134
      ticks), and for type 8
    - the byte and word mode's writes of more than one, and from a
      halfword that is not a long's
*/

#include "emu.h"
#include "aries.h"

#include <bit>

#define LOG_DMA (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGDMA(...) LOGMASKED(LOG_DMA, __VA_ARGS__)

namespace {

// a transfer's cost in MPE ticks: base + per_long * longs / 100 until the
// MPE sees it done (but see dma_request for linear Main Bus transfers), and
// the bus busy recovery + tail * longs / 100 more
struct dma_cost { u32 base, per_long, tail, recovery; };
// a Main Bus linear transfer's ticks before it has the bus
u32 const MAIN_READ_LATENCY = 8, MAIN_WRITE_LATENCY = 4;
// against cache fills from Main Bus and System Bus SDRAM: the longs a
// transfer moves before a fill can have the SDRAM, the ticks a fill that
// comes in then puts the transfer back, and the ticks a fill keeps a
// transfer from starting
u32 const SDRAM_PART[2] = { 16, 8 };
u32 const SDRAM_FILL_HOLD[2] = { 10, 45 };
u32 const SDRAM_FILL_BLOCK[2] = { 20, 0 };
// a pixel read's ticks more than a linear one of as many longs
u32 const PIXEL_READ_EXTRA = 1;
dma_cost const DMA_COST[2][2] = {
	{ { 14, 102, 103, 13 }, { 26, 141, 50, 13 } },  // Main Bus: write, read
	{ { 17, 175, 44, 39 }, { 24, 175, 30, 36 } } }; // Other Bus: write, read

// a pixel transfer's, by the longs of MPE memory its pixels fill, but for
// 8, 16 and 32-bit pixels alone (see dma_request): those moving Zs with
// their pixels take longer (the bus tails are the linear transfers',
// unmeasured)
dma_cost const DMA_PIXEL_COST[2][2] = {
	{ { 17, 105, 103, 13 }, { 32, 100, 50, 13 } },  // write, read
	{ { 8, 165, 103, 13 }, { 14, 435, 50, 13 } } }; // with Z: write, read

enum : u32
{
	DMA_BATCH = 1U << 30,
	DMA_CHAIN = 1U << 29,
	DMA_REMOTE = 1U << 28,
	DMA_DIRECT = 1U << 27,
	DMA_DUP = 1U << 26,
	DMA_READ = 1U << 13
};

} // anonymous namespace

// how a map of a pixel type keeps its tiles: the bytes for each tile of
// pixels (with the Zs and the other maps' pixels that go with it), and
// where the type's pixels are among them; the Zs are always first
void nuon_aries2_device::map_planes(u8 type, u32 &group, u32 &plane)
{
	switch (type)
	{
	case 0: case 5: case 6: case 7: group = 256; plane = 128; break;
	case 9: group = 512; plane = 384; break;
	case 10: group = 512; plane = 256; break;
	case 11: case 12: group = 512; plane = 128; break;
	case 13: group = 384; plane = 256; break;
	case 14: case 15: group = 384; plane = 128; break;
	default: group = 128; plane = 0; break;
	}
}

// the byte offset of pixel (x, y) in a tiled map, from its base; for 4-bit
// pixels also which nibble
u32 nuon_aries2_device::pixel_offset(u32 xsize, u32 x, u32 y, int bits, bool cluster, u32 group, u32 plane, bool &low_nibble)
{
	u32 within;
	int tile_width;
	low_nibble = false;
	switch (bits)
	{
	case 32:
		tile_width = 4;
		within = ((BIT(x, 1) ^ BIT(y, 0) ^ BIT(y, 1) ^ BIT(y, 2)) | (BIT(y, 0) << 1) | (BIT(x, 0) << 2)
				| (BIT(y, 1) << 3) | (BIT(y, 2) << 4)) << 2;
		break;
	case 16:
		tile_width = 8;
		within = (BIT(x, 0) | ((BIT(x, 1) ^ BIT(x, 2) ^ BIT(y, 1) ^ BIT(y, 2)) << 1) | (BIT(x, 1) << 2)
				| (BIT(y, 0) << 3) | (BIT(y, 1) << 4) | (BIT(y, 2) << 5)) << 1;
		break;
	case 8:
		tile_width = 16;
		within = BIT(x, 0) | (BIT(x, 1) << 1) | ((BIT(x, 2) ^ BIT(x, 3) ^ BIT(y, 1) ^ BIT(y, 2)) << 2)
				| (BIT(x, 2) << 3) | (BIT(y, 0) << 4) | (BIT(y, 1) << 5) | (BIT(y, 2) << 6);
		break;
	default:
		tile_width = 32;
		within = BIT(x, 1) | (BIT(x, 2) << 1) | ((BIT(x, 3) ^ BIT(x, 4) ^ BIT(y, 1) ^ BIT(y, 2)) << 2)
				| (BIT(x, 3) << 3) | (BIT(y, 0) << 4) | (BIT(y, 1) << 5) | (BIT(y, 2) << 6);
		low_nibble = BIT(x, 0);
		break;
	}

	u32 const tiles_per_row = xsize * 8 / tile_width;
	u32 const tile_x = x / tile_width, tile_y = y >> 3;
	u32 tile;
	if (cluster)
		tile = ((tile_y >> 1) * ((tiles_per_row >> 1) & 127) + (tile_x >> 1)) * 4
				+ ((BIT(tile_x, 0) ^ BIT(tile_y, 0)) | (BIT(tile_y, 0) << 1));
	else
		tile = tile_y * (tiles_per_row & 127) + tile_x;
	return tile * group + plane + within;
}

attotime nuon_aries2_device::dma_request(u8 mpe, bool other_bus, u32 command, bool &read)
{
	address_space &local = m_mpe[mpe]->space(AS_PROGRAM);
	attotime &free = other_bus ? m_other_bus_free[mpe] : m_main_bus_free;
	attotime const now = m_mpe[mpe]->executing() ? m_mpe[mpe]->local_time() : machine().time();
	attotime done;

	// a batch runs one command after another, each starting on the vector
	// after the one before: linear commands take one vector, pixel ones two
	for (int n = 0; ; n++)
	{
		u32 cmd[6];
		for (int i = 0; i < 6; i++)
			cmd[i] = local.read_dword(command + i * 4);

		u32 longs = 0;
		u32 size = 16;
		bool with_z = false;
		read = cmd[0] & DMA_READ;
		u8 const kind = BIT(cmd[0], 14, 2);
		switch (kind)
		{
		case 0:
			longs = dma_linear(mpe, other_bus, cmd);
			break;
		case 2:
			longs = other_bus ? 0 : mcu_motion(mpe, cmd);
			break;
		case 3:
			size = 32;
			if (other_bus)
				LOGDMA("MPE %d: pixel DMA on the Other Bus\n", mpe);
			else
				longs = dma_pixel(mpe, cmd, command, size, with_z);
			break;
		default:
			LOGDMA("MPE %d: DMA command type %d not emulated (%08x %08x %08x %08x)\n", mpe, kind,
					cmd[0], cmd[1], cmd[2], cmd[3]);
			break;
		}

		// the data moves now; the MPE sees the transfer finish when the bus
		// would have, after the ones before it
		dma_cost const &cost = kind == 3 ? DMA_PIXEL_COST[with_z][read] : DMA_COST[other_bus][read];
		attotime start = std::max(now, free);
		// a transfer with SDRAM waits for a cache fill that has it
		u32 const external = cmd[1];
		bool const sdram = other_bus ? external >= 0x80000000 : (external < 0x20000000 || external >= 0x22000000);
		bool const system = other_bus;
		if (sdram)
			start = std::max(start, m_sdram_fill_end[system]);
		u8 const type = BIT(cmd[0], 4, 4);
		if (!other_bus && (kind == 0 || (kind == 3 && !with_z && type >= 2 && type <= 4)))
		{
			// a Main Bus linear transfer, or a pixel one of 8, 16 or 32-bit
			// pixels, and the display's part in it
			u32 ticks;
			if (read)
				ticks = std::min(2540 + 200 * longs, 3040 + 75 * longs) / 100 + (kind == 3 ? PIXEL_READ_EXTRA : 0);
			else if (kind == 3)
				ticks = std::max(1820U, 1600 + 90 * longs) / 100;
			else
				ticks = std::max(1720U, 1575 + 81 * longs) / 100;
			u32 const bus = ticks - (read ? MAIN_READ_LATENCY : MAIN_WRITE_LATENCY);
			done = start + m_mpe[mpe]->clocks_to_attotime(ticks + display_dma_hold(start, free, bus, longs, read));
		}
		else
			done = start + m_mpe[mpe]->clocks_to_attotime(cost.base + (cost.per_long * longs + 50) / 100);
		free = done + m_mpe[mpe]->clocks_to_attotime(cost.recovery + (cost.tail * longs + 50) / 100);
		if (sdram && longs)
		{
			// kept for the cache fills that come while it has the SDRAM
			unsigned slot = system * SDRAM_USES;
			for (unsigned i = slot + 1; i < (system + 1) * SDRAM_USES; i++)
				if (m_sdram_done[i] < m_sdram_done[slot])
					slot = i;
			u32 const ticks = m_mpe[mpe]->attotime_to_clocks(done - start);
			u32 const parts = std::max<u32>(1, (longs + SDRAM_PART[system] - 1) / SDRAM_PART[system]);
			m_sdram_start[slot] = start;
			m_sdram_done[slot] = done;
			m_sdram_part[slot] = std::max<u32>(1, ticks / parts);
			m_sdram_mpe[slot] = mpe;
			m_sdram_other_bus[slot] = other_bus;
		}

		if (!(cmd[0] & DMA_BATCH))
			break;
		if (n == 255)
		{
			LOGDMA("MPE %d: DMA batch at %08x does not end\n", mpe, command);
			break;
		}
		command += size;
	}
	return done;
}

// A cache fill from Main Bus SDRAM, or System Bus SDRAM, at an MPE's time
// has it: the fill waits for the end of the part of the transfer under way,
// and the transfer (and those after it on its bus) is put back by the time
// the fill keeps the SDRAM.  Returns the fill's wait.
u32 nuon_aries2_device::sdram_fill(u8 mpe, bool system)
{
	attotime const now = m_mpe[mpe]->local_time();
	u32 wait = 0;
	for (unsigned i = system * SDRAM_USES; i < (system + 1) * SDRAM_USES; i++)
	{
		if (!m_sdram_part[i] || now < m_sdram_start[i] || now >= m_sdram_done[i])
			continue;
		u32 const into = m_mpe[mpe]->attotime_to_clocks(now - m_sdram_start[i]);
		u32 const part_wait = m_sdram_part[i] - into % m_sdram_part[i];
		attotime const boundary = now + m_mpe[mpe]->clocks_to_attotime(part_wait);
		if (boundary >= m_sdram_done[i])
		{
			// in the last part: the fill waits for the transfer to finish
			wait = std::max<u32>(wait, m_mpe[mpe]->attotime_to_clocks(m_sdram_done[i] - now));
			continue;
		}
		wait = std::max(wait, part_wait);
		attotime const delay = m_mpe[mpe]->clocks_to_attotime(SDRAM_FILL_HOLD[system]);
		m_sdram_done[i] += delay;
		m_mpe[m_sdram_mpe[i]]->dma_delay(m_sdram_other_bus[i], now, delay);
		attotime &free = m_sdram_other_bus[i] ? m_other_bus_free[m_sdram_mpe[i]] : m_main_bus_free;
		if (free > now)
			free += delay;
	}
	m_sdram_fill_end[system] = std::max(m_sdram_fill_end[system], now + m_mpe[mpe]->clocks_to_attotime(wait + SDRAM_FILL_BLOCK[system]));
	return wait;
}

// an internal address as a bus address: local addresses are the
// requester's own memory
u32 nuon_aries2_device::dma_internal(u8 mpe, u32 flags, u32 addr) const
{
	if (flags & DMA_REMOTE)
		return addr;
	return 0x20000000 + mpe * 0x00800000 + (addr & 0x007fffff);
}

// whether a bus address in the MPE windows has memory behind it
bool nuon_aries2_device::dma_fits(u32 addr) const
{
	if (addr < 0x20000000 || addr >= 0x22000000)
		return true;
	return m_mpe[BIT(addr, 23, 2)]->dma_fits(0x20000000 | (addr & 0x007fffff));
}

// returns how many longs it moved
u32 nuon_aries2_device::dma_linear(u8 mpe, bool other_bus, const u32 *cmd)
{
	address_space &bus = space(other_bus ? AS_OTHER_BUS : AS_MAIN_BUS);
	u32 const flags = cmd[0];
	u32 const longs = BIT(flags, 16, 8);
	u32 const base = cmd[1] & ~3U;
	bool const read = flags & DMA_READ;
	bool const direct = flags & DMA_DIRECT;
	bool const dup = direct || (flags & DMA_DUP);

	// the mode's low three bits spread the bus side: every second, fourth
	// or eighth long, or with bit 0, each long's two halves in every second,
	// fourth or eighth halfword from a halfword boundary
	u32 const mode = BIT(flags, 0, 5);
	if (BIT(mode, 0, 3) == 1)
		return dma_bytes(mpe, other_bus, cmd);
	if (mode > 7)
	{
		LOGDMA("MPE %d: linear DMA mode %02x%s not emulated\n", mpe, mode, read ? " (read)" : "");
		return 0;
	}
	if (mode)
	{
		bool const halves = BIT(mode, 0);
		u32 const stride = 1U << BIT(mode, 1, 2);
		u32 const internal = dma_internal(mpe, flags, cmd[2] & ~3U);
		u32 const to = halves ? cmd[1] & ~1U : base;
		if (read)
		{
			for (u32 i = 0; i < longs; i++)
			{
				u32 data;
				if (halves)
					data = (bus.read_word(to + i * 2 * stride * 2) << 16) | bus.read_word(to + (i * 2 + 1) * stride * 2);
				else
					data = bus.read_dword(to + i * stride * 4);
				if (dma_fits(internal + i * 4))
					bus.write_dword(internal + i * 4, data);
			}
			return longs;
		}
		// an N501 writes nothing for every second or fourth halfword from
		// a halfword that is not a long's
		if (halves && stride < 8 && BIT(cmd[1], 1))
			return longs;
		u32 const first = direct ? cmd[2] : bus.read_dword(internal);
		for (u32 i = 0; i < longs; i++)
		{
			u32 const data = dup ? first : bus.read_dword(internal + i * 4);
			if (!halves)
			{
				u32 const dst = to + i * stride * 4;
				if (dma_fits(dst))
					bus.write_dword(dst, data);
				continue;
			}
			for (u32 h = 0; h < 2; h++)
			{
				u32 const dst = to + (i * 2 + h) * stride * 2;
				if (dma_fits(dst))
					bus.write_word(dst, h ? u16(data) : u16(data >> 16));
			}
		}
		return longs;
	}
	if (direct)
	{
		for (u32 i = 0; i < longs; i++)
			if (dma_fits(base + i * 4))
				bus.write_dword(base + i * 4, cmd[2]);
		return longs;
	}

	u32 const internal = dma_internal(mpe, flags, cmd[2] & ~3U);
	u32 const from = read ? base : internal;
	u32 const to = read ? internal : base;
	u32 const first = bus.read_dword(from);
	for (u32 i = 0; i < longs; i++)
	{
		u32 const src = from + i * 4, dst = to + i * 4;
		if (!dma_fits(src) || !dma_fits(dst))
			continue;
		bus.write_dword(dst, dup ? first : bus.read_dword(src));
	}
	return longs;
}

// the byte and word mode: UL (mode bits 4-3) 3 moves halfwords, 2 the
// first byte of each (bits 15-8), 1 the second (bits 7-0), between
// successive halfwords on the bus and the top half of one long in MPE
// memory, in the same place in it as on the bus; a read clears the rest of
// the long.  On an N501 a read from a halfword that is not a long's locks
// up the bus.  Returns how many longs of MPE memory it moved.
u32 nuon_aries2_device::dma_bytes(u8 mpe, bool other_bus, const u32 *cmd)
{
	address_space &bus = space(other_bus ? AS_OTHER_BUS : AS_MAIN_BUS);
	u32 const flags = cmd[0];
	u32 const count = BIT(flags, 16, 8);
	u32 const addr = cmd[1] & ~1U;
	u32 const internal = dma_internal(mpe, flags, cmd[2] & ~3U);
	u8 const ul = BIT(flags, 3, 2);
	u16 const mask = ul == 3 ? 0xffff : ul == 2 ? 0xff00 : 0x00ff;
	if (!ul)
	{
		LOGDMA("MPE %d: byte mode with UL 0\n", mpe);
		return 0;
	}
	if (flags & DMA_READ)
	{
		if (BIT(addr, 1))
		{
			LOGDMA("MPE %d: byte mode read from %08x, which locks up an N501\n", mpe, addr);
			return 0;
		}
		for (u32 i = 0; i < count; i++)
			if (dma_fits(addr + i * 2) && dma_fits(internal))
				bus.write_dword(internal, u32(bus.read_word(addr + i * 2) & mask) << 16);
		return 1;
	}
	u16 const data = ((flags & DMA_DIRECT) ? cmd[2] : bus.read_dword(internal)) >> 16;
	for (u32 i = 0; i < count; i++)
	{
		u32 const dst = addr + i * 2;
		if (!dma_fits(dst))
			continue;
		switch (ul)
		{
		case 1: bus.write_byte(dst + 1, data); break;
		case 2: bus.write_byte(dst, data >> 8); break;
		default: bus.write_word(dst, data); break;
		}
	}
	return 1;
}

// returns how many longs of MPE memory it moved (for type 8, of SDRAM; a
// direct command, taken as one), whether it moved Zs with the pixels, and
// the command's size in bytes (a chain runs on past the usual two vectors)
u32 nuon_aries2_device::dma_pixel(u8 mpe, const u32 *cmd, u32 command, u32 &size, bool &with_z)
{
	address_space &bus = space(AS_MAIN_BUS);
	u32 const flags = cmd[0];
	u32 const mode = BIT(flags, 0, 12);
	u32 const xsize = BIT(flags, 16, 8);
	u32 const base = cmd[1] & 0x7ffffffe;
	u32 const x0 = BIT(cmd[2], 0, 11), xlen = BIT(cmd[2], 16, 10);
	u32 const y0 = BIT(cmd[3], 0, 11), ylen = BIT(cmd[3], 16, 10);
	u32 const internal = dma_internal(mpe, flags, cmd[4] & 0x7ffffffc);
	bool const read = flags & DMA_READ;
	bool const cluster = BIT(mode, 11), back_b = BIT(mode, 9), vertical = BIT(mode, 8), back_a = BIT(mode, 0);
	u8 const type = BIT(mode, 4, 4);
	u8 const zcmp = BIT(mode, 1, 3);

	bool const direct = flags & DMA_DIRECT;
	bool const chain = flags & DMA_CHAIN;
	if (direct && read)
	{
		LOGDMA("MPE %d: direct pixel read, not emulated\n", mpe);
		return 0;
	}

	// sizes in SDRAM and in MPE memory, in bits; type 8 is 32-bit pixels in
	// MPE memory stored as 16-bit ones, and the types with Z move pixels
	// alone with ZZZ 7
	int dram_bits, mpe_bits;
	bool z = false, z_only = false;
	switch (type)
	{
	case 0: case 12: case 15: dram_bits = mpe_bits = 16; z = z_only = true; break;
	case 7: dram_bits = mpe_bits = 32; z = z_only = true; break;
	case 1: dram_bits = mpe_bits = 4; break;
	case 2: dram_bits = mpe_bits = 16; break;
	case 3: dram_bits = mpe_bits = 8; break;
	case 4: dram_bits = mpe_bits = 32; break;
	case 5: case 9: case 10: case 11: case 13: case 14:
		dram_bits = 16; z = true; mpe_bits = zcmp == 7 ? 16 : 32; break;
	case 6: dram_bits = 32; z = true; mpe_bits = zcmp == 7 ? 32 : 64; break;
	case 8: dram_bits = 16; mpe_bits = 32; break;
	default:
		LOGDMA("MPE %d: pixel DMA type %d not emulated\n", mpe, type);
		return 0;
	}
	bool const z_moves = z && zcmp != 7;
	u32 group, plane;
	map_planes(type, group, plane);

	// with DUP, every pixel comes from the first long, a narrower pixel
	// from its low bits (the SDK's 2D library fills 8-bit maps with the
	// color there); a direct command
	// carries its pixels in place of the internal address: in the upper
	// half, one 16-bit pixel or two 8-bit or four 4-bit ones in turn, with
	// a 16-bit Z in the lower half; a 32-bit pixel fills the long, and is
	// its own Z
	bool const dup = flags & DMA_DUP;
	auto const mpe_read = [&] (u32 k) -> u64
	{
		if (direct)
		{
			u32 const data = cmd[4];
			switch (dram_bits)
			{
			case 4: return BIT(data, 28 - 4 * (k & 3), 4);
			case 8: return BIT(data, 24 - 8 * (k & 1), 8);
			case 16: return type == 8 ? data >> 16 : z_moves ? data : data >> 16;
			default: return mpe_bits == 64 ? (u64(data) << 32) | data : data;
			}
		}
		if (dup)
		{
			// a pixel narrower than a long is the long's low bits
			u64 const first = mpe_bits == 64 ? (u64(bus.read_dword(internal)) << 32) | bus.read_dword(internal + 4)
					: bus.read_dword(internal);
			return mpe_bits >= 32 ? first : BIT(first, 0, mpe_bits);
		}
		u32 const bit = k * mpe_bits;
		u32 const addr = internal + (bit >> 5) * 4;
		if (mpe_bits == 64)
			return (u64(bus.read_dword(internal + k * 8)) << 32) | bus.read_dword(internal + k * 8 + 4);
		return BIT(bus.read_dword(addr), 32 - mpe_bits - (bit & 31), mpe_bits);
	};
	auto const mpe_write = [&] (u32 k, u64 value)
	{
		if (mpe_bits == 64)
		{
			bus.write_dword(internal + k * 8, value >> 32);
			bus.write_dword(internal + k * 8 + 4, u32(value));
			return;
		}
		u32 const bit = k * mpe_bits;
		u32 const addr = internal + (bit >> 5) * 4;
		int const shift = 32 - mpe_bits - (bit & 31);
		u32 const mask = (mpe_bits == 32 ? ~0U : ((1U << mpe_bits) - 1)) << shift;
		u32 const old = bus.read_dword(addr);
		bus.write_dword(addr, (old & ~mask) | ((u32(value) << shift) & mask));
	};
	// a field of the map: bits wide, at a byte offset (and nibble)
	auto const dram_read = [&] (u32 offs, int bits, bool low) -> u32
	{
		switch (bits)
		{
		case 4: return low ? bus.read_byte(base + offs) & 15 : bus.read_byte(base + offs) >> 4;
		case 8: return bus.read_byte(base + offs);
		case 16: return bus.read_word(base + offs);
		default: return bus.read_dword(base + offs);
		}
	};
	auto const dram_write = [&] (u32 offs, int bits, bool low, u32 value)
	{
		switch (bits)
		{
		case 4:
		{
			u8 const old = bus.read_byte(base + offs);
			bus.write_byte(base + offs, low ? (old & 0xf0) | (value & 15) : (old & 0x0f) | (value << 4));
			break;
		}
		case 8: bus.write_byte(base + offs, value); break;
		case 16: bus.write_word(base + offs, value); break;
		default: bus.write_dword(base + offs, value); break;
		}
	};
	auto const inhibit = [zcmp] (u32 target, u32 transfer)
	{
		switch (zcmp)
		{
		case 1: return target < transfer;
		case 2: return target == transfer;
		case 3: return target <= transfer;
		case 4: return target > transfer;
		case 5: return target != transfer;
		case 6: return target >= transfer;
		default: return false;
		}
	};

	// the k'th pixel in MPE memory to or from (x, y), with its Z
	u32 k = 0;
	auto const move = [&] (u32 x, u32 y)
	{
		x &= 1023;
		y &= 2047;
		bool low;
		u32 const offs = pixel_offset(xsize, x, y, dram_bits, cluster, group, plane, low);
		// the Z sits where its pixel would in the group's first tile, with
		// byte address bit 2 inverted (halfword index bit 1, word index
		// bit 0)
		u32 const zaddr = (offs - plane) ^ 4;
		bool const swap = dram_bits == 32 && BIT(x, 0);

		if (z_only)
		{
			if (read)
				mpe_write(k, dram_read(zaddr, dram_bits, false));
			else
			{
				u32 const zval = mpe_read(k);
				if (!inhibit(dram_read(zaddr, dram_bits, false), zval))
					dram_write(zaddr, dram_bits, false, swap ? std::rotl<u32>(zval, 16) : zval);
			}
			return;
		}
		if (read)
		{
			u32 p = dram_read(offs, dram_bits, low);
			if (swap)
				p = std::rotl<u32>(p, 16);
			u64 value = p;
			if (dram_bits == 16 && z_moves)
				value = (p << 16) | dram_read(zaddr, 16, false);
			else if (dram_bits == 32 && z_moves)
				value = (u64(p) << 32) | (swap ? std::rotl<u32>(dram_read(zaddr, 32, false), 16) : dram_read(zaddr, 32, false));
			mpe_write(k, value);
			return;
		}

		u64 const v = mpe_read(k);
		u32 pixel, zval = 0;
		switch (type)
		{
		case 5: case 9: case 10: case 11: case 13: case 14:
			pixel = z_moves ? u32(v >> 16) : u32(v); zval = u32(v) & 0xffff; break;
		case 6: pixel = z_moves ? u32(v >> 32) : u32(v); zval = u32(v); break;
		case 8: pixel = direct ? u32(v) : (BIT(v, 26, 6) << 10) | (BIT(v, 19, 5) << 5) | BIT(v, 11, 5); break;
		default: pixel = u32(v); break;
		}
		if (z_moves && zcmp && inhibit(dram_read(zaddr, dram_bits, false), zval))
			return;
		dram_write(offs, dram_bits, low, swap ? std::rotl<u32>(pixel, 16) : pixel);
		if (z_moves)
			dram_write(zaddr, dram_bits, false, swap ? std::rotl<u32>(zval, 16) : zval);
	};

	// the pixels run along strips (rows, or with V columns), A counting
	// along them backwards and B across them
	auto const strips = [&] (u32 across, u32 count, u32 along, u32 len)
	{
		for (u32 o = 0; o < count; o++)
		{
			for (u32 i = 0; i < len; i++, k++)
			{
				u32 const a = back_a ? along - i : along + i, b = back_b ? across - o : across + o;
				move(vertical ? b : a, vertical ? a : b);
			}
		}
	};
	// a read fills MPE memory a long at a time, the rest of the last one
	// with zeros
	auto const finish = [&] () -> u32
	{
		if (read)
			for (u32 j = k; (j * mpe_bits) & 31; j++)
				mpe_write(j, 0);
		with_z = z_moves && !z_only;
		if (direct)
			return 1;
		return (k * (type == 8 ? dram_bits : mpe_bits) + 31) / 32;
	};
	u32 const height = vertical ? xlen : ylen;
	if (!chain)
	{
		strips(vertical ? x0 : y0, height, vertical ? y0 : x0, vertical ? ylen : xlen);
		return finish();
	}

	// a chain: the command's block, then a block as tall (with V, as
	// wide) for each chain word after the command, which gives its start
	// and length and steps across by one from the block before's start or
	// not at all; it ends at a word with LAST (an N501 goes on past a
	// PLAST)
	address_space &local = m_mpe[mpe]->space(AS_PROGRAM);
	u32 across = vertical ? x0 : y0;
	strips(across, height, vertical ? y0 : x0, vertical ? ylen : xlen);
	int n = 5;
	for ( ; n < 255; n++)
	{
		u32 const word = local.read_dword(command + n * 4);
		if (BIT(word, 14, 2) != 1)
			across += BIT(word, 15) ? -1 : 1;
		strips(across, height, BIT(word, 0, 11), BIT(word, 16, 10));
		if (BIT(word, 30))
			break;
	}
	size = std::max<u32>(32, ((n + 1) * 4 + 15) & ~15U);
	return finish();
}

