// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: instruction decoding

    An instruction is a run of packets, each telling one unit what to do
    this tick.  A packet is a 16-bit word, a 32-bit word (1001 in the top
    bits, 101 at the top of its second half), or either of those after a
    32-bit prefix (10001 in the top bits) carrying the upper 27 bits of an
    immediate.  Every packet but a 16-bit ALU one has a stop bit that ends
    the instruction: bit 15 of a 16-bit word, bit 12 of the second half of a
    32-bit one, bit 8 of nop and breakpoint.  A 16-bit ALU packet always
    ends it.

    Field names: in a 32-bit packet, a is bits 25-21, b bits 20-16, c bits
    4-0 of the second half; in a 16-bit packet, a is bits 9-5 and b bits
    4-0.
*/

#include "emu.h"
#include "nuon.h"

namespace {

constexpr u32 DTROM_BASE = 0x20000000;
constexpr u32 DTRAM_BASE = 0x20100000;
constexpr u32 IROM_BASE  = 0x20200000;
constexpr u32 IRAM_BASE  = 0x20300000;
constexpr u32 CTL_BASE   = 0x20500000;

// absolute loads and stores: two bits pick the base
constexpr u32 abs_base(u32 sel)
{
	return sel == 0 ? DTROM_BASE : sel == 1 ? DTRAM_BASE : CTL_BASE;
}

} // anonymous namespace

// the instruction at pc.  Code is decoded once and kept until the memory it
// came from is written.  Code outside the instruction ROM and RAM is in the
// RAM by way of the instruction cache; it is kept by where it starts in the
// RAM, when the lines it spans follow one another there, so that finding
// those lines again is all a later fetch needs.  An instruction that is not
// kept is decoded into scratch.
const nuon_mpe_device::instruction &nuon_mpe_device::fetch_instruction(offs_t pc, instruction &scratch)
{
	u32 local = pc;
	u32 line_end = ~0U, block = 0;
	if (pc < IROM_BASE || pc >= IRAM_BASE + 0x100000)
	{
		cache_shape c;
		if (!cache_shape_of(m_config[3], c))
		{
			decode(pc, scratch);
			return scratch;
		}
		local = icache_locate(pc);
		block = c.block;
		line_end = (local & ~(block - 1)) + block;
	}

	u32 const slot = decoded_slot(local);
	if (slot == ~0U)
	{
		decode(pc, scratch);
		return scratch;
	}
	// finding the later lines can fill one, which forgets the instruction
	instruction &insn = m_decoded[slot];
	if (insn.length && icache_follows(pc, local, insn.length, line_end, block) && insn.length)
		return insn;
	decode(pc, scratch);
	if (icache_follows(pc, local, scratch.length, line_end, block))
	{
		insn = scratch;
		return insn;
	}
	return scratch;
}

// whether every cache line after the first that the length bytes from pc
// reach sits right after it in instruction RAM, finding each (and filling
// it) as fetching does
bool nuon_mpe_device::icache_follows(u32 pc, u32 local, u32 length, u32 line_end, u32 block)
{
	for (u32 next = line_end; next < local + length; next += block)
		if (icache_locate(pc + (next - local)) != next)
			return false;
	return true;
}

// where the instruction decoded from a local address is kept, or ~0 when it
// is not (outside the instruction ROM and RAM, or in the ROM's mirrors)
u32 nuon_mpe_device::decoded_slot(u32 addr) const
{
	if (addr >= IRAM_BASE && addr < IRAM_BASE + m_iram_size)
		return (m_irom_size + addr - IRAM_BASE) >> 1;
	if (addr >= IROM_BASE && addr < IROM_BASE + m_irom_size)
		return (addr - IROM_BASE) >> 1;
	return ~0U;
}

// a long of instruction RAM was written: forget every instruction that can
// include it
void nuon_mpe_device::decoded_invalidate(u32 addr)
{
	u32 const offs = (addr & ~3U) - IRAM_BASE;
	u32 const first = offs >= MAX_INSN_BYTES - 2 ? offs - (MAX_INSN_BYTES - 2) : 0;
	u32 const last = std::min(offs + 2, m_iram_size - 2);
	for (u32 a = first; a <= last; a += 2)
		m_decoded[(m_irom_size + a) >> 1].length = 0;
}

u16 nuon_mpe_device::fetch16(offs_t pc)
{
	// code outside the instruction ROM and RAM comes through the
	// instruction cache, on an MPE that has one
	if ((pc < 0x20200000 || pc >= 0x20400000) && icache_present())
		return m_program.read_word(icache_locate(pc));
	return m_program.read_word(pc);
}

u32 nuon_mpe_device::decode(offs_t pc, instruction &insn)
{
	insn = instruction();
	offs_t p = pc;
	bool more = true;
	for (int packets = 0; more && packets < 8; packets++)
	{
		u16 const w = fetch16(p);
		bool prefixed = false;
		u32 prefix = 0;
		u16 w1 = w;
		if ((w & 0xf800) == 0x8800)
		{
			prefixed = true;
			prefix = (u32(w & 0x07ff) << 16) | fetch16(p + 2);
			p += 4;
			w1 = fetch16(p);
		}

		if ((w1 & 0xf000) == 0x9000)
		{
			u16 const w2 = fetch16(p + 2);
			if ((w2 & 0xe000) != 0xa000)
				insn.unknown = true;
			decode_packet32(w1, w2, prefixed, prefix, insn);
			more = !BIT(w2, 12);
			p += 4;
		}
		else if ((w1 & 0xc000) == 0x0000)
		{
			decode_packet16(w1, prefixed, prefix, insn);
			more = false;
			p += 2;
		}
		else if (w1 & 0x4000)
		{
			decode_packet16(w1, prefixed, prefix, insn);
			more = !BIT(w1, 15);
			p += 2;
		}
		else if ((w1 & 0xfc00) == 0x8000 && !prefixed)
		{
			// pad/nop, and breakpoint
			if (BIT(w1, 9))
				insn.breakpoint = true;
			more = !BIT(w1, 8);
			p += 2;
		}
		else
		{
			insn.unknown = true;
			more = false;
			p += 2;
		}
	}
	insn.length = p - pc;
	return insn.length;
}

void nuon_mpe_device::decode_packet16(u16 w, bool prefixed, u32 prefix, instruction &insn)
{
	u8 const a = BIT(w, 5, 5);
	u8 const b = BIT(w, 0, 5);

	if ((w & 0xc000) == 0x0000)
	{
		// ALU: 00 oooo aaaaa bbbbb
		unit_op &op = insn.alu;
		u8 const code = BIT(w, 10, 4);
		op.a = a;
		op.b = b;
		op.c = b;
		if (prefixed && code != 1 && code != 5 && code != 6 && code != 8)
		{
			insn.unknown = true;
			return;
		}
		switch (code)
		{
		case 0x0: op.kind = ALU_ADD; break;
		case 0x1: op.kind = ALU_ADD; op.mode = ALUF_A_IMM; op.imm = prefixed ? (prefix << 5) | a : a; break;
		case 0x2: op.kind = ALU_COPY; break;
		case 0x3:
			switch (w & 3)
			{
			case 0: op.kind = ALU_ADD_SV; op.b = op.c = b & 0x1c; break;
			case 1: op.kind = ALU_SUB_SV; op.b = op.c = b & 0x1c; break;
			case 2: op.kind = ALU_NEG; op.c = a; break;
			case 3: op.kind = ALU_ABS; op.c = a; break;
			}
			break;
		case 0x4: op.kind = ALU_SUB; break;
		case 0x5: op.kind = ALU_SUB; op.mode = ALUF_A_IMM; op.imm = prefixed ? (prefix << 5) | a : a; break;
		case 0x6: op.kind = ALU_EOR; op.mode = ALUF_A_IMM; op.imm = prefixed ? (prefix << 5) | a : util::sext(a, 5); break;
		case 0x7: op.kind = ALU_CMP; op.mode = ALUF_NO_DEST; break;
		case 0x8: op.kind = ALU_CMP; op.mode = ALUF_A_IMM | ALUF_NO_DEST; op.imm = prefixed ? (prefix << 5) | a : a; break;
		case 0x9: op.kind = ALU_AND; break;
		case 0xa: op.kind = ALU_OR; break;
		case 0xb: op.kind = ALU_EOR; break;
		// shifts and btst keep the register in a and the count in b
		case 0xc: op.kind = ALU_ASL; op.a = a; op.c = a; op.imm2 = (32 - b) & 31; break;
		case 0xd: op.kind = ALU_ASR; op.a = a; op.c = a; op.imm2 = b; break;
		case 0xe: op.kind = ALU_LSR; op.a = a; op.c = a; op.imm2 = b; break;
		case 0xf: op.kind = ALU_BTST; op.a = a; op.mode = ALUF_NO_DEST; op.imm2 = b; break;
		}
		return;
	}

	u8 const code = BIT(w, 10, 5);
	if (prefixed && code != 0x17 && code != 0x1a && code != 0x1d && code != 0x1e)
	{
		insn.unknown = true;
		return;
	}
	switch (code)
	{
	case 0x10: // mul Si,Sk,>>acshift,Sk
	case 0x11: // mul_sv Vi,Vk,>>svshift,Vk
		insn.mul.kind = code == 0x10 ? MUL_MUL : MUL_MUL_SV;
		insn.mul.a = a;
		insn.mul.b = b;
		insn.mul.c = a;
		if (code == 0x11)
		{
			insn.mul.a &= 0x1c;
			insn.mul.b &= 0x1c;
			insn.mul.c &= 0x1c;
			insn.mul.d = 3;
		}
		break;

	case 0x12: insn.mem.kind = MEM_LD_S; insn.mem.mode = ADDR_REG; insn.mem.a = a; insn.mem.b = b; break;
	case 0x13: insn.mem.kind = MEM_ST_S; insn.mem.mode = ADDR_REG; insn.mem.a = a; insn.mem.b = b; break;
	case 0x14: insn.mem.kind = MEM_LD_S; insn.mem.mode = ADDR_ABS; insn.mem.imm = CTL_BASE + (a << 4); insn.mem.b = b; break;
	case 0x15: insn.mem.kind = MEM_ST_S; insn.mem.mode = ADDR_ABS; insn.mem.imm = CTL_BASE + (a << 4); insn.mem.b = b; break;
	case 0x16: insn.mem.kind = MEM_MV_S; insn.mem.a = b; insn.mem.b = a; break;
	case 0x17:
		insn.mem.kind = MEM_MV_S;
		insn.mem.mode = MEM_IMM;
		insn.mem.imm = prefixed ? (prefix << 5) | b : util::sext(b, 5);
		insn.mem.b = a;
		break;
	case 0x18:
		// mv_v, push and pop, by bits 6-5
		switch (BIT(w, 5, 2))
		{
		case 0: insn.mem.kind = MEM_MV_V; insn.mem.a = b & 0x1c; insn.mem.b = BIT(w, 7, 3) << 2; break;
		case 1: insn.mem.kind = MEM_PUSH; insn.mem.mode = BIT(w, 8, 2); insn.mem.b = b; break;
		case 2: insn.mem.kind = MEM_POP; insn.mem.mode = BIT(w, 8, 2); insn.mem.b = b; break;
		default: insn.unknown = true; break;
		}
		break;

	case 0x1a: // bra cc,target: eight conditions, or any with a prefix
		insn.ecu.kind = ECU_BRA;
		if (prefixed)
		{
			insn.ecu.a = (BIT(w, 7, 3) << 2) | BIT(prefix, 0, 2);
			insn.ecu.mode = BIT(prefix, 2) ? ECU_NOP_FORM : 0;
			insn.ecu.imm = util::sext((BIT(prefix, 3, 24) << 7) | BIT(w, 0, 7), 31) * 2;
		}
		else
		{
			insn.ecu.a = BIT(w, 7, 3) << 2;
			insn.ecu.imm = util::sext(BIT(w, 0, 7), 7) * 2;
		}
		break;
	case 0x1b: // bra target
		insn.ecu.kind = ECU_BRA;
		insn.ecu.a = 0x11; // t
		insn.ecu.imm = util::sext(BIT(w, 0, 10), 10) * 2;
		break;
	case 0x1c:
		if ((w & 0x3ff) == 0x001)
			insn.ecu.kind = ECU_HALT;
		else if (BIT(w, 4) && BIT(w, 1, 3) < 3)
		{
			static const u16 kinds[3] = { ECU_RTS, ECU_RTI1, ECU_RTI2 };
			insn.ecu.kind = kinds[BIT(w, 1, 3)];
			insn.ecu.a = a;
			insn.ecu.mode = BIT(w, 0) ? ECU_NOP_FORM : 0;
		}
		else
			insn.unknown = true;
		break;

	case 0x1d: // addr Si,RI or addr #n,RI
	case 0x1e: // mvr Sj,RI; modulo RI; range RI; dec only
		insn.dec_rc0 = BIT(w, 1);
		insn.dec_rc1 = BIT(w, 0);
		insn.rcu.d = BIT(w, 3, 2);
		if (code == 0x1d || !BIT(w, 2) || prefixed)
		{
			insn.rcu.kind = code == 0x1d ? RCU_ADDR : RCU_MVR;
			insn.rcu.a = a;
			if (prefixed)
			{
				insn.rcu.mode = OPND_IMM;
				insn.rcu.imm = (BIT(prefix, 16, 11) << 21) | (a << 16) | BIT(prefix, 0, 16);
			}
			else if (BIT(w, 2))
			{
				insn.rcu.mode = OPND_IMM;
				insn.rcu.imm = util::sext(a, 5) << 16;
			}
		}
		else
		{
			switch (BIT(w, 8, 2))
			{
			case 0: insn.rcu.kind = RCU_MODULO; break;
			case 1: break; // dec only
			case 2: insn.rcu.kind = RCU_RANGE; break;
			default: insn.unknown = true; break;
			}
		}
		break;

	default:
		insn.unknown = true;
		break;
	}
}

void nuon_mpe_device::decode_packet32(u16 w1, u16 w2, bool prefixed, u32 prefix, instruction &insn)
{
	u8 const a = BIT(w1, 5, 5);
	u8 const b = BIT(w1, 0, 5);
	u8 const c = BIT(w2, 0, 5);
	u8 const code = BIT(w2, 8, 4);
	u8 const form = BIT(w2, 5, 3);

	switch (BIT(w1, 10, 2))
	{
	case 0: // ECU: 1001 00 ccccc bbbbb 101 T n sss xxxxxxxx
	{
		unit_op &op = insn.ecu;
		op.a = a;
		op.mode = BIT(w2, 11) ? ECU_NOP_FORM : 0;
		// bits 10-9 pick the operation; bit 8 is the top bit of a target
		u32 const target = (BIT(w2, 8) << 13) | (BIT(w2, 0, 8) << 5) | b;
		switch (BIT(w2, 9, 2))
		{
		case 0:
			op.kind = ECU_BRA;
			op.imm = util::sext(target, 14) * 2;
			break;
		case 1:
		case 2:
			op.kind = BIT(w2, 9, 2) == 1 ? ECU_JMP : ECU_JSR;
			if (prefixed)
				op.imm = ((BIT(prefix, 9, 18) << 13) | (BIT(w2, 0, 8) << 5) | b) << 1;
			else
				op.imm = (BIT(target, 13) ? IRAM_BASE : IROM_BASE) + (BIT(target, 0, 13) << 1);
			break;
		case 3:
			op.kind = BIT(w2, 8) ? ECU_JSR : ECU_JMP;
			op.mode |= ECU_REG;
			op.b = b;
			break;
		}
		if (prefixed && op.kind != ECU_JMP && op.kind != ECU_JSR)
			insn.unknown = true;
		break;
	}

	case 1: // MEM: 1001 01 aaaaa bbbbb 101 T oooo xxxxxxxx
	{
		unit_op &op = insn.mem;
		u32 const index = (BIT(w2, 0, 6) << 5) | a;
		u32 const base = abs_base(BIT(w2, 6, 2));
		if (prefixed && code < 0xe)
		{
			insn.unknown = true;
			break;
		}
		switch (code)
		{
		case 0x0: case 0x1: case 0x2: // ld_b, ld_w, ld_s absolute
			op.kind = code == 0 ? MEM_LD_B : code == 1 ? MEM_LD_W : MEM_LD_S;
			op.imm = base + (index << code);
			op.b = b;
			break;
		case 0x3: case 0xb: // vector loads and stores, absolute
		{
			static const u16 loads[4] = { MEM_LD_SV, MEM_LD_V, MEM_LD_P, MEM_LD_PZ };
			static const u16 stores[4] = { MEM_ST_SV, MEM_ST_V, MEM_ST_P, MEM_ST_PZ };
			static const u8 shifts[4] = { 3, 4, 1, 1 };
			op.kind = code == 3 ? loads[b & 3] : stores[b & 3];
			op.imm = base + (index << shifts[b & 3]);
			op.b = b & 0x1c;
			break;
		}
		case 0x4: case 0xc: // indirect and bilinear loads and stores
		{
			static const u16 loads[7] = { MEM_LD_B, MEM_LD_W, MEM_LD_S, MEM_LD_SV, MEM_LD_V, MEM_LD_P, MEM_LD_PZ };
			static const u16 stores[7] = { 0, 0, MEM_ST_S, MEM_ST_SV, MEM_ST_V, MEM_ST_P, MEM_ST_PZ };
			static const u8 modes[4] = { ADDR_REG, 0xff, ADDR_UV, ADDR_XY };
			u8 const type = BIT(w2, 2, 6);
			if (type >= 7 || modes[w2 & 3] == 0xff || (code == 0xc && !stores[type]))
			{
				insn.unknown = true;
				break;
			}
			op.kind = code == 4 ? loads[type] : stores[type];
			op.mode = modes[w2 & 3];
			op.a = a;
			op.b = type >= 3 ? (b & 0x1c) : b;
			break;
		}
		case 0x5: // mirror Sj,Sk
			op.kind = MEM_MIRROR;
			op.a = b;
			op.b = a;
			break;
		case 0x6: // mv_s #n,Sk (12 bits)
			op.kind = MEM_MV_S;
			op.mode = MEM_IMM;
			op.imm = util::sext((BIT(w2, 0, 7) << 5) | b, 12);
			op.b = a;
			break;
		case 0xa: // st_s Sj,absolute
			op.kind = MEM_ST_S;
			op.imm = base + (index << 2);
			op.b = b;
			break;
		case 0xe: case 0xf: // st_s #n,control register; with a prefix, any absolute address
			op.kind = MEM_ST_S;
			op.mode = ADDR_ABS | MEM_IMM;
			if (prefixed)
			{
				u32 const addr = (BIT(prefix, 2, 3) << 11) | (BIT(w2, 5, 4) << 7) | (a << 2) | BIT(prefix, 0, 2);
				op.imm = abs_base(BIT(addr, 12, 2)) + (BIT(addr, 0, 12) << 2);
				op.imm2 = (BIT(prefix, 5, 22) << 10) | (c << 5) | b;
			}
			else
			{
				op.imm = CTL_BASE + (((BIT(w2, 8) << 8) | (BIT(w2, 5, 3) << 5) | a) << 4);
				op.imm2 = (c << 5) | b;
			}
			break;
		default:
			insn.unknown = true;
			break;
		}
		break;
	}

	case 2: // ALU: 1001 10 aaaaa bbbbb 101 T oooo mmm ccccc
	{
		unit_op &op = insn.alu;
		op.a = a;
		op.b = b;
		op.c = c;
		u32 const imm_a = prefixed ? (prefix << 5) | a : a;
		u32 const imm_b = prefixed ? (prefix << 5) | b : b;
		u32 const imm_c = prefixed ? (prefix << 5) | c : c;
		bool const prefix_ok = (form == 1 && code != 0x7 && code != 0x8) || (form == 4 && (code == 0x1 || code == 0xd || code == 0x2 || code == 0xe))
				|| ((form == 2 || form == 3) && (code >= 0x3 && code <= 0x6));
		if (prefixed && !prefix_ok)
		{
			insn.unknown = true;
			break;
		}

		switch (code)
		{
		case 0x0: case 0x1: case 0xc: case 0xd: // add, sub, addwc, subwc
		case 0x2: case 0xe:                     // cmp, cmpwc
		{
			static const u16 kinds[16] = { ALU_ADD, ALU_SUB, ALU_CMP, 0, 0, 0, 0, 0, 0, 0, 0, 0, ALU_ADDWC, ALU_SUBWC, ALU_CMPWC, 0 };
			bool const compare = code == 0x2 || code == 0xe;
			op.kind = kinds[code];
			switch (form)
			{
			case 0: // Si,Sj,Sk
				if (code == 0x2)
					insn.unknown = true;
				break;
			case 1: // #n,Sj,Sk
				if (code == 0x2)
					insn.unknown = true;
				op.mode = ALUF_A_IMM;
				op.imm = imm_a;
				break;
			case 2: // #nn,Sk
				op.mode = ALUF_A_IMM;
				op.imm = (c << 5) | a;
				op.c = b;
				break;
			case 3: // #n,>>#m,Sk
				op.mode = ALUF_A_IMM | ALUF_SH_IMM;
				op.imm = a;
				op.imm2 = util::sext(c, 5);
				op.c = b;
				break;
			case 4: // Si,#n,Sk: the immediate is B
				if (code == 0x0 || code == 0xc)
					insn.unknown = true;
				op.mode = ALUF_B_IMM;
				op.imm = imm_b;
				break;
			case 5: // Si,>>#m,Sk
				op.mode = ALUF_SH_IMM;
				op.imm2 = util::sext(c, 5);
				op.c = b;
				break;
			case 6: case 7: // add_sv/sub_sv, add_p/sub_p Vi,Vj,Vk
				if (code > 0x1)
				{
					insn.unknown = true;
					break;
				}
				op.kind = form == 6 ? (code == 0 ? ALU_ADD_SV : ALU_SUB_SV) : (code == 0 ? ALU_ADD_P : ALU_SUB_P);
				op.a &= 0x1c;
				op.b &= 0x1c;
				op.c &= 0x1c;
				break;
			}
			if (compare)
				op.mode |= ALUF_NO_DEST;
			break;
		}

		case 0x3: case 0x4: case 0x5: case 0x6: // and, ftst, or, eor
		{
			static const u16 kinds[4] = { ALU_AND, ALU_FTST, ALU_OR, ALU_EOR };
			op.kind = kinds[code - 3];
			switch (form)
			{
			case 0: break;                                                                      // Si,Sj,Sk
			case 1: op.mode = ALUF_A_IMM; op.imm = prefixed ? imm_a : util::sext(a, 5); break;   // #n,Sj,Sk
			case 2: op.mode = ALUF_A_IMM | ALUF_SH_IMM | ALUF_ROT; op.imm = prefixed ? imm_a : util::sext(a, 5); op.imm2 = util::sext(c, 5); op.c = b; break; // #n,<>#m,Sk
			case 3: op.mode = ALUF_A_IMM | ALUF_SH_REG; op.imm = prefixed ? imm_c : util::sext(c, 5); op.d = b; op.b = a; op.c = a; break; // #n,>>Sj,Sk
			case 4: op.mode = ALUF_SH_IMM; op.imm2 = util::sext(c, 5); op.c = b; break;          // Si,>>#m,Sk
			case 5: op.mode = ALUF_SH_REG; op.d = b; op.b = c; break;                             // Si,>>Sj,Sk
			case 6: op.mode = ALUF_SH_REG | ALUF_ROT; op.d = b; op.b = c; break;                   // Si,<>Sj,Sk
			default: insn.unknown = true; break;
			}
			if (code == 0x4)
				op.mode |= ALUF_NO_DEST;
			break;
		}

		case 0x7: // shifts and rotates: the source is a
			switch (form)
			{
			case 0: op.kind = ALU_AS; op.d = b; break;                                   // as >>Sj,Si,Sk
			case 1: op.kind = ALU_ASL; op.imm2 = (32 - c) & 31; op.c = b; break;        // asl #n,Si,Sk
			case 2: op.kind = ALU_ASR; op.imm2 = c; op.c = b; break;                    // asr #n,Si,Sk
			case 3: op.kind = ALU_LS; op.d = b; break;                                   // ls >>Sj,Si,Sk
			case 4: op.kind = ALU_LSR; op.imm2 = c; op.c = b; break;                    // lsr #n,Si,Sk
			case 5: op.kind = ALU_ROT; op.mode = ALUF_SH_REG; op.d = b; break;            // rot <>Sj,Si,Sk
			case 6: op.kind = ALU_ROT; op.mode = ALUF_SH_IMM; op.imm2 = c; op.c = b; break; // rot #n,Si,Sk
			default: insn.unknown = true; break;
			}
			break;

		case 0x8:
			switch (form)
			{
			case 0: op.kind = ALU_BITS; op.mode = ALUF_SH_REG; op.imm = c; op.d = b; op.c = a; break;    // bits #n,>>Sj,Sk
			case 1: op.kind = ALU_BITS; op.mode = ALUF_SH_IMM; op.imm = c; op.imm2 = b; op.c = a; break; // bits #n,>>#m,Sk
			case 2: op.kind = ALU_BUTT; op.c &= 0x1e; break;                                            // butt Si,Sj,Sk
			case 3: op.kind = ALU_SAT; op.imm = c + 1; op.c = b; break;                                 // sat #n,Si,Sk
			default: insn.unknown = true; break;
			}
			break;

		case 0x9:
			if (form == 4 && c == 0)
			{
				op.kind = ALU_MSB; // msb Sj,Sk
				op.a = b;
				op.c = a;
			}
			else
				insn.unknown = true;
			break;

		default:
			insn.unknown = true;
			break;
		}
		break;
	}

	case 3: // MUL: 1001 11 aaaaa bbbbb 101 T oooo f xxxxxxx
	{
		unit_op &op = insn.mul;
		bool const flag = BIT(w2, 7);
		op.a = a;
		op.b = b;
		op.c = c;
		if (prefixed)
		{
			insn.unknown = true;
			break;
		}
		switch (code)
		{
		case 0x0:
			op.kind = MUL_MUL;
			if (flag) // mul Sj,Sk,>>#m,Sk
			{
				op.mode = OPND_SH_IMM;
				op.imm2 = util::sext(BIT(w2, 0, 7), 7);
				op.c = a;
			}
			break; // mul Sj,Si,>>acshift,Sk
		case 0x1:
			op.kind = MUL_MUL;
			if (flag) // mul #n,Si,>>acshift,Sk
				op.mode = OPND_IMM;
			else      // mul Sj,Sk,>>Sq,Sk
			{
				op.mode = OPND_SH_REG;
				op.d = c;
				op.c = a;
			}
			break;
		case 0x2:
			op.kind = MUL_MUL;
			op.c = a;
			if (flag) // mul #n,Sk,>>Sq,Sk
			{
				op.mode = OPND_IMM | OPND_SH_REG;
				op.d = c;
			}
			else      // mul #n,Sk,>>#m,Sk
			{
				op.mode = OPND_IMM | OPND_SH_IMM;
				op.imm2 = util::sext(BIT(w2, 0, 7), 7);
			}
			break;
		case 0x4: case 0x5: case 0x6: case 0x7:   // mul_sv
		case 0x8: case 0x9: case 0xa: case 0xb:   // mul_p
		case 0xc: case 0xd:                       // dotp
			// a is the vector multiplied; b and d the multiplier: d is 0 for
			// scalar register b, 1 for ru, 2 for rv, 3 for vector b
			op.kind = code < 0x8 ? MUL_MUL_SV : code < 0xc ? MUL_MUL_P : MUL_DOTP;
			op.d = code >= 0xc ? (code == 0xc ? 0 : 3) : (code & 3);
			if (op.d == 0)
			{
				op.a = b & 0x1c;
				op.b = a;
			}
			else
			{
				op.a = a & 0x1c;
				op.b = b & 0x1c;
			}
			if (flag)
			{
				op.mode = OPND_SH_IMM;
				op.imm2 = BIT(w2, 5, 2);
			}
			if (code < 0xc)
				op.c &= 0x1c;
			break;
		case 0xe: op.kind = flag ? MUL_ADDM : MUL_BUTTM; break;
		case 0xf:
			if (flag)
				insn.unknown = true;
			else
				op.kind = MUL_SUBM;
			break;
		default:
			insn.unknown = true;
			break;
		}
		break;
	}
	}
}
