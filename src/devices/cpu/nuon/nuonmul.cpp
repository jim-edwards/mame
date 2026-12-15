// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the multiply unit

    mul multiplies two 32-bit values into 64 bits and takes 32 of them,
    shifted arithmetically right (or left, for negative counts); mv says
    whether significant bits were lost above them.  The small vector forms
    multiply the top 16 bits of each element into 32-bit products, shifted
    left by 16, 8, 0 or 2 (svshift codes 0-3).  These results and mv land a
    tick late.  addm, subm and buttm land at the end of the tick.  All of
    them share the MUL write port.
*/

#include "emu.h"
#include "nuon.h"

void nuon_mpe_device::execute_mul(const unit_op &op)
{
	switch (op.kind)
	{
	case MUL_MUL:
	{
		s64 const x = s32(m_r[op.a]);
		s64 const y = (op.mode & OPND_IMM) ? s64(op.b) : s64(s32(m_r[op.b]));
		s32 count;
		if (op.mode & OPND_SH_IMM)
			count = op.imm2;
		else if (op.mode & OPND_SH_REG)
			count = util::sext(m_r[op.d] & 0x7f, 7);
		else
			count = util::sext(m_ctl[CTL_ACSHIFT] & 0x7f, 7);
		s64 const product = x * y;
		s64 const shifted = count >= 0 ? product >> std::min(count, 63) : s64(u64(product) << -count);
		u32 const result = u32(shifted);
		bool const lost = shifted != s64(s32(result));
		queue_write(op.c, result, PORT_MUL, 1);
		queue_write(REG_CTL + CTL_CC, lost ? CC_MV : 0, PORT_RCU, 1, CC_MV);
		break;
	}

	case MUL_MUL_SV:
	case MUL_MUL_P:
	case MUL_DOTP:
	{
		static const int left[4] = { 16, 8, 0, 2 };
		int const shift = left[((op.mode & OPND_SH_IMM) ? op.imm2 : m_ctl[CTL_SVSHIFT]) & 3];
		int const elements = op.kind == MUL_MUL_P ? 3 : 4;

		// the multiplier: the top 16 bits of a scalar or of each element of
		// a vector, or the top 14 fraction bits of ru or rv as a 2.14 value
		auto const multiplier = [this, &op] (int i) -> s32
		{
			switch (op.d)
			{
			case 0: return s16(m_r[op.b] >> 16);
			case 3: return s16(m_r[op.b + i] >> 16);
			default:
			{
				u32 const index = m_ctl[op.d == 1 ? CTL_RU : CTL_RV];
				u32 const mipmap = std::min<u32>(BIT(m_ctl[CTL_UVCTL], 24, 3), 4);
				return BIT(index, 2 + mipmap, 14);
			}
			}
		};

		u32 sum = 0;
		for (int i = 0; i < elements; i++)
		{
			u32 const product = u32(s32(s16(m_r[op.a + i] >> 16)) * multiplier(i));
			if (op.kind == MUL_DOTP)
				sum += product;
			else
				queue_write(op.c + i, product << shift, PORT_MUL, 1);
		}
		if (op.kind == MUL_DOTP)
			queue_write(op.c, sum << shift, PORT_MUL, 1);
		break;
	}

	case MUL_ADDM:
		queue_write(op.c, m_r[op.a] + m_r[op.b], PORT_MUL, 0);
		break;
	case MUL_SUBM:
		queue_write(op.c, m_r[op.a] - m_r[op.b], PORT_MUL, 0);
		break;
	case MUL_BUTTM:
		queue_write(op.c & 0x1e, m_r[op.a] + m_r[op.b], PORT_MUL, 0);
		queue_write((op.c & 0x1e) + 1, m_r[op.a] - m_r[op.b], PORT_MUL, 0);
		break;

	default:
		unsupported(op);
		break;
	}
}
