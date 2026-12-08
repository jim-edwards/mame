// license:BSD-3-Clause
// copyright-holders:Ryan Holtz, James Edwards
/*
    VM Labs NUON Media Processing Element (MPE)

    One of the four processors in a NUON chip (see aries.h).  An MPE
    executes only from its own local memory; it reaches the rest of the
    system by DMA over the Main Bus and the Other Bus, and talks to the
    other units over the Communication Bus.

    - Changelist -
      10 Mar. 2018
      - Initial skeleton version.
*/

#ifndef MAME_CPU_NUON_NUON_H
#define MAME_CPU_NUON_NUON_H

#pragma once

class nuon_mpe_device : public cpu_device
{
public:
	nuon_mpe_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// configuration: local memory sizes in bytes (0 for none), and the
	// regions holding the data and instruction ROMs for an MPE that has them
	void set_memory(u32 dtram, u32 iram, u32 tags) { m_dtram_size = dtram; m_iram_size = iram; m_tag_size = tags; }
	template <typename T> void set_data_rom(T &&tag, u32 bytes) { m_dtrom.set_tag(std::forward<T>(tag)); m_dtrom_size = bytes; }
	template <typename T> void set_instruction_rom(T &&tag, u32 bytes) { m_irom.set_tag(std::forward<T>(tag)); m_irom_size = bytes; }

protected:
	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// device_execute_interface implementation
	virtual uint32_t execute_min_cycles() const noexcept override { return 1; }
	virtual uint32_t execute_max_cycles() const noexcept override { return 1; }
	virtual void execute_run() override;

	// device_memory_interface implementation
	virtual space_config_vector memory_space_config() const override;

	// device_disasm_interface implementation
	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;

private:
	void local_map(address_map &map) ATTR_COLD;

	u32 ctlreg_r(offs_t offset);
	void ctlreg_w(offs_t offset, u32 data, u32 mem_mask = ~0);

	address_space_config m_program_config;
	optional_memory_region m_dtrom;
	optional_memory_region m_irom;

	u32 m_dtrom_size;
	u32 m_irom_size;
	u32 m_dtram_size;
	u32 m_iram_size;
	u32 m_tag_size;

	// registers
	u32 m_pc;
	u32 m_r[32];
	u32 m_rz, m_rzi1, m_rzi2;
	u32 m_rc0, m_rc1;
	u32 m_rx, m_ry, m_ru, m_rv;
	u32 m_sp;
	u32 m_cc;
	u32 m_ctlreg[0x100];

	int m_icount;
};

DECLARE_DEVICE_TYPE(NUON_MPE, nuon_mpe_device)

#endif // MAME_CPU_NUON_NUON_H
