// license:BSD-3-Clause
// copyright-holders:Ryan Holtz, James Edwards
/*
    VM Labs NUON Media Processing Element (MPE)

    - Changelist -
      10 Mar. 2018
      - Initial skeleton version.

    Every MPE sees its own local memory at the same addresses, as if it
    were MPE 0:

      20000000-200fffff  dtrom   data ROM (MPE 0 only on Aries 1 and 2)
      20100000-201fffff  dtram   data RAM
      20200000-202fffff  irom    instruction ROM (MPE 0 only on Aries 2)
      20300000-203fffff  iram    instruction RAM
      20400000-2047ffff  dtags   data cache tag RAM (MPE 0 and 3)
      20480000-204fffff  itags   instruction cache tag RAM (MPE 0 and 3)
      20500000-205fffff  ctlreg  control registers, one every 16 bytes
      20600000-207fffff  reserved

    The windows are 1 Mbyte; only the start of each is populated.  How the
    rest of a window decodes (mirrors or open bus) is mostly not known yet.
    On an N501, MPE 0's 128-byte instruction ROM repeats through
    20200000-20207fff; MPEs 1 and 2 read zeros there.  A DMA from
    20208000-2020ffff finishes without writing anything.  Loads from the
    instruction ROM, and from past the end of the data ROM or tag RAM,
    set excepsrc bit 7.

    TODO:
    - everything: instruction decode and execution, caches, DMA,
      Communication Bus, interrupts
    - the instruction ROM can only be read by DMA and instruction fetch
*/

#include "emu.h"
#include "nuon.h"
#include "nuondasm.h"

#define LOG_CTLREG (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGCTLREG(...) LOGMASKED(LOG_CTLREG, __VA_ARGS__)


DEFINE_DEVICE_TYPE(NUON_MPE, nuon_mpe_device, "nuon_mpe", "VM Labs NUON MPE")

nuon_mpe_device::nuon_mpe_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: cpu_device(mconfig, NUON_MPE, tag, owner, clock)
	, m_program_config("program", ENDIANNESS_BIG, 32, 32, 0, address_map_constructor(FUNC(nuon_mpe_device::local_map), this))
	, m_dtrom(*this, finder_base::DUMMY_TAG)
	, m_irom(*this, finder_base::DUMMY_TAG)
	, m_dtrom_size(0)
	, m_irom_size(0)
	, m_dtram_size(0)
	, m_iram_size(0)
	, m_tag_size(0)
{
}

device_memory_interface::space_config_vector nuon_mpe_device::memory_space_config() const
{
	return space_config_vector{ std::make_pair(AS_PROGRAM, &m_program_config) };
}

std::unique_ptr<util::disasm_interface> nuon_mpe_device::create_disassembler()
{
	return std::make_unique<nuon_disassembler>();
}

void nuon_mpe_device::local_map(address_map &map)
{
	// the map is built before the region finders resolve, so the sizes
	// come from the configuration
	if (m_dtrom_size)
		map(0x20000000, 0x20000000 + m_dtrom_size - 1).rom().region(m_dtrom, 0);
	if (m_irom_size)
		map(0x20200000, 0x20200000 + m_irom_size - 1).mirror(0x7fff & ~(m_irom_size - 1)).rom().region(m_irom, 0);
	map(0x20100000, 0x20100000 + m_dtram_size - 1).ram();
	map(0x20300000, 0x20300000 + m_iram_size - 1).ram();
	if (m_tag_size) {
		map(0x20400000, 0x20400000 + m_tag_size - 1).ram();
		map(0x20480000, 0x20480000 + m_tag_size - 1).ram();
	}
	map(0x20500000, 0x20500fff).rw(FUNC(nuon_mpe_device::ctlreg_r), FUNC(nuon_mpe_device::ctlreg_w));
}

void nuon_mpe_device::device_start()
{
	set_icountptr(m_icount);

	state_add(STATE_GENPC, "GENPC", m_pc).noshow();
	state_add(STATE_GENPCBASE, "CURPC", m_pc).noshow();
	state_add(0, "PC", m_pc);
	for (int i = 0; i < 32; i++)
		state_add(1 + i, util::string_format("R%d", i).c_str(), m_r[i]);
	state_add(33, "RZ", m_rz);
	state_add(34, "RZI1", m_rzi1);
	state_add(35, "RZI2", m_rzi2);
	state_add(36, "RC0", m_rc0);
	state_add(37, "RC1", m_rc1);
	state_add(38, "RX", m_rx);
	state_add(39, "RY", m_ry);
	state_add(40, "RU", m_ru);
	state_add(41, "RV", m_rv);
	state_add(42, "SP", m_sp);
	state_add(43, "CC", m_cc);

	save_item(NAME(m_pc));
	save_item(NAME(m_r));
	save_item(NAME(m_rz));
	save_item(NAME(m_rzi1));
	save_item(NAME(m_rzi2));
	save_item(NAME(m_rc0));
	save_item(NAME(m_rc1));
	save_item(NAME(m_rx));
	save_item(NAME(m_ry));
	save_item(NAME(m_ru));
	save_item(NAME(m_rv));
	save_item(NAME(m_sp));
	save_item(NAME(m_cc));
	save_item(NAME(m_ctlreg));
}

void nuon_mpe_device::device_reset()
{
	m_pc = 0x20300000;
	std::fill(std::begin(m_r), std::end(m_r), 0);
	m_rz = m_rzi1 = m_rzi2 = 0;
	m_rc0 = m_rc1 = 0;
	m_rx = m_ry = m_ru = m_rv = 0;
	m_sp = 0;
	m_cc = 0;
	std::fill(std::begin(m_ctlreg), std::end(m_ctlreg), 0);
}

void nuon_mpe_device::execute_run()
{
	// no instructions are executed yet: every MPE stays halted
	m_icount = 0;
}

u32 nuon_mpe_device::ctlreg_r(offs_t offset)
{
	if (offset & 3) {
		LOGCTLREG("%s: ctlreg read from unaligned slot %08x\n", machine().describe_context(), 0x20500000 + offset * 4);
		return 0;
	}
	if (!machine().side_effects_disabled())
		LOGCTLREG("%s: ctlreg %08x read\n", machine().describe_context(), 0x20500000 + offset * 4);
	return m_ctlreg[offset >> 2];
}

void nuon_mpe_device::ctlreg_w(offs_t offset, u32 data, u32 mem_mask)
{
	LOGCTLREG("%s: ctlreg %08x = %08x & %08x\n", machine().describe_context(), 0x20500000 + offset * 4, data, mem_mask);
	if (!(offset & 3))
		COMBINE_DATA(&m_ctlreg[offset >> 2]);
}
