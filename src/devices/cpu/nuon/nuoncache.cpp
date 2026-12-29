// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the data and instruction caches

    MPEs 0 and 3 reach memory outside their local windows through a data
    cache (and an instruction cache for code).  dcachectl sets it up: ways
    (bits 10-8, plus one), way size (5-4: 1, 2, 4 or 8K) and block size
    (1-0: 16, 32, 64 or 128 bytes).  As measured on a Samsung DVD-N501:

    - The tags are in the data tag RAM, way after way: way w, set s at
      20400000 + w * (sets * 4) + s * 4.  A tag is the line's address with
      bit 0 for valid, bit 1 for dirty and bit 4 when the upper 16 bytes
      have been written.
    - The lines themselves are in the MPE's data RAM: way w, set s at
      20100000 + w * way size + s * block size.
    - dcachectl bits 13-12 hold the way last used, by a hit or a fill, in
      any set: the cache's only replacement state.  A miss fills the way
      after it, whatever that way holds, writing it back first if dirty.
    - The cache is write-back and allocates on a store miss, one access
      late: the tags stay as they were, the way field already points at
      the way to fill and bit 29 is set, until the next access through the
      cache or the fill time, whichever comes first, when the line is
      filled and the store lands.
    - DMA neither sees nor updates the cache.

    The instruction cache, set up by icachectl the same way, keeps its
    lines in instruction RAM: a line from address A at 20300000 + (A mod
    the way size), its tag (the line's address with bit 0 for valid) one
    word per line in the instruction tag RAM.  A miss costs about 63
    ticks from Main Bus SDRAM.

    Timing: the ways are searched one a tick, starting with the way last
    used, so a hit in another way costs a tick for each way passed over.
    A miss searches them all, then waits for the whole line: 45 ticks from
    Main Bus SDRAM, 72 from the System Bus, and 14 more for a 32-byte line
    when a dirty line is written back first (other line sizes are taken
    in proportion, not measured).  A hit or a second miss straight after
    costs no more than it would otherwise.  Main Bus SDRAM keeps one row
    open in all, the 1 KB row read last, and a line from it comes 3 ticks
    sooner; an idle bus keeps it open (for at least 1100 ticks), the
    display's fetches close it.  A fill from SDRAM that a DMA transfer has
    waits for the part of the transfer under way (see sdram_fill in
    ariesdma.cpp); the other MPEs' fills are not counted.  The display's fetches
    also hold a miss up while a line is displayed, by up to 14 ticks, by
    when in the fetch's 16-tick round it starts (see display_hold in
    ariesvideo.cpp; with the display off every miss takes the time above).
    A miss that starts within 22 ticks of the last fill's end is held for
    at most 10: without that, back-to-back misses settle at one place in
    the round and are held 7 ticks each on average, where the player's
    are held 1 to 2 (nuon-probe's vidk tests).  In the lines where a 32-bit
    picture's fetch does more, misses are held up more, back-to-back ones
    by about 22 ticks each.

    TODO:
    - misses one after another: on the player the time of a run of them
      varies by a few ticks from one run to the next, even from the same
      tick, and the hold a miss gets depends on more than the last miss:
      the player's display seems to put off a fetch that finds the bus
      busy, which a table by place cannot show
*/

#include "emu.h"
#include "nuon.h"

namespace {

constexpr u32 TAG_VALID = 1U << 0;
constexpr u32 TAG_DIRTY = 1U << 1;
constexpr u32 TAG_UPPER = 1U << 4;
constexpr u32 DC_FILLING = 1U << 29;

// ticks to bring a line in, by bus, the ticks a line from Main Bus SDRAM's
// open row saves, and the ticks to write a dirty 32-byte line back first
constexpr u32 FILL_MAIN = 45;
constexpr u32 FILL_OTHER = 72;
constexpr u32 OPEN_ROW_SAVES = 3;
constexpr u32 WRITEBACK_32 = 14;
constexpr u32 IFILL = 63;
// a Main Bus fill that starts this soon after the last one ended is held by
// the display less (see display_hold in ariesvideo.cpp)
constexpr u32 HOLD_SOON = 22;

} // anonymous namespace

// the ticks a search costs: one for each way tried before the one found,
// starting with the way last used; a miss tries them all
void nuon_mpe_device::dcache_search_cost(int way, const cache_shape &c)
{
	u32 const first = BIT(m_config[2], 12, 2);
	m_stall += way < 0 ? c.ways - 1 : (u32(way) + c.ways - first) % c.ways;
}

bool nuon_mpe_device::cache_shape_of(u32 ctl, cache_shape &shape) const
{
	if (!m_tag_size || m_bus_read.isnull())
		return false;
	shape.ways = BIT(ctl, 8, 3) + 1;
	shape.way_size = 1024 << BIT(ctl, 4, 2);
	shape.block = 16 << BIT(ctl, 0, 2);
	shape.sets = shape.way_size / shape.block;
	return true;
}

// the way holding line in set, or -1
int nuon_mpe_device::dcache_find(u32 line, const cache_shape &c, u32 set)
{
	for (u32 w = 0; w < c.ways; w++)
	{
		u32 const tag = tag_at(m_dtags, w * c.sets + set);
		if ((tag & TAG_VALID) && (tag & ~(c.block - 1)) == line)
			return w;
	}
	return -1;
}

// bring the line holding addr into the way after the one last used,
// writing that way back first if dirty; returns the way
u32 nuon_mpe_device::dcache_fill(u32 addr, const cache_shape &c)
{
	u32 const line = addr & ~(c.block - 1);
	u32 const set = (addr / c.block) % c.sets;
	u32 const way = (BIT(m_config[2], 12, 2) + 1) % c.ways;
	u32 const tag_addr = 0x20400000 + (way * c.sets + set) * 4;
	u32 const data = 0x20100000 + way * c.way_size + set * c.block;
	u32 const old = m_program.read_dword(tag_addr);
	// the row a Main Bus access leaves open (System Bus SDRAM's rows are
	// not measured)
	auto const row = [this] (u32 a)
	{
		if (a < 0x80000000)
		{
			m_dc_open_row = a >> 10;
			m_dc_row_opened = local_time();
		}
	};
	if ((old & TAG_VALID) && (old & TAG_DIRTY))
	{
		m_stall += WRITEBACK_32 * c.block / 32;
		u32 const victim = old & ~(c.block - 1);
		for (u32 i = 0; i < c.block; i += 4)
			m_bus_write(victim + i, m_program.read_dword(data + i));
		row(victim);
	}
	if (line >= 0x80000000)
		m_stall += FILL_OTHER + (m_sdram_fill.isnull() ? 0 : m_sdram_fill(m_number, true));
	else
	{
		bool const open = (line >> 10) == m_dc_open_row
				&& (m_display_fetching.isnull() || !m_display_fetching(m_number, m_dc_row_opened));
		u32 const fill = open ? FILL_MAIN - OPEN_ROW_SAVES : FILL_MAIN;
		attotime const now = local_time();
		bool const soon = now < m_dc_fill_end + clocks_to_attotime(HOLD_SOON);
		u32 hold = m_display_hold.isnull() ? 0 : m_display_hold(m_number, soon);
		if (!m_sdram_fill.isnull())
			hold += m_sdram_fill(m_number, false);
		m_stall += fill + hold;
		m_dc_fill_end = now + clocks_to_attotime(fill + hold);
	}
	row(line);
	for (u32 i = 0; i < c.block; i += 4)
		m_program.write_dword(data + i, m_bus_read(line + i));
	m_program.write_dword(tag_addr, line | TAG_VALID);
	m_config[2] = (m_config[2] & ~0x3000U) | (way << 12);
	return way;
}

// a store that missed lands, with its line, at the next access or once
// the line has had time to arrive
void nuon_mpe_device::dcache_finish_store()
{
	if (!m_dc_store_pending)
		return;
	m_dc_store_pending = false;
	m_config[2] &= ~DC_FILLING;
	cache_shape c;
	if (!cache_shape_of(m_config[2], c))
		return;
	u32 const addr = m_dc_store_addr;
	// the way field already points at the way to fill
	m_config[2] = (m_config[2] & ~0x3000U) | ((BIT(m_config[2], 12, 2) + c.ways - 1) % c.ways << 12);
	u32 const way = dcache_fill(addr, c);
	u32 const set = (addr / c.block) % c.sets;
	u32 const offs = addr & (c.block - 1);
	u32 const data = 0x20100000 + way * c.way_size + set * c.block + offs;
	switch (m_dc_store_bytes)
	{
	case 1: m_program.write_byte(data, m_dc_store_data); break;
	case 2: m_program.write_word(data & ~1U, m_dc_store_data); break;
	default: m_program.write_dword(data & ~3U, m_dc_store_data); break;
	}
	u32 const tag_addr = 0x20400000 + (way * c.sets + set) * 4;
	m_program.write_dword(tag_addr, m_program.read_dword(tag_addr) | TAG_DIRTY | (BIT(offs, 4) ? TAG_UPPER : 0));
}

u32 nuon_mpe_device::dcache_load(u32 addr, int bytes)
{
	cache_shape c;
	if (!cache_shape_of(m_config[2], c))
	{
		logerror("load from %08x on an MPE without a data cache\n", addr);
		return 0;
	}
	dcache_finish_store();
	u32 const line = addr & ~(c.block - 1);
	u32 const set = (addr / c.block) % c.sets;
	int way = dcache_find(line, c, set);
	dcache_search_cost(way, c);
	if (way < 0)
		way = dcache_fill(addr, c);
	else
		m_config[2] = (m_config[2] & ~0x3000U) | (u32(way) << 12);
	u32 const data = 0x20100000 + way * c.way_size + set * c.block + (addr & (c.block - 1));
	switch (bytes)
	{
	case 1: return m_program.read_byte(data);
	case 2: return m_program.read_word(data & ~1U);
	default: return m_program.read_dword(data & ~3U);
	}
}

void nuon_mpe_device::dcache_store(u32 addr, u32 data, int bytes)
{
	cache_shape c;
	if (!cache_shape_of(m_config[2], c))
	{
		logerror("store to %08x on an MPE without a data cache\n", addr);
		return;
	}
	dcache_finish_store();
	u32 const line = addr & ~(c.block - 1);
	u32 const set = (addr / c.block) % c.sets;
	int const way = dcache_find(line, c, set);
	dcache_search_cost(way, c);
	if (way < 0)
	{
		// allocate at the next access; point at the way to fill now
		m_dc_store_pending = true;
		m_dc_store_addr = addr;
		m_dc_store_data = data;
		m_dc_store_bytes = bytes;
		m_dc_store_due = total_cycles() + (addr >= 0x80000000 ? FILL_OTHER : FILL_MAIN);
		u32 const fill = (BIT(m_config[2], 12, 2) + 1) % c.ways;
		m_config[2] = (m_config[2] & ~0x3000U) | (fill << 12) | DC_FILLING;
		return;
	}
	m_config[2] = (m_config[2] & ~0x3000U) | (u32(way) << 12);
	u32 const offs = addr & (c.block - 1);
	u32 const where = 0x20100000 + way * c.way_size + set * c.block + offs;
	switch (bytes)
	{
	case 1: m_program.write_byte(where, data); break;
	case 2: m_program.write_word(where & ~1U, data); break;
	default: m_program.write_dword(where & ~3U, data); break;
	}
	u32 const tag_addr = 0x20400000 + (way * c.sets + set) * 4;
	m_program.write_dword(tag_addr, m_program.read_dword(tag_addr) | TAG_DIRTY | (BIT(offs, 4) ? TAG_UPPER : 0));
}

bool nuon_mpe_device::icache_present() const
{
	cache_shape c;
	return cache_shape_of(m_config[3], c);
}

// where in instruction RAM the code at addr is, filling its line first if
// the cache does not hold it (direct mapped: the first way only)
u32 nuon_mpe_device::icache_locate(u32 addr)
{
	cache_shape c;
	if (!cache_shape_of(m_config[3], c))
		return addr;
	u32 const line = addr & ~(c.block - 1);
	u32 const index = (addr % c.way_size) / c.block;
	u32 const tag_addr = 0x20480000 + index * 4;
	u32 const data = 0x20300000 + (line % c.way_size);
	u32 const tag = tag_at(m_itags, index);
	if (!(tag & TAG_VALID) || (tag & ~(c.block - 1)) != line)
	{
		// a line of the MPE's own memory (the BIOS runs code from data
		// RAM this way) comes from there, others over the buses
		bool const local = line >= 0x20000000 && line < 0x20800000;
		for (u32 i = 0; i < c.block; i += 4)
			m_program.write_dword(data + i, local ? m_program.read_dword(line + i) : m_bus_read(line + i));
		m_program.write_dword(tag_addr, line | TAG_VALID);
		m_stall += IFILL;
		// one from SDRAM shares it with the transfers there, as a data fill
		// does (not measured for instruction fills)
		if (!local && !m_sdram_fill.isnull() && (line < 0x20000000 || line >= 0x22000000))
			m_stall += m_sdram_fill(m_number, line >= 0x80000000);
	}
	return data + (addr & (c.block - 1));
}

