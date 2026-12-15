// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the arithmetic and logic unit
*/

#include "emu.h"
#include "nuon.h"

void nuon_mpe_device::execute_alu(const unit_op &op)
{
	switch (op.kind)
	{
	case ALU_ADD:
		if (op.mode == ALUF_A_IMM)
			queue_write(op.c, m_r[op.b] + op.imm, PORT_ALU, 0);
		else
			unsupported(op);
		break;
	default:
		unsupported(op);
		break;
	}
}
