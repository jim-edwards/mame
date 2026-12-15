// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the arithmetic and logic unit

    Every operation works out B op A.  A is a register or an immediate,
    optionally shifted (arithmetically for the add and subtract family,
    logically for the bitwise operations, positive counts to the right) or
    rotated right.  Flags land in cc at the end of the tick, with the result.
*/

#include "emu.h"
#include "nuon.h"

#include <bit>

namespace {

// shift right by a signed count, arithmetic or logical; negative counts
// shift left, and anything past 31 shifts everything out
u32 shift(u32 value, s32 count, bool arithmetic)
{
	if (count >= 0)
	{
		if (count > 31)
			return arithmetic ? u32(s32(value) >> 31) : 0;
		return arithmetic ? u32(s32(value) >> count) : value >> count;
	}
	return count < -31 ? 0 : value << -count;
}

u32 sv_element(u32 a, u32 b, bool subtract)
{
	u16 const r = subtract ? u16((b >> 16) - (a >> 16)) : u16((b >> 16) + (a >> 16));
	return u32(r) << 16;
}

} // anonymous namespace

void nuon_mpe_device::execute_alu(const unit_op &op)
{
	u32 const cc = m_ctl[CTL_CC];
	bool const carry_in = cc & CC_C;

	// the A operand, with its shift or rotation
	auto const operand_a = [this, &op] (bool arithmetic)
	{
		u32 const a = (op.mode & ALUF_A_IMM) ? op.imm : m_r[op.a];
		s32 count;
		if (op.mode & ALUF_SH_IMM)
			count = op.imm2;
		else if (op.mode & ALUF_SH_REG)
			count = util::sext(m_r[op.d] & 0x3f, 6);
		else
			return a;
		if (op.mode & ALUF_ROT)
			return std::rotr<u32>(a, count & 31);
		return shift(a, count, arithmetic);
	};
	u32 const b = (op.mode & ALUF_B_IMM) ? op.imm : m_r[op.b];

	u32 result = 0;
	u32 flags = 0;         // new values of the flags in mask
	u32 mask = CC_Z | CC_N | CC_C | CC_V;
	bool const write = !(op.mode & ALUF_NO_DEST);

	auto const zn = [] (u32 r) { return (r ? 0 : CC_Z) | (BIT(r, 31) ? CC_N : 0); };
	auto const add = [&] (u32 x, u32 y, bool cin)
	{
		u64 const sum = u64(y) + x + (cin ? 1 : 0);
		result = u32(sum);
		flags = zn(result) | (BIT(sum, 32) ? CC_C : 0) | (BIT(~(x ^ y) & (x ^ result), 31) ? CC_V : 0);
	};
	auto const sub = [&] (u32 x, u32 y, bool cin)
	{
		u64 const diff = u64(y) - x - (cin ? 1 : 0);
		result = u32(diff);
		flags = zn(result) | (BIT(diff, 32) ? CC_C : 0) | (BIT((x ^ y) & (y ^ result), 31) ? CC_V : 0);
	};
	auto const logical = [&] (u32 r)
	{
		result = r;
		flags = zn(r);
		mask = CC_Z | CC_N | CC_V;
	};

	switch (op.kind)
	{
	case ALU_ADD:
		add(operand_a(true), b, false);
		break;
	case ALU_ADDWC:
		add(operand_a(true), b, carry_in);
		// z only stays set through a multi-word zero
		if (!(cc & CC_Z))
			flags &= ~CC_Z;
		break;
	case ALU_SUB:
	case ALU_CMP:
		sub(operand_a(true), b, false);
		break;
	case ALU_SUBWC:
	case ALU_CMPWC:
		sub(operand_a(true), b, carry_in);
		if (!(cc & CC_Z))
			flags &= ~CC_Z;
		break;
	case ALU_AND:
	case ALU_FTST:
		logical(operand_a(false) & b);
		break;
	case ALU_OR:
		logical(operand_a(false) | b);
		break;
	case ALU_EOR:
		logical(operand_a(false) ^ b);
		break;
	case ALU_COPY:
		logical(m_r[op.a]);
		break;
	case ALU_NEG:
		sub(m_r[op.a], 0, false);
		break;
	case ALU_ABS:
	{
		u32 const a = m_r[op.a];
		result = BIT(a, 31) ? u32(-s32(a)) : a;
		flags = zn(result) | (BIT(a, 31) ? CC_C : 0) | (BIT(result, 31) ? CC_V : 0);
		break;
	}
	case ALU_ASL:
	case ALU_ASR:
	case ALU_LSR:
	case ALU_AS:
	case ALU_LS:
	{
		u32 const a = m_r[op.a];
		s32 count = op.imm2;
		if (op.kind == ALU_ASL)
			count = -count;
		else if (op.kind == ALU_AS || op.kind == ALU_LS)
			count = util::sext(m_r[op.d] & 0x3f, 6);
		bool const arithmetic = op.kind == ALU_ASL || op.kind == ALU_ASR || op.kind == ALU_AS;
		result = shift(a, count, arithmetic);
		flags = zn(result) | ((count >= 0 ? BIT(a, 0) : BIT(a, 31)) ? CC_C : 0);
		break;
	}
	case ALU_ROT:
	{
		s32 const count = (op.mode & ALUF_SH_REG) ? s32(m_r[op.d]) : op.imm2;
		logical(std::rotr<u32>(m_r[op.a], count & 31));
		break;
	}
	case ALU_BTST:
	{
		bool const set = BIT(m_r[op.a], op.imm2);
		flags = (set ? 0 : CC_Z) | (set && op.imm2 == 31 ? CC_N : 0);
		mask = CC_Z | CC_N | CC_V;
		break;
	}
	case ALU_BITS:
	{
		u32 const count = (op.mode & ALUF_SH_REG) ? (m_r[op.d] & 31) : u32(op.imm2);
		result = (m_r[op.c] >> count) & (op.imm == 31 ? ~0U : (2U << op.imm) - 1);
		flags = zn(result);
		mask = CC_Z | CC_N;
		break;
	}
	case ALU_BUTT:
	{
		u32 const si = m_r[op.a], sj = m_r[op.b];
		queue_write(op.c + 1, sj - si, PORT_ALU, 0);
		add(si, sj, false);
		break;
	}
	case ALU_SAT:
	{
		s32 const a = m_r[op.a];
		u32 const bits = op.imm;
		if (bits >= 32)
			result = a;
		else
		{
			s32 const hi = (1 << (bits - 1)) - 1, lo = -(1 << (bits - 1));
			result = a > hi ? hi : a < lo ? lo : a;
		}
		flags = zn(result);
		mask = CC_Z | CC_N;
		break;
	}
	case ALU_MSB:
	{
		u32 a = m_r[op.a];
		if (BIT(a, 31))
			a = ~a;
		result = a ? 32 - std::countl_zero(a) : 0;
		flags = result ? 0 : CC_Z;
		mask = CC_Z;
		break;
	}
	case ALU_ADD_SV:
	case ALU_SUB_SV:
	case ALU_ADD_P:
	case ALU_SUB_P:
	{
		bool const subtract = op.kind == ALU_SUB_SV || op.kind == ALU_SUB_P;
		int const elements = (op.kind == ALU_ADD_P || op.kind == ALU_SUB_P) ? 3 : 4;
		for (int i = 0; i < elements; i++)
			queue_write(op.c + i, sv_element(m_r[op.a + i], m_r[op.b + i], subtract), PORT_ALU, 0);
		return;
	}
	default:
		unsupported(op);
		return;
	}

	if (write)
		queue_write(op.c, result, PORT_ALU, 0);
	queue_write(REG_CTL + CTL_CC, flags, PORT_ALU, 0, mask);
}
