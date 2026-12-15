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

    On an N501 a transfer to or from a part of an MPE's local window with
    nothing fitted writes nothing.

    TODO:
    - timing: a command completes at once
    - the sparse and byte/word linear modes, chaining and batches
*/

#include "emu.h"
#include "aries.h"

#define LOG_DMA (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGDMA(...) LOGMASKED(LOG_DMA, __VA_ARGS__)

namespace {

enum : u32
{
	DMA_REMOTE = 1U << 28,
	DMA_DIRECT = 1U << 27,
	DMA_DUP = 1U << 26,
	DMA_READ = 1U << 13
};

} // anonymous namespace

void nuon_aries2_device::dma_request(u8 mpe, bool other_bus, u32 command)
{
	address_space &local = m_mpe[mpe]->space(AS_PROGRAM);
	u32 cmd[6];
	for (int i = 0; i < 6; i++)
		cmd[i] = local.read_dword(command + i * 4);

	switch (BIT(cmd[0], 14, 2))
	{
	case 0:
		dma_linear(mpe, other_bus, cmd);
		break;
	default:
		LOGDMA("MPE %d: DMA command type %d not emulated (%08x %08x %08x %08x)\n", mpe, BIT(cmd[0], 14, 2),
				cmd[0], cmd[1], cmd[2], cmd[3]);
		break;
	}
	m_mpe[mpe]->dma_done(other_bus);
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

void nuon_aries2_device::dma_linear(u8 mpe, bool other_bus, const u32 *cmd)
{
	address_space &bus = space(other_bus ? AS_OTHER_BUS : AS_MAIN_BUS);
	u32 const flags = cmd[0];
	u32 const longs = BIT(flags, 16, 8);
	u32 const base = cmd[1] & ~3U;
	bool const read = flags & DMA_READ;
	bool const direct = flags & DMA_DIRECT;
	bool const dup = direct || (flags & DMA_DUP);

	if (BIT(flags, 0, 5))
	{
		LOGDMA("MPE %d: linear DMA mode %02x not emulated\n", mpe, BIT(flags, 0, 5));
		return;
	}
	if (direct)
	{
		for (u32 i = 0; i < longs; i++)
			if (dma_fits(base + i * 4))
				bus.write_dword(base + i * 4, cmd[2]);
		return;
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
}
