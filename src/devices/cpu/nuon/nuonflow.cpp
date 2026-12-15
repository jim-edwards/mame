// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON MPE: the execution control unit (branches, halt) and the
    register control unit (index registers and loop counters)
*/

#include "emu.h"
#include "nuon.h"

void nuon_mpe_device::execute_ecu(const unit_op &op, offs_t pc, u32 length)
{
	switch (op.kind)
	{
	case ECU_HALT:
		raise_exception(EXCEP_HALT);
		break;
	default:
		unsupported(op);
		break;
	}
}

void nuon_mpe_device::execute_rcu(const unit_op &op)
{
	unsupported(op);
}

void nuon_mpe_device::execute_dec(bool rc0, bool rc1)
{
	unit_op op;
	op.kind = RCU_ADDR;
	unsupported(op);
}
