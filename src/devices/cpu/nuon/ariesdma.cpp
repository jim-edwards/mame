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
    inverted, and a 32-bit Z's halves swapped as its pixel's are.  The
    map's base is added.

    A transfer runs across x, then down y; with V, down y first.  A counts
    x (with V, y) down from the start instead of up, B the other one; x
    wraps at 1024.

    A transfer takes a fixed time plus a time per long, by bus and
    direction, and keeps its bus busy a little longer after the MPE sees it
    done, so transfers one after another cost more a long than one alone.
    Transfers on the Main Bus wait for each other's, whichever MPE asked;
    on the Other Bus they wait only for the same MPE's.  Fitted to
    nuon-probe on an N501: one transfer at a time (dmatick, runs 14 and
    15), back to back (T5, runs 12 and 15), and against another MPE's.
    The player's times vary between runs, by as much as 2x at some
    lengths, presumably with what else is on the bus; the fits leave
    those outliers out.

    mdmactl and odmactl count the commands taken and not finished (bits
    3-0) and say when the pointer must not be written (pending, bit 4).
    On an N501 pending is set for about 8 ticks after each write, while the
    controller takes the command, and while the Main Bus has five commands
    active or the Other Bus two.  Ballistic's picture decoders write
    commands as fast as pending allows.

    TODO:
    - contention from video and the other units on the buses
    - pixel transfer timing: costed as a linear one moving as many longs
      as the pixels fill in MPE memory, unmeasured
    - linear reads in the sparse modes, the byte and word mode, and
      chaining
    - the triple and double buffer types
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
// MPE sees it done, and the bus busy DMA_RECOVERY + tail * longs / 100 more
struct dma_cost { u32 base, per_long, tail; };
u32 const DMA_RECOVERY = 13;
dma_cost const DMA_COST[2][2] = {
	{ { 14, 102, 103 }, { 26, 141, 50 } },  // Main Bus: write, read
	{ { 43, 171, 48 }, { 47, 173, 32 } } }; // Other Bus: write, read

enum : u32
{
	DMA_BATCH = 1U << 30,
	DMA_REMOTE = 1U << 28,
	DMA_DIRECT = 1U << 27,
	DMA_DUP = 1U << 26,
	DMA_READ = 1U << 13
};

} // anonymous namespace

// the byte offset of pixel (x, y) in a tiled map, from its base; for 4-bit
// pixels also which nibble
u32 nuon_aries2_device::pixel_offset(u32 xsize, u32 x, u32 y, int bits, bool cluster, bool z_tiles, bool &low_nibble)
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
	return tile * (z_tiles ? 256 : 128) + (z_tiles ? 128 : 0) + within;
}

attotime nuon_aries2_device::dma_request(u8 mpe, bool other_bus, u32 command)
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
		switch (BIT(cmd[0], 14, 2))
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
				longs = dma_pixel(mpe, cmd);
			break;
		default:
			LOGDMA("MPE %d: DMA command type %d not emulated (%08x %08x %08x %08x)\n", mpe, BIT(cmd[0], 14, 2),
					cmd[0], cmd[1], cmd[2], cmd[3]);
			break;
		}

		// the data moves now; the MPE sees the transfer finish when the bus
		// would have, after the ones before it
		dma_cost const &cost = DMA_COST[other_bus][BIT(cmd[0], 13)];
		attotime const start = std::max(now, free);
		done = start + m_mpe[mpe]->clocks_to_attotime(cost.base + (cost.per_long * longs + 50) / 100);
		free = done + m_mpe[mpe]->clocks_to_attotime(DMA_RECOVERY + (cost.tail * longs + 50) / 100);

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

	// the mode's low three bits spread a write: every second, fourth or
	// eighth long of the bus side, or with bit 0, each long's two halves
	// to every second, fourth or eighth halfword from a halfword boundary
	u32 const mode = BIT(flags, 0, 5);
	if (mode && (read || mode == 1 || mode > 7))
	{
		LOGDMA("MPE %d: linear DMA mode %02x%s not emulated\n", mpe, mode, read ? " (read)" : "");
		return 0;
	}
	if (mode)
	{
		bool const halves = BIT(mode, 0);
		u32 const stride = 1U << BIT(mode, 1, 2);
		u32 const internal = dma_internal(mpe, flags, cmd[2] & ~3U);
		u32 const first = direct ? cmd[2] : bus.read_dword(internal);
		u32 const to = halves ? cmd[1] & ~1U : base;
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

// returns how many longs of MPE memory it moved
u32 nuon_aries2_device::dma_pixel(u8 mpe, const u32 *cmd)
{
	address_space &bus = space(AS_MAIN_BUS);
	u32 const flags = cmd[0];
	u32 const mode = BIT(flags, 0, 12);
	u32 const xsize = BIT(flags, 16, 8);
	u32 const base = cmd[1] & ~1U;
	u32 const x0 = BIT(cmd[2], 0, 11), xlen = BIT(cmd[2], 16, 10);
	u32 const y0 = BIT(cmd[3], 0, 11), ylen = BIT(cmd[3], 16, 10);
	u32 const internal = dma_internal(mpe, flags, cmd[4] & ~3U);
	bool const read = flags & DMA_READ;
	bool const cluster = BIT(mode, 11), back_b = BIT(mode, 9), vertical = BIT(mode, 8), back_a = BIT(mode, 0);
	u8 const type = BIT(mode, 4, 4);
	u8 const zcmp = BIT(mode, 1, 3);

	bool const direct = flags & DMA_DIRECT;
	if (BIT(flags, 29) || (direct && read))
	{
		LOGDMA("MPE %d: chained pixel DMA, or a direct read, not emulated\n", mpe);
		return 0;
	}

	// sizes in SDRAM and in MPE memory, in bits; type 8 is 32-bit pixels in
	// MPE memory stored as 16-bit ones, and types 5 and 6 with ZZZ 7 move
	// pixels alone
	int dram_bits, mpe_bits;
	bool z = false;
	switch (type)
	{
	case 1: dram_bits = mpe_bits = 4; break;
	case 2: dram_bits = mpe_bits = 16; break;
	case 3: dram_bits = mpe_bits = 8; break;
	case 4: dram_bits = mpe_bits = 32; break;
	case 5: dram_bits = 16; z = true; mpe_bits = zcmp == 7 ? 16 : 32; break;
	case 6: dram_bits = 32; z = true; mpe_bits = zcmp == 7 ? 32 : 64; break;
	case 8: dram_bits = 16; mpe_bits = 32; break;
	default:
		LOGDMA("MPE %d: pixel DMA type %d not emulated\n", mpe, type);
		return 0;
	}
	bool const z_moves = z && zcmp != 7;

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

	u32 const outer = vertical ? xlen : ylen, inner = vertical ? ylen : xlen;
	bool const back_x = vertical ? back_b : back_a, back_y = vertical ? back_a : back_b;
	u32 k = 0;
	for (u32 o = 0; o < outer; o++)
	{
		for (u32 i = 0; i < inner; i++, k++)
		{
			u32 const dx = vertical ? o : i, dy = vertical ? i : o;
			u32 const x = (back_x ? x0 - dx : x0 + dx) & 1023;
			u32 const y = (back_y ? y0 - dy : y0 + dy) & 2047;
			bool low;
			u32 const offs = pixel_offset(xsize, x, y, dram_bits, cluster, z, low);
			// the Z sits where its pixel would in the tile before, with byte
			// address bit 2 inverted (halfword index bit 1, word index bit 0)
			u32 const zaddr = (offs - 128) ^ 4;
			bool const swap = dram_bits == 32 && BIT(x, 0);

			if (read)
			{
				u32 p = dram_read(offs, dram_bits, low);
				if (swap)
					p = std::rotl<u32>(p, 16);
				u64 value = p;
				if (type == 5 && z_moves)
					value = (p << 16) | dram_read(zaddr, 16, false);
				else if (type == 6 && z_moves)
					value = (u64(p) << 32) | (swap ? std::rotl<u32>(dram_read(zaddr, 32, false), 16) : dram_read(zaddr, 32, false));
				mpe_write(k, value);
				continue;
			}

			u64 const v = mpe_read(k);
			u32 pixel, zval = 0;
			switch (type)
			{
			case 5: pixel = z_moves ? u32(v >> 16) : u32(v); zval = u32(v) & 0xffff; break;
			case 6: pixel = z_moves ? u32(v >> 32) : u32(v); zval = u32(v); break;
			case 8: pixel = direct ? u32(v) : (BIT(v, 26, 6) << 10) | (BIT(v, 19, 5) << 5) | BIT(v, 11, 5); break;
			default: pixel = u32(v); break;
			}
			if (z_moves && zcmp && inhibit(dram_read(zaddr, dram_bits, false), zval))
				continue;
			dram_write(offs, dram_bits, low, swap ? std::rotl<u32>(pixel, 16) : pixel);
			if (z_moves)
				dram_write(zaddr, dram_bits, false, swap ? std::rotl<u32>(zval, 16) : zval);
		}
	}
	return (xlen * ylen * mpe_bits + 31) / 32;
}

