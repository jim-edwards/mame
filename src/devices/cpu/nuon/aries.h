// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2 (Motorola MMP-L3C)

    Four MPEs (see nuon.h) plus the units they share: two system buses,
    the Communication Bus, video, audio, DMA and miscellaneous IO.
*/

#ifndef MAME_CPU_NUON_ARIES_H
#define MAME_CPU_NUON_ARIES_H

#pragma once

#include "nuon.h"

class nuon_aries2_device : public device_t, public device_memory_interface
{
public:
	// the two buses the MPEs reach by DMA
	enum
	{
		AS_MAIN_BUS = 0,  // media SDRAM and the MPEs
		AS_OTHER_BUS      // system bus memory, boot flash, IO and the MPEs
	};

	nuon_aries2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	nuon_mpe_device &mpe(int n) { return *m_mpe[n]; }

protected:
	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	// device_memory_interface implementation
	virtual space_config_vector memory_space_config() const override;

private:
	void main_bus_map(address_map &map) ATTR_COLD;
	void other_bus_map(address_map &map) ATTR_COLD;

	u32 mpe_r(offs_t offset, u32 mem_mask);
	void mpe_w(offs_t offset, u32 data, u32 mem_mask);
	u32 other_io_r(offs_t offset);
	void other_io_w(offs_t offset, u32 data, u32 mem_mask);

	// the buses as the MPEs' caches reach them
	u32 bus_read(u32 addr);
	void bus_write(u32 addr, u32 data);

	// DMA (ariesdma.cpp)
	attotime dma_request(u8 mpe, bool other_bus, u32 command);
	u32 dma_linear(u8 mpe, bool other_bus, const u32 *cmd);
	u32 dma_pixel(u8 mpe, const u32 *cmd);
	u32 dma_internal(u8 mpe, u32 flags, u32 addr) const;
	bool dma_fits(u32 addr) const;

	// the Communication Bus
	bool comm_send(u8 from, u8 target, const u32 *packet, u8 info);
	u32 video_out_read(u8 from, u32 reg);
	u32 misc_io_read(u32 reg);

	address_space_config m_main_bus_config;
	address_space_config m_other_bus_config;

	required_device_array<nuon_mpe_device, 4> m_mpe;

	// when the Main Bus, and each MPE's Other Bus transfers, are free again
	attotime m_main_bus_free, m_other_bus_free[4];
};

DECLARE_DEVICE_TYPE(NUON_ARIES2, nuon_aries2_device)

#endif // MAME_CPU_NUON_ARIES_H
