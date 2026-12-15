// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the memory unit (loads, stores and register moves)

    Loads land a tick late; moves at the end of the tick.  Both go through
    the MEM write port.  A load from a part of local memory with nothing
    fitted raises excepsrc bit 7, as on an N501: the instruction ROM, the
    data ROM past its end, the tag RAMs past theirs, and the data and
    instruction RAMs past their size.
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
	if (addr < 0x20000000 || addr >= 0x20800000)
	{
		// outside local memory: MPEs 0 and 3 reach it through the data cache
		logerror("load from %08x needs the data cache, which is not emulated\n", addr);
		return 0;
	}
	if (!load_fits(addr))
	{
		// raised when the result would land, a tick later
		m_writes.push_back(pending_write{ 0, PORT_RCU, 1, m_serial, 0, 0, EXCEP_DBUS_ADDRESS });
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
	if (addr < 0x20000000 || addr >= 0x20800000)
	{
		logerror("store to %08x needs the data cache, which is not emulated\n", addr);
		return;
	}
	switch (bytes)
	{
	case 1: m_program.write_byte(addr, data); break;
	case 2: m_program.write_word(addr & ~1U, data); break;
	default: m_program.write_dword(addr & ~3U, data); break;
	}
}

namespace {

// an 8-bit field in bits 29-22 of an element; chroma can be offset by 128
// and is then signed
u32 pixel_field(u32 value, bool chroma, bool chnorm)
{
	if (chroma && chnorm)
		return u32(s32(value) - 128) << 22;
	return value << 22;
}

// an element back to an 8-bit field, saturated to 0..255; with chnorm,
// chroma is taken as -128..127 and offset by 128.  Without it an N501
// saturates chroma as it does luma, not to -128..127.
u32 field_from(u32 element, bool chroma, bool chnorm)
{
	s32 const v = s32(element) >> 22;
	return std::clamp(v + (chroma && chnorm ? 128 : 0), 0, 255);
}

} // anonymous namespace

// Pixels go to and from the first three elements of a vector register,
// each field in bits 29-22 (a 2.14 value).  ld_pz and st_pz also move the
// fourth element: the control byte of a type 4 pixel, the Z of types 5 and
// 6.  Types 1 and 3 are indexes into a colour lookup table, loaded as an
// address in it.  On an N501 the spare byte of a type 6 pixel travels in
// bits 7-0 of the third element, both ways.
void nuon_mpe_device::load_pixel(u32 addr, bool low_nibble, u8 type, bool chnorm, bool z, u8 v)
{
	u32 e[4] = { 0, 0, 0, m_r[v + 3] };
	switch (type)
	{
	case 1:
	case 3:
	{
		u32 const clut = m_ctl[CTL_CLUTBASE];
		if (type == 1)
		{
			u32 const byte = load(addr, 1);
			e[0] = (clut & ~0x3fU) | ((low_nibble ? byte & 15 : byte >> 4) << 2);
		}
		else
			e[0] = (clut & ~0x3ffU) | (load(addr, 1) << 2);
		break;
	}
	case 2:
	case 5:
	{
		u32 const word = load(type == 2 ? addr : addr & ~3U, type == 2 ? 2 : 4);
		u16 const p = type == 2 ? u16(word) : u16(word >> 16);
		e[0] = BIT(p, 10, 6) << 24;
		e[1] = pixel_field(BIT(p, 5, 5) << 3, true, chnorm);
		e[2] = pixel_field(BIT(p, 0, 5) << 3, true, chnorm);
		if (type == 5 && z)
			e[3] = word << 16;
		break;
	}
	case 4:
	case 6:
	{
		u32 const p = load(addr & (type == 4 ? ~3U : ~7U), 4);
		e[0] = pixel_field(BIT(p, 24, 8), false, chnorm);
		e[1] = pixel_field(BIT(p, 16, 8), true, chnorm);
		e[2] = pixel_field(BIT(p, 8, 8), true, chnorm);
		if (type == 4 && z)
			e[3] = BIT(p, 0, 8) << 24;
		if (type == 6)
		{
			e[2] |= BIT(p, 0, 8);
			if (z)
				e[3] = load((addr & ~7U) + 4, 4);
		}
		break;
	}
	default:
		logerror("pixel load of type %d is not emulated\n", type);
		return;
	}
	// ld_p leaves the fourth element alone
	for (int i = 0; i < (z ? 4 : 3); i++)
		queue_write(v + i, e[i], PORT_MEM, 1);
}

void nuon_mpe_device::store_pixel(u32 addr, u8 type, bool chnorm, bool z, u8 v)
{
	u32 const y = field_from(m_r[v], false, chnorm);
	u32 const cr = field_from(m_r[v + 1], true, chnorm);
	u32 const cb = field_from(m_r[v + 2], true, chnorm);
	switch (type)
	{
	case 4:
		store(addr, (y << 24) | (cr << 16) | (cb << 8) | (z ? m_r[v + 3] >> 24 : 0), 4);
		break;
	case 5:
	{
		u32 const p = ((y >> 2) << 10) | ((cr >> 3) << 5) | (cb >> 3);
		store(addr, (p << 16) | (z ? m_r[v + 3] >> 16 : 0), 4);
		break;
	}
	case 6:
		store(addr & ~7U, (y << 24) | (cr << 16) | (cb << 8) | (m_r[v + 2] & 0xff), 4);
		if (z)
			store((addr & ~7U) + 4, m_r[v + 3], 4);
		break;
	default:
		logerror("pixel store of type %d is not emulated\n", type);
		break;
	}
}

// (xy) and (uv): base + (y * width + x) * element size, from the integer
// parts of the index registers.  The binary point sits mipmap bits above
// bit 16, and the width is divided by the same power of two; a tile value
// clears that many top bits of the register first; a rev bit reverses the
// integer bits.  A width of 0 leaves y out.
u32 nuon_mpe_device::bilinear_address(bool uv, u8 &type, bool &chnorm, bool &low_nibble)
{
	u32 const ctl = m_ctl[uv ? CTL_UVCTL : CTL_XYCTL];
	u32 const base = m_ctl[uv ? CTL_UVBASE : CTL_XYBASE] & ~3U;
	u32 rx = m_ctl[uv ? CTL_RU : CTL_RX];
	u32 ry = m_ctl[uv ? CTL_RV : CTL_RY];
	u32 const mipmap = std::min<u32>(BIT(ctl, 24, 3), 4);
	type = BIT(ctl, 20, 4);
	chnorm = BIT(ctl, 28);

	rx &= ~0U >> BIT(ctl, 16, 4);
	ry &= ~0U >> BIT(ctl, 12, 4);
	int const bits = 16 - mipmap;
	u32 x = rx >> (16 + mipmap);
	u32 y = ry >> (16 + mipmap);
	if (BIT(ctl, 30))
		x = bitswap<16>(x, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15) >> (16 - bits);
	if (BIT(ctl, 29))
		y = bitswap<16>(y, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15) >> (16 - bits);
	u32 const index = y * (BIT(ctl, 0, 11) >> mipmap) + x;

	// element sizes in nibbles, by type
	static const u8 nibbles[16] = { 0, 1, 4, 2, 8, 8, 16, 0, 2, 4, 8, 0, 16, 32, 0, 0 };
	u32 const offset = index * nibbles[type];
	low_nibble = offset & 1;
	return base + (offset >> 1);
}

void nuon_mpe_device::execute_mem(const unit_op &op)
{
	bool const transfer = op.kind >= MEM_LD_B && op.kind <= MEM_ST_PZ;
	u8 const mode = op.mode & 0x0f;
	u32 addr = op.imm;
	u32 const linpixctl = m_ctl[CTL_LINPIXCTL];
	u8 pixel_type = BIT(linpixctl, 20, 4);
	bool chnorm = BIT(linpixctl, 28);
	bool low_nibble = false;
	if (transfer && mode == ADDR_REG)
		addr = m_r[op.a];
	else if (transfer && (mode == ADDR_XY || mode == ADDR_UV))
		addr = bilinear_address(mode == ADDR_UV, pixel_type, chnorm, low_nibble);

	switch (op.kind)
	{
	case MEM_MV_S:
		queue_write(op.b, (op.mode & MEM_IMM) ? op.imm : m_r[op.a], PORT_MEM, 0);
		break;
	case MEM_MV_V:
		for (int i = 0; i < 4; i++)
			queue_write(op.b + i, m_r[op.a + i], PORT_MEM, 0);
		break;
	case MEM_MIRROR:
		queue_write(op.b, bitswap<32>(m_r[op.a], 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
				16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31), PORT_MEM, 0);
		break;

	case MEM_LD_B:
		queue_write(op.b, load(addr, 1) << 24, PORT_MEM, 1);
		break;
	case MEM_LD_W:
		queue_write(op.b, load(addr, 2) << 16, PORT_MEM, 1);
		break;
	case MEM_LD_S:
		queue_write(op.b, load(addr, 4), PORT_MEM, 1);
		break;
	case MEM_LD_SV:
		addr &= ~7U;
		for (int i = 0; i < 4; i++)
			queue_write(op.b + i, load(addr + i * 2, 2) << 16, PORT_MEM, 1);
		break;
	case MEM_LD_V:
		addr &= ~15U;
		for (int i = 0; i < 4; i++)
			queue_write(op.b + i, load(addr + i * 4, 4), PORT_MEM, 1);
		break;

	case MEM_ST_S:
		store(addr, (op.mode & MEM_IMM) ? u32(op.imm2) : m_r[op.b], 4);
		break;
	case MEM_ST_SV:
		addr &= ~7U;
		for (int i = 0; i < 4; i++)
			store(addr + i * 2, m_r[op.b + i] >> 16, 2);
		break;
	case MEM_ST_V:
		addr &= ~15U;
		for (int i = 0; i < 4; i++)
			store(addr + i * 4, m_r[op.b + i], 4);
		break;

	case MEM_PUSH:
	case MEM_POP:
	{
		// what goes in the four longs, by form: a vector; three elements and
		// rz; a scalar, cc, rzi1 or rzi2, and rz
		u16 regs[4];
		u8 const v = op.b & 0x1c;
		switch (op.mode)
		{
		case 0: regs[0] = v; regs[1] = v + 1; regs[2] = v + 2; regs[3] = v + 3; break;
		case 1: regs[0] = v; regs[1] = v + 1; regs[2] = v + 2; regs[3] = REG_CTL + CTL_RZ; break;
		default:
			regs[0] = op.b;
			regs[1] = REG_CTL + CTL_CC;
			regs[2] = REG_CTL + (op.mode == 2 ? CTL_RZI1 : CTL_RZI2);
			regs[3] = REG_CTL + CTL_RZ;
			break;
		}
		u32 const sp = m_ctl[CTL_SP];
		if (op.kind == MEM_PUSH)
		{
			for (int i = 0; i < 4; i++)
				store(sp - 16 + i * 4, regs[i] < REG_CTL ? m_r[regs[i]] : m_ctl[regs[i] - REG_CTL], 4);
			queue_write(REG_CTL + CTL_SP, sp - 16, PORT_RCU, 0);
		}
		else
		{
			for (int i = 0; i < 4; i++)
				queue_write(regs[i], load(sp + i * 4, 4), PORT_MEM, 1);
			queue_write(REG_CTL + CTL_SP, sp + 16, PORT_RCU, 0);
		}
		break;
	}

	case MEM_LD_P:
	case MEM_LD_PZ:
	case MEM_ST_P:
	case MEM_ST_PZ:
	{
		bool const z = op.kind == MEM_LD_PZ || op.kind == MEM_ST_PZ;
		if (op.kind == MEM_LD_P || op.kind == MEM_LD_PZ)
			load_pixel(addr, low_nibble, pixel_type, chnorm, z, op.b);
		else
			store_pixel(addr, pixel_type, chnorm, z, op.b);
		break;
	}

	default:
		unsupported(op);
		break;
	}
}
