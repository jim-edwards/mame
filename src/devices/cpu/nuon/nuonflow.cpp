// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the execution control unit (branches and halt) and
    the register control unit (index registers and loop counters)

    A taken branch, jump or return lets the two instructions after it run,
    then continues at the target; ECU operations in those two are ignored.
    The nop form skips them instead.  Relative branches count from the
    start of the instruction holding the branch.  jsr leaves in rz the
    address after the two delay slots, or the next instruction for the nop
    form.
*/

#include "emu.h"
#include "nuon.h"

void nuon_mpe_device::execute_ecu(const unit_op &op, offs_t pc, u32 length)
{
	if (op.kind == ECU_HALT)
	{
		raise_exception(EXCEP_HALT);
		return;
	}
	if (!condition(op.a))
		return;

	u32 target;
	switch (op.kind)
	{
	case ECU_BRA:
		target = pc + op.imm;
		break;
	case ECU_JMP:
	case ECU_JSR:
		target = (op.mode & ECU_REG) ? m_r[op.b] : op.imm;
		break;
	case ECU_RTS:
		target = m_ctl[CTL_RZ];
		break;
	case ECU_RTI1:
	case ECU_RTI2:
		// back where the interrupt left off, with its level unmasked
		target = m_ctl[op.kind == ECU_RTI1 ? CTL_RZI1 : CTL_RZI2];
		m_ctl[CTL_INTCTL] &= op.kind == ECU_RTI1 ? ~IMASK_HW1 : ~IMASK_HW2;
		break;
	default:
		unsupported(op);
		return;
	}

	if (op.kind == ECU_JSR)
	{
		u32 ret = pc + length;
		if (!(op.mode & ECU_NOP_FORM))
		{
			instruction slot;
			ret += fetch_instruction(ret, slot).length;
			ret += fetch_instruction(ret, slot).length;
		}
		queue_write(REG_CTL + CTL_RZ, ret, PORT_RCU, 0);
	}
	m_branch_target = target & ~1U;
	m_ecu_taken = true;
}

void nuon_mpe_device::execute_rcu(const unit_op &op)
{
	static const u16 index_regs[4] = { CTL_RX, CTL_RY, CTL_RU, CTL_RV };
	u16 const slot = index_regs[op.d & 3];
	u32 const ri = m_ctl[slot];
	u32 const operand = (op.mode & OPND_IMM) ? op.imm : m_r[op.a];

	switch (op.kind)
	{
	case RCU_ADDR:
		queue_write(REG_CTL + slot, ri + operand, PORT_RCU, 0);
		break;
	case RCU_MVR:
		queue_write(REG_CTL + slot, operand, PORT_RCU, 0);
		break;
	case RCU_MODULO:
	case RCU_RANGE:
	{
		// x and u ranges are in bits 25-16 of xyrange and uvrange, y and v
		// in bits 9-0; the index register is 16.16
		u32 const ranges = m_ctl[(op.d & 2) ? CTL_UVRANGE : CTL_XYRANGE];
		s32 const range = (op.d & 1) ? BIT(ranges, 0, 10) : BIT(ranges, 16, 10);
		s32 const integer = s32(ri) >> 16;
		u32 flags = 0;
		u32 value = ri;
		if (integer < 0)
		{
			flags = CC_MODMI;
			value = ri + (u32(range) << 16);
		}
		else if (integer >= range)
		{
			flags = CC_MODGE;
			value = ri - (u32(range) << 16);
		}
		if (op.kind == RCU_MODULO)
			queue_write(REG_CTL + slot, value, PORT_RCU, 0);
		queue_write(REG_CTL + CTL_CC, flags, PORT_RCU, 0, CC_MODMI | CC_MODGE);
		break;
	}
	default:
		unsupported(op);
		break;
	}
}

void nuon_mpe_device::execute_dec(bool rc0, bool rc1)
{
	// a counter stops at zero; its flag says whether it is zero now
	u32 flags = 0, mask = 0;
	if (rc0)
	{
		u32 const n = m_ctl[CTL_RC0] ? m_ctl[CTL_RC0] - 1 : 0;
		queue_write(REG_CTL + CTL_RC0, n, PORT_RCU, 0);
		flags |= n ? 0 : CC_C0Z;
		mask |= CC_C0Z;
	}
	if (rc1)
	{
		u32 const n = m_ctl[CTL_RC1] ? m_ctl[CTL_RC1] - 1 : 0;
		queue_write(REG_CTL + CTL_RC1, n, PORT_RCU, 0);
		flags |= n ? 0 : CC_C1Z;
		mask |= CC_C1Z;
	}
	queue_write(REG_CTL + CTL_CC, flags, PORT_RCU, 0, mask);
}
