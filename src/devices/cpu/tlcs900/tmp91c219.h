// license:BSD-3-Clause
// copyright-holders:James Edwards
#ifndef MAME_CPU_TLCS900_TMP91C219_H
#define MAME_CPU_TLCS900_TMP91C219_H

#pragma once

#include "tlcs900.h"

DECLARE_DEVICE_TYPE(TMP91C219, tmp91c219_device)


class tmp91c219_device : public tlcs900h_device
{
	static constexpr uint8_t PORT_1 = 0; // 8 bit I/O. Shared with d8-d15
	static constexpr uint8_t PORT_2 = 1; // 8 bit output. Shared with a16-a23
	static constexpr uint8_t PORT_5 = 2; // 4 bit I/O (P53-P56). Shared with BUSRQ, BUSAK, WAIT, INT0
	static constexpr uint8_t PORT_6 = 3; // 4 bit output. Shared with CS0-CS3
	static constexpr uint8_t PORT_7 = 4; // 6 bit I/O. Shared with INT1-INT4, TA0IN and the TMRA outputs
	static constexpr uint8_t PORT_8 = 5; // 8 bit I/O. Shared with serial channel 0 and SCOUT
	static constexpr uint8_t PORT_9 = 6; // 8 bit I/O. Shared with INT5 and TMRB0
	static constexpr uint8_t PORT_A = 7; // 5 bit input. Shared with ADTRG and AN0-AN3
	static constexpr uint8_t PORT_Z = 8; // 2 bit I/O (PZ2-PZ3). Shared with HWR
	static constexpr uint8_t NUM_PORTS = 9;

public:
	// construction/destruction
	tmp91c219_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// configuration helpers
	auto port1_read()  { return m_port_read[PORT_1].bind(); }
	auto port1_write() { return m_port_write[PORT_1].bind(); }
	auto port2_write() { return m_port_write[PORT_2].bind(); }
	auto port5_read()  { return m_port_read[PORT_5].bind(); }
	auto port5_write() { return m_port_write[PORT_5].bind(); }
	auto port6_write() { return m_port_write[PORT_6].bind(); }
	auto port7_read()  { return m_port_read[PORT_7].bind(); }
	auto port7_write() { return m_port_write[PORT_7].bind(); }
	auto port8_read()  { return m_port_read[PORT_8].bind(); }
	auto port8_write() { return m_port_write[PORT_8].bind(); }
	auto port9_read()  { return m_port_read[PORT_9].bind(); }
	auto port9_write() { return m_port_write[PORT_9].bind(); }
	auto porta_read()  { return m_port_read[PORT_A].bind(); }
	auto portz_read()  { return m_port_read[PORT_Z].bind(); }
	auto portz_write() { return m_port_write[PORT_Z].bind(); }
	template <size_t Bit> auto an_read() { return m_an_read[Bit].bind(); }

	// serial channel 0, a byte at a time; in I/O interface mode with SCLK0
	// an output, the chip clocks each byte in itself and reads it from rx_clocked
	auto tx_byte() { return m_tx_byte_cb.bind(); }
	auto rx_clocked() { return m_rx_clocked_cb.bind(); }
	void rx_byte(uint8_t data);

	// TMRB0 capture inputs
	void tb0in0_w(int state);
	void tb0in1_w(int state);

protected:
	virtual void device_config_complete() override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// one state is two periods of fFPH, the oscillator divided by the clock gear
	virtual uint64_t execute_clocks_to_cycles(uint64_t clocks) const noexcept override { return (clocks + 2 - 1) / 2; }
	virtual uint64_t execute_cycles_to_clocks(uint64_t cycles) const noexcept override { return cycles * 2; }

	virtual void execute_set_input(int inputnum, int state) override;
	virtual void tlcs900_check_hdma() override;
	virtual void tlcs900_check_irqs() override;
	virtual void tlcs900_handle_ad() override;
	virtual void tlcs900_handle_timers() override;

	// device_disasm_interface overrides
	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;

private:
	template <uint8_t> uint8_t port_r();
	template <uint8_t> void port_w(uint8_t data);
	template <uint8_t> void port_cr_w(uint8_t data);
	template <uint8_t> void port_fc_w(uint8_t data);
	void ode_w(uint8_t data);

	uint8_t inte_r(offs_t offset);
	void inte_w(offs_t offset, uint8_t data);
	void dmav_w(offs_t offset, uint8_t data);
	uint8_t dmav_r(offs_t offset);
	void intclr_w(uint8_t data);
	uint8_t dmar_r();
	void dmar_w(uint8_t data);
	uint8_t dmab_r();
	void dmab_w(uint8_t data);
	void iimc_w(offs_t offset, uint8_t data);
	uint8_t mvec_r(offs_t offset);
	void mvec_w(offs_t offset, uint8_t data);

	void bcs_w(offs_t offset, uint8_t data);
	uint8_t msar_r(offs_t offset);
	void msar_w(offs_t offset, uint8_t data);

	uint8_t syscr_r(offs_t offset);
	void syscr_w(offs_t offset, uint8_t data);
	uint8_t emccr0_r();
	void emccr0_w(uint8_t data);
	void emccr1_w(uint8_t data);

	template <unsigned Pair> uint8_t tarun_r();
	template <unsigned Pair> void tarun_w(uint8_t data);
	template <unsigned Timer> void tareg_w(uint8_t data);
	template <unsigned Pair> uint8_t tamod_r();
	template <unsigned Pair> void tamod_w(uint8_t data);
	template <unsigned Pair> uint8_t taffcr_r();
	template <unsigned Pair> void taffcr_w(uint8_t data);

	uint8_t tb0run_r();
	void tb0run_w(uint8_t data);
	uint8_t tb0mod_r();
	void tb0mod_w(uint8_t data);
	uint8_t tb0ffcr_r();
	void tb0ffcr_w(uint8_t data);
	void tb0rg_w(offs_t offset, uint8_t data);
	uint8_t tb0cp_r(offs_t offset);

	bool sc0_clock_output() const;
	void sc0_clock();
	uint8_t sc0buf_r();
	void sc0buf_w(uint8_t data);
	uint8_t sc0cr_r();
	void sc0cr_w(uint8_t data);
	uint8_t sc0mod0_r();
	void sc0mod0_w(uint8_t data);
	uint8_t br0cr_r();
	void br0cr_w(uint8_t data);
	uint8_t br0add_r();
	void br0add_w(uint8_t data);
	uint8_t sc0mod1_r();
	void sc0mod1_w(uint8_t data);

	uint8_t adreg_r(offs_t offset);
	uint8_t admod0_r();
	void admod0_w(uint8_t data);
	uint8_t admod1_r();
	void admod1_w(uint8_t data);

	uint8_t wdmod_r();
	void wdmod_w(uint8_t data);
	void wdcr_w(uint8_t data);

	void internal_mem(address_map &map) ATTR_COLD;

	// ports 2 and 6 are output only and port A input only; the rest have a direction register
	static constexpr bool port_has_cr(uint8_t port) { return port != PORT_2 && port != PORT_6 && port != PORT_A; }
	void update_port(uint8_t port);
	void set_int_flag(uint8_t reg, uint8_t flag);
	void ext_int(int line, uint8_t reg, uint8_t flag, int level_bit, int edge_bit, uint8_t iimc, bool enabled, int state);
	int prescaler_shift() const;
	uint32_t prescaler_ticks(uint32_t old_pre, uint32_t new_pre, unsigned divide_log2) const;
	void ta_count(unsigned pair, unsigned even_ticks, unsigned odd_ticks);
	void tb0_count(unsigned ticks);
	void tb0_capture(unsigned reg);
	void ad_start();
	uint8_t ad_channel_count() const;
	void take_interrupt(int irq);
	int process_micro_dma(unsigned channel);

	// analogue inputs, sampled at 10 bits
	devcb_read16::array<4> m_an_read;

	// I/O ports
	devcb_read8::array<NUM_PORTS> m_port_read;
	devcb_write8::array<NUM_PORTS> m_port_write;
	uint8_t m_port_latch[NUM_PORTS];
	uint8_t m_port_control[NUM_PORTS];
	uint8_t m_port_function[NUM_PORTS];
	uint8_t m_ode;

	// interrupt controller
	uint8_t m_int_reg[0x12];
	uint8_t m_iimc[2];
	uint8_t m_dma_vector[4];
	uint8_t m_dmar;
	uint8_t m_dmab;
	uint8_t m_mvec[2];
	bool m_intwd_pending;

	// chip select/wait controller
	uint8_t m_bcs[8];
	uint8_t m_msar[8];

	// clock gear and EMC
	uint8_t m_syscr[3];
	uint8_t m_emccr0;
	bool m_protect;

	// 8-bit timers TMRA0-TMRA5, in pairs
	uint8_t m_ta_run[3];
	uint8_t m_ta_reg[6];
	uint8_t m_ta_mod[3];
	uint8_t m_ta_ffcr[3];
	uint8_t m_ta_uc[6];
	uint32_t m_ta_pre[3];

	// 16-bit timer TMRB0
	uint8_t m_tb0_run;
	uint8_t m_tb0_mod;
	uint8_t m_tb0_ffcr;
	uint16_t m_tb0_rg[2];
	uint16_t m_tb0_cp[2];
	uint16_t m_tb0_uc;
	uint32_t m_tb0_pre;
	int m_tb0_in[2];

	// serial channel 0
	devcb_write8 m_tx_byte_cb;
	devcb_read8 m_rx_clocked_cb;
	uint8_t m_sc0_tx;
	bool m_sc0_tx_full;
	uint8_t m_sc0_rx;
	bool m_sc0_rx_full;
	uint8_t m_sc0_cr;
	uint8_t m_sc0_mod0;
	uint8_t m_br0_cr;
	uint8_t m_br0_add;
	uint8_t m_sc0_mod1;

	// A/D converter
	uint8_t m_ad_mod0;
	uint8_t m_ad_mod1;
	uint16_t m_ad_result[4];
	uint8_t m_ad_stored;
	uint8_t m_ad_next;
	uint8_t m_ad_count;

	// watchdog timer
	uint8_t m_wd_mod;
	bool m_wd_enabled;
	uint32_t m_wd_count;
};

#endif // MAME_CPU_TLCS900_TMP91C219_H
