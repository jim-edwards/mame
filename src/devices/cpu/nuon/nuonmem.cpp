// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the memory unit (loads, stores and moves)
*/

#include "emu.h"
#include "nuon.h"

bool nuon_mpe_device::load_fits(u32 addr) const
{
	auto const in = [addr] (u32 base, u32 size) { return addr >= base && addr - base < size; };
	return in(0x20000000, m_dtrom_size) || in(0x20100000, m_dtram_size) || in(0x20300000, m_iram_size)
			|| in(0x20400000, m_tag_size) || in(0x20480000, m_tag_size) || in(0x20500000, 0x1000);
}

u32 nuon_mpe_device::load(u32 addr, int bytes)
{
	if (!load_fits(addr))
	{
		raise_exception(EXCEP_DBUS_ADDRESS);
		return 0;
	}
	switch (bytes)
	{
	case 1: return m_program.read_byte(addr);
	case 2: return m_program.read_word(addr & ~1U);
	default: return m_program.read_dword(addr & ~3U);
	}
}

void nuon_mpe_device::store(u32 addr, u32 data, int bytes)
{
	switch (bytes)
	{
	case 1: m_program.write_byte(addr, data); break;
	case 2: m_program.write_word(addr & ~1U, data); break;
	default: m_program.write_dword(addr & ~3U, data); break;
	}
}

void nuon_mpe_device::execute_mem(const unit_op &op)
{
	switch (op.kind)
	{
	case MEM_MV_S:
		queue_write(op.b, (op.mode & MEM_IMM) ? op.imm : m_r[op.a], PORT_MEM, 0);
		break;
	case MEM_ST_S:
		if ((op.mode & 7) == ADDR_REG)
			store(m_r[op.a], m_r[op.b], 4);
		else
			unsupported(op);
		break;
	default:
		unsupported(op);
		break;
	}
}
