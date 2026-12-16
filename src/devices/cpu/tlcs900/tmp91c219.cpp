// license:BSD-3-Clause
// copyright-holders:James Edwards
/*******************************************************************

Toshiba TMP91C219 emulation

A TLCS-900/L1 microcontroller: the 900/H instruction set in maximum
mode, 2kB of RAM, a 2kB boot ROM, six 8-bit timers, one 16-bit
timer, one serial channel, a 4 channel 10-bit A/D converter and a
watchdog timer. From Toshiba's TMP91C219 data sheet (2001-02-15).

The internal I/O registers sit at 000000-000fff and the RAM at
001000-0017ff. With BOOT high (multi-chip mode) the boot ROM is at
01f800-01ffff, but it is only used to program an external flash in
multi-boot mode and is not emulated.

TODO:
- boot ROM and multi-boot mode
- 8-bit PPG and PWM timer modes
- timer flip-flops and their output pins
- TA4IN and TA1OUT capture inputs
- serial channel 0 at bit level, and its baud rate generator
- IDLE and STOP modes
- wait states, and the 8/16-bit bus sizing of the chip selects

*******************************************************************/

#include "emu.h"
#include "tmp91c219.h"
#include "dasm900.h"

#define LOG_UNEMULATED (1U << 1)

#define VERBOSE (0)
#include "logmacro.h"

#define LOGUNEMULATED(...) LOGMASKED(LOG_UNEMULATED, __VA_ARGS__)


DEFINE_DEVICE_TYPE(TMP91C219, tmp91c219_device, "tmp91c219", "Toshiba TMP91C219")


namespace {

// interrupt enable registers, by address - 0x90
enum
{
	INTE0AD = 0x00,
	INTE12 = 0x01,
	INTE34 = 0x02,
	INTE5 = 0x03,
	INTETA01 = 0x05,
	INTETA23 = 0x06,
	INTETA45 = 0x07,
	INTETB0 = 0x09,
	INTETB0V = 0x0b,
	INTES0 = 0x0c,
	INTETC01 = 0x10,
	INTETC23 = 0x11
};

// maskable interrupts in default priority order; the micro DMA start vector is the vector / 4
const struct
{
	uint8_t reg;
	uint8_t iff;
	uint8_t vector;
} irq_vector_map[] =
{
	{ INTE0AD,  0x08, 0x28 }, // INT0
	{ INTE12,   0x08, 0x2c }, // INT1
	{ INTE12,   0x80, 0x30 }, // INT2
	{ INTE34,   0x08, 0x34 }, // INT3
	{ INTE34,   0x80, 0x38 }, // INT4
	{ INTE5,    0x08, 0x3c }, // INT5
	{ INTETA01, 0x08, 0x4c }, // INTTA0
	{ INTETA01, 0x80, 0x50 }, // INTTA1
	{ INTETA23, 0x08, 0x54 }, // INTTA2
	{ INTETA23, 0x80, 0x58 }, // INTTA3
	{ INTETA45, 0x08, 0x5c }, // INTTA4
	{ INTETA45, 0x80, 0x60 }, // INTTA5
	{ INTETB0,  0x08, 0x6c }, // INTTB00
	{ INTETB0,  0x80, 0x70 }, // INTTB01
	{ INTETB0V, 0x08, 0x7c }, // INTTBOF0
	{ INTES0,   0x08, 0x84 }, // INTRX0
	{ INTES0,   0x80, 0x88 }, // INTTX0
	{ INTE0AD,  0x80, 0x9c }, // INTAD
	{ INTETC01, 0x08, 0xa0 }, // INTTC0
	{ INTETC01, 0x80, 0xa4 }, // INTTC1
	{ INTETC23, 0x08, 0xa8 }, // INTTC2
	{ INTETC23, 0x80, 0xac }  // INTTC3
};

constexpr int IRQ_INT0 = 0;
constexpr unsigned AD_CONVERSION_STATES = 202;

// the interrupt flags of the 8-bit timers, even timer then odd timer, by pair
constexpr uint8_t ta_int_reg[3] = { INTETA01, INTETA23, INTETA45 };

} // anonymous namespace


tmp91c219_device::tmp91c219_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock) :
	tlcs900h_device(mconfig, TMP91C219, tag, owner, clock),
	m_an_read(*this, 0),
	m_port_read(*this, 0xff),
	m_port_write(*this),
	m_port_latch{ 0 },
	m_port_control{ 0 },
	m_port_function{ 0 },
	m_ode(0),
	m_int_reg{ 0 },
	m_iimc{ 0, 0 },
	m_dma_vector{ 0, 0, 0, 0 },
	m_dmar(0),
	m_dmab(0),
	m_mvec{ 0xff, 0xff },
	m_intwd_pending(false),
	m_bcs{ 0 },
	m_msar{ 0 },
	m_syscr{ 0xa0, 0x04, 0x2c },
	m_emccr0(0x23),
	m_protect(false),
	m_ta_run{ 0 },
	m_ta_reg{ 0 },
	m_ta_mod{ 0 },
	m_ta_ffcr{ 0 },
	m_ta_uc{ 0 },
	m_ta_pre{ 0 },
	m_tb0_run(0),
	m_tb0_mod(0),
	m_tb0_ffcr(0),
	m_tb0_rg{ 0, 0 },
	m_tb0_cp{ 0, 0 },
	m_tb0_uc(0),
	m_tb0_pre(0),
	m_tb0_in{ 0, 0 },
	m_tx_byte_cb(*this),
	m_rx_clocked_cb(*this, 0xff),
	m_sc0_tx(0),
	m_sc0_tx_full(false),
	m_sc0_rx(0),
	m_sc0_rx_full(false),
	m_sc0_cr(0),
	m_sc0_mod0(0),
	m_br0_cr(0),
	m_br0_add(0),
	m_sc0_mod1(0),
	m_ad_mod0(0),
	m_ad_mod1(0),
	m_ad_result{ 0, 0, 0, 0 },
	m_ad_stored(0),
	m_ad_next(0),
	m_ad_count(0),
	m_wd_mod(0x80),
	m_wd_enabled(true),
	m_wd_count(0)
{
}

void tmp91c219_device::device_config_complete()
{
	if (m_am8_16 == 0)
		m_program_config = address_space_config("program", ENDIANNESS_LITTLE, 16, 24, 0, address_map_constructor(FUNC(tmp91c219_device::internal_mem), this));
	else
		m_program_config = address_space_config("program", ENDIANNESS_LITTLE, 8, 24, 0, address_map_constructor(FUNC(tmp91c219_device::internal_mem), this));
}

void tmp91c219_device::internal_mem(address_map &map)
{
	map(0x000001, 0x000001).rw(FUNC(tmp91c219_device::port_r<PORT_1>), FUNC(tmp91c219_device::port_w<PORT_1>));
	map(0x000004, 0x000004).w(FUNC(tmp91c219_device::port_cr_w<PORT_1>));
	map(0x000006, 0x000006).rw(FUNC(tmp91c219_device::port_r<PORT_2>), FUNC(tmp91c219_device::port_w<PORT_2>));
	map(0x000009, 0x000009).w(FUNC(tmp91c219_device::port_fc_w<PORT_2>));
	map(0x00000d, 0x00000d).rw(FUNC(tmp91c219_device::port_r<PORT_5>), FUNC(tmp91c219_device::port_w<PORT_5>));
	map(0x000010, 0x000010).w(FUNC(tmp91c219_device::port_cr_w<PORT_5>));
	map(0x000011, 0x000011).w(FUNC(tmp91c219_device::port_fc_w<PORT_5>));
	map(0x000012, 0x000012).rw(FUNC(tmp91c219_device::port_r<PORT_6>), FUNC(tmp91c219_device::port_w<PORT_6>));
	map(0x000013, 0x000013).rw(FUNC(tmp91c219_device::port_r<PORT_7>), FUNC(tmp91c219_device::port_w<PORT_7>));
	map(0x000015, 0x000015).w(FUNC(tmp91c219_device::port_fc_w<PORT_6>));
	map(0x000016, 0x000016).w(FUNC(tmp91c219_device::port_cr_w<PORT_7>));
	map(0x000017, 0x000017).w(FUNC(tmp91c219_device::port_fc_w<PORT_7>));
	map(0x000018, 0x000018).rw(FUNC(tmp91c219_device::port_r<PORT_8>), FUNC(tmp91c219_device::port_w<PORT_8>));
	map(0x000019, 0x000019).rw(FUNC(tmp91c219_device::port_r<PORT_9>), FUNC(tmp91c219_device::port_w<PORT_9>));
	map(0x00001a, 0x00001a).w(FUNC(tmp91c219_device::port_cr_w<PORT_8>));
	map(0x00001b, 0x00001b).w(FUNC(tmp91c219_device::port_fc_w<PORT_8>));
	map(0x00001c, 0x00001c).w(FUNC(tmp91c219_device::port_cr_w<PORT_9>));
	map(0x00001d, 0x00001d).w(FUNC(tmp91c219_device::port_fc_w<PORT_9>));
	map(0x00001e, 0x00001e).r(FUNC(tmp91c219_device::port_r<PORT_A>));
	map(0x00002f, 0x00002f).w(FUNC(tmp91c219_device::ode_w));
	map(0x00007d, 0x00007d).rw(FUNC(tmp91c219_device::port_r<PORT_Z>), FUNC(tmp91c219_device::port_w<PORT_Z>));
	map(0x00007e, 0x00007e).w(FUNC(tmp91c219_device::port_cr_w<PORT_Z>));
	map(0x00007f, 0x00007f).w(FUNC(tmp91c219_device::port_fc_w<PORT_Z>));

	map(0x000080, 0x000083).rw(FUNC(tmp91c219_device::dmav_r), FUNC(tmp91c219_device::dmav_w));
	map(0x000088, 0x000088).w(FUNC(tmp91c219_device::intclr_w));
	map(0x000089, 0x000089).rw(FUNC(tmp91c219_device::dmar_r), FUNC(tmp91c219_device::dmar_w));
	map(0x00008a, 0x00008a).rw(FUNC(tmp91c219_device::dmab_r), FUNC(tmp91c219_device::dmab_w));
	map(0x00008c, 0x00008d).w(FUNC(tmp91c219_device::iimc_w));
	map(0x000090, 0x000093).rw(FUNC(tmp91c219_device::inte_r), FUNC(tmp91c219_device::inte_w));
	map(0x000095, 0x000097).lrw8(
			NAME([this] (offs_t offset) { return inte_r(offset + INTETA01); }),
			NAME([this] (offs_t offset, uint8_t data) { inte_w(offset + INTETA01, data); }));
	map(0x000099, 0x000099).lrw8(
			NAME([this] () { return inte_r(INTETB0); }),
			NAME([this] (uint8_t data) { inte_w(INTETB0, data); }));
	map(0x00009b, 0x00009c).lrw8(
			NAME([this] (offs_t offset) { return inte_r(offset + INTETB0V); }),
			NAME([this] (offs_t offset, uint8_t data) { inte_w(offset + INTETB0V, data); }));
	map(0x0000a0, 0x0000a1).lrw8(
			NAME([this] (offs_t offset) { return inte_r(offset + INTETC01); }),
			NAME([this] (offs_t offset, uint8_t data) { inte_w(offset + INTETC01, data); }));
	map(0x0000ae, 0x0000af).rw(FUNC(tmp91c219_device::mvec_r), FUNC(tmp91c219_device::mvec_w));

	map(0x0000c0, 0x0000c3).w(FUNC(tmp91c219_device::bcs_w));
	map(0x0000c7, 0x0000c7).lw8(NAME([this] (uint8_t data) { bcs_w(7, data); }));
	map(0x0000c8, 0x0000cf).rw(FUNC(tmp91c219_device::msar_r), FUNC(tmp91c219_device::msar_w));

	map(0x0000e0, 0x0000e2).rw(FUNC(tmp91c219_device::syscr_r), FUNC(tmp91c219_device::syscr_w));
	map(0x0000e3, 0x0000e3).rw(FUNC(tmp91c219_device::emccr0_r), FUNC(tmp91c219_device::emccr0_w));
	map(0x0000e4, 0x0000e4).w(FUNC(tmp91c219_device::emccr1_w));

	map(0x000100, 0x000100).rw(FUNC(tmp91c219_device::tarun_r<0>), FUNC(tmp91c219_device::tarun_w<0>));
	map(0x000102, 0x000102).w(FUNC(tmp91c219_device::tareg_w<0>));
	map(0x000103, 0x000103).w(FUNC(tmp91c219_device::tareg_w<1>));
	map(0x000104, 0x000104).rw(FUNC(tmp91c219_device::tamod_r<0>), FUNC(tmp91c219_device::tamod_w<0>));
	map(0x000105, 0x000105).rw(FUNC(tmp91c219_device::taffcr_r<0>), FUNC(tmp91c219_device::taffcr_w<0>));
	map(0x000108, 0x000108).rw(FUNC(tmp91c219_device::tarun_r<1>), FUNC(tmp91c219_device::tarun_w<1>));
	map(0x00010a, 0x00010a).w(FUNC(tmp91c219_device::tareg_w<2>));
	map(0x00010b, 0x00010b).w(FUNC(tmp91c219_device::tareg_w<3>));
	map(0x00010c, 0x00010c).rw(FUNC(tmp91c219_device::tamod_r<1>), FUNC(tmp91c219_device::tamod_w<1>));
	map(0x00010d, 0x00010d).rw(FUNC(tmp91c219_device::taffcr_r<1>), FUNC(tmp91c219_device::taffcr_w<1>));
	map(0x000110, 0x000110).rw(FUNC(tmp91c219_device::tarun_r<2>), FUNC(tmp91c219_device::tarun_w<2>));
	map(0x000112, 0x000112).w(FUNC(tmp91c219_device::tareg_w<4>));
	map(0x000113, 0x000113).w(FUNC(tmp91c219_device::tareg_w<5>));
	map(0x000114, 0x000114).rw(FUNC(tmp91c219_device::tamod_r<2>), FUNC(tmp91c219_device::tamod_w<2>));
	map(0x000115, 0x000115).rw(FUNC(tmp91c219_device::taffcr_r<2>), FUNC(tmp91c219_device::taffcr_w<2>));

	map(0x000180, 0x000180).rw(FUNC(tmp91c219_device::tb0run_r), FUNC(tmp91c219_device::tb0run_w));
	map(0x000182, 0x000182).rw(FUNC(tmp91c219_device::tb0mod_r), FUNC(tmp91c219_device::tb0mod_w));
	map(0x000183, 0x000183).rw(FUNC(tmp91c219_device::tb0ffcr_r), FUNC(tmp91c219_device::tb0ffcr_w));
	map(0x000188, 0x00018b).w(FUNC(tmp91c219_device::tb0rg_w));
	map(0x00018c, 0x00018f).r(FUNC(tmp91c219_device::tb0cp_r));

	map(0x000200, 0x000200).rw(FUNC(tmp91c219_device::sc0buf_r), FUNC(tmp91c219_device::sc0buf_w));
	map(0x000201, 0x000201).rw(FUNC(tmp91c219_device::sc0cr_r), FUNC(tmp91c219_device::sc0cr_w));
	map(0x000202, 0x000202).rw(FUNC(tmp91c219_device::sc0mod0_r), FUNC(tmp91c219_device::sc0mod0_w));
	map(0x000203, 0x000203).rw(FUNC(tmp91c219_device::br0cr_r), FUNC(tmp91c219_device::br0cr_w));
	map(0x000204, 0x000204).rw(FUNC(tmp91c219_device::br0add_r), FUNC(tmp91c219_device::br0add_w));
	map(0x000205, 0x000205).rw(FUNC(tmp91c219_device::sc0mod1_r), FUNC(tmp91c219_device::sc0mod1_w));

	map(0x0002a0, 0x0002a7).r(FUNC(tmp91c219_device::adreg_r));
	map(0x0002b0, 0x0002b0).rw(FUNC(tmp91c219_device::admod0_r), FUNC(tmp91c219_device::admod0_w));
	map(0x0002b1, 0x0002b1).rw(FUNC(tmp91c219_device::admod1_r), FUNC(tmp91c219_device::admod1_w));

	map(0x000300, 0x000300).rw(FUNC(tmp91c219_device::wdmod_r), FUNC(tmp91c219_device::wdmod_w));
	map(0x000301, 0x000301).w(FUNC(tmp91c219_device::wdcr_w));

	map(0x001000, 0x0017ff).ram();
}


//**************************************************************************
//  DEVICE START AND RESET
//**************************************************************************

void tmp91c219_device::device_start()
{
	tlcs900h_device::device_start();

	m_nmi_state = CLEAR_LINE;
	std::fill(std::begin(m_level), std::end(m_level), CLEAR_LINE);

	save_item(NAME(m_port_latch));
	save_item(NAME(m_port_control));
	save_item(NAME(m_port_function));
	save_item(NAME(m_ode));
	save_item(NAME(m_int_reg));
	save_item(NAME(m_iimc));
	save_item(NAME(m_dma_vector));
	save_item(NAME(m_dmar));
	save_item(NAME(m_dmab));
	save_item(NAME(m_mvec));
	save_item(NAME(m_intwd_pending));
	save_item(NAME(m_bcs));
	save_item(NAME(m_msar));
	save_item(NAME(m_syscr));
	save_item(NAME(m_emccr0));
	save_item(NAME(m_protect));
	save_item(NAME(m_ta_run));
	save_item(NAME(m_ta_reg));
	save_item(NAME(m_ta_mod));
	save_item(NAME(m_ta_ffcr));
	save_item(NAME(m_ta_uc));
	save_item(NAME(m_ta_pre));
	save_item(NAME(m_tb0_run));
	save_item(NAME(m_tb0_mod));
	save_item(NAME(m_tb0_ffcr));
	save_item(NAME(m_tb0_rg));
	save_item(NAME(m_tb0_cp));
	save_item(NAME(m_tb0_uc));
	save_item(NAME(m_tb0_pre));
	save_item(NAME(m_tb0_in));
	save_item(NAME(m_sc0_tx));
	save_item(NAME(m_sc0_tx_full));
	save_item(NAME(m_sc0_rx));
	save_item(NAME(m_sc0_rx_full));
	save_item(NAME(m_sc0_cr));
	save_item(NAME(m_sc0_mod0));
	save_item(NAME(m_br0_cr));
	save_item(NAME(m_br0_add));
	save_item(NAME(m_sc0_mod1));
	save_item(NAME(m_ad_mod0));
	save_item(NAME(m_ad_mod1));
	save_item(NAME(m_ad_result));
	save_item(NAME(m_ad_stored));
	save_item(NAME(m_ad_next));
	save_item(NAME(m_ad_count));
	save_item(NAME(m_wd_mod));
	save_item(NAME(m_wd_enabled));
	save_item(NAME(m_wd_count));
}

void tmp91c219_device::device_reset()
{
	tlcs900h_device::device_reset();

	m_port_latch[PORT_1] = 0x00;
	m_port_latch[PORT_2] = 0xff;
	m_port_latch[PORT_5] = 0x78;
	m_port_latch[PORT_6] = 0x0b;
	m_port_latch[PORT_7] = 0x3f;
	m_port_latch[PORT_8] = 0xff;
	m_port_latch[PORT_9] = 0xff;
	m_port_latch[PORT_A] = 0x00;
	m_port_latch[PORT_Z] = 0x0c;
	std::fill(std::begin(m_port_control), std::end(m_port_control), 0x00);
	std::fill(std::begin(m_port_function), std::end(m_port_function), 0x00);
	m_port_function[PORT_2] = 0xff;
	m_ode = 0x00;

	std::fill(std::begin(m_int_reg), std::end(m_int_reg), 0x00);
	m_iimc[0] = m_iimc[1] = 0x00;
	std::fill(std::begin(m_dma_vector), std::end(m_dma_vector), 0x00);
	m_dmar = 0x00;
	m_dmab = 0x00;
	m_mvec[0] = m_mvec[1] = 0xff;
	m_intwd_pending = false;

	// CS2 starts enabled over the whole 16MB, so the program can be fetched
	std::fill(std::begin(m_bcs), std::end(m_bcs), 0x00);
	m_bcs[2] = 0x80;
	std::fill(std::begin(m_msar), std::end(m_msar), 0xff);

	// the clock gear starts at fc/16
	m_syscr[0] = 0xa0;
	m_syscr[1] = 0x04;
	m_syscr[2] = 0x2c;
	m_emccr0 = 0x23;
	m_protect = false;
	set_clock_scale(1.0 / 16);

	std::fill(std::begin(m_ta_run), std::end(m_ta_run), 0x00);
	std::fill(std::begin(m_ta_mod), std::end(m_ta_mod), 0x00);
	std::fill(std::begin(m_ta_ffcr), std::end(m_ta_ffcr), 0x0c);
	std::fill(std::begin(m_ta_uc), std::end(m_ta_uc), 0x00);
	std::fill(std::begin(m_ta_pre), std::end(m_ta_pre), 0);

	m_tb0_run = 0x00;
	m_tb0_mod = 0x20;
	m_tb0_ffcr = 0xc0;
	m_tb0_uc = 0;
	m_tb0_pre = 0;

	m_sc0_tx_full = false;
	m_sc0_rx_full = false;
	m_sc0_cr = 0x00;
	m_sc0_mod0 = 0x00;
	m_br0_cr = 0x00;
	m_br0_add = 0x00;
	m_sc0_mod1 = 0x00;

	m_ad_mod0 = 0x00;
	m_ad_mod1 = 0x00;
	m_ad_stored = 0x00;
	m_ad_cycles_left = 0;
	m_ad_count = 0;

	m_wd_mod = 0x80;
	m_wd_enabled = true;
	m_wd_count = 0;

	for (uint8_t port = 0; port < NUM_PORTS; port++)
		update_port(port);
}


//**************************************************************************
//  I/O PORTS
//**************************************************************************

template <uint8_t P>
uint8_t tmp91c219_device::port_r()
{
	uint8_t const in = (P == PORT_A) ? 0xff : port_has_cr(P) ? ~m_port_control[P] : 0x00;
	uint8_t data = m_port_latch[P] & ~in;
	if (in)
		data |= m_port_read[P](0, in) & in;
	return data;
}

template <uint8_t P>
void tmp91c219_device::port_w(uint8_t data)
{
	m_port_latch[P] = data;
	update_port(P);
}

template <uint8_t P>
void tmp91c219_device::port_cr_w(uint8_t data)
{
	m_port_control[P] = data;
	update_port(P);
}

template <uint8_t P>
void tmp91c219_device::port_fc_w(uint8_t data)
{
	m_port_function[P] = data;
}

void tmp91c219_device::update_port(uint8_t port)
{
	if (port == PORT_A)
		return;
	uint8_t const out = port_has_cr(port) ? m_port_control[port] : 0xff;
	m_port_write[port](0, m_port_latch[port] & out, out);
}

void tmp91c219_device::ode_w(uint8_t data)
{
	m_ode = data & 0x01;
}


//**************************************************************************
//  INTERRUPT CONTROLLER
//**************************************************************************

void tmp91c219_device::set_int_flag(uint8_t reg, uint8_t flag)
{
	m_int_reg[reg] |= flag;
	m_check_irqs = 1;
}

uint8_t tmp91c219_device::inte_r(offs_t offset)
{
	return m_int_reg[offset];
}

// the request flags are read only: the CPU clears them by taking the interrupt or through INTCLR
void tmp91c219_device::inte_w(offs_t offset, uint8_t data)
{
	m_int_reg[offset] = (data & 0x77) | (m_int_reg[offset] & 0x88);
	m_check_irqs = 1;
}

uint8_t tmp91c219_device::dmav_r(offs_t offset)
{
	return m_dma_vector[offset];
}

void tmp91c219_device::dmav_w(offs_t offset, uint8_t data)
{
	m_dma_vector[offset] = data & 0x3f;
}

void tmp91c219_device::intclr_w(uint8_t data)
{
	for (auto const &irq : irq_vector_map)
	{
		if (irq.vector / 4 == (data & 0x3f))
		{
			m_int_reg[irq.reg] &= ~irq.iff;
			break;
		}
	}
}

uint8_t tmp91c219_device::dmar_r()
{
	return m_dmar;
}

// a micro DMA software start: one transfer, or a burst to the end of the count
void tmp91c219_device::dmar_w(uint8_t data)
{
	m_dmar = data & 0x0f;
	for (unsigned channel = 0; channel < 4; channel++)
	{
		if (!BIT(m_dmar, channel))
			continue;
		while (process_micro_dma(channel) && BIT(m_dmab, channel) && m_dmac[channel].w.l != 0)
		{
		}
		m_dmar &= ~(1 << channel);
	}
}

uint8_t tmp91c219_device::dmab_r()
{
	return m_dmab;
}

void tmp91c219_device::dmab_w(uint8_t data)
{
	m_dmab = data & 0x0f;
}

void tmp91c219_device::iimc_w(offs_t offset, uint8_t data)
{
	m_iimc[offset] = data & 0x7f;
}

uint8_t tmp91c219_device::mvec_r(offs_t offset)
{
	return m_mvec[offset];
}

// moves the maskable interrupt vectors, FFFF28-FFFFFF, to another 256 byte page
void tmp91c219_device::mvec_w(offs_t offset, uint8_t data)
{
	m_mvec[offset] = data;
}


//**************************************************************************
//  CHIP SELECT/WAIT CONTROLLER, CLOCK GEAR
//**************************************************************************

void tmp91c219_device::bcs_w(offs_t offset, uint8_t data)
{
	if (!m_protect)
		m_bcs[offset] = data;
}

uint8_t tmp91c219_device::msar_r(offs_t offset)
{
	return m_msar[offset];
}

void tmp91c219_device::msar_w(offs_t offset, uint8_t data)
{
	if (!m_protect)
		m_msar[offset] = data;
}

// the warm-up timer is not emulated, so it always reads as finished
uint8_t tmp91c219_device::syscr_r(offs_t offset)
{
	return (offset == 0) ? (m_syscr[0] & ~0x04) : m_syscr[offset];
}

void tmp91c219_device::syscr_w(offs_t offset, uint8_t data)
{
	if (m_protect)
		return;

	m_syscr[offset] = data;
	if (offset == 1)
	{
		unsigned const gear = data & 0x07;
		if (gear > 4)
			LOGUNEMULATED("%s: reserved clock gear %d\n", machine().describe_context(), gear);
		else
			set_clock_scale(1.0 / (1 << gear));
	}
	if (offset == 2 && BIT(data, 2, 2) != 3)
		LOGUNEMULATED("%s: HALT mode %d not emulated\n", machine().describe_context(), BIT(data, 2, 2));
}

uint8_t tmp91c219_device::emccr0_r()
{
	return (m_emccr0 & 0x7f) | (m_protect ? 0x80 : 0x00);
}

void tmp91c219_device::emccr0_w(uint8_t data)
{
	if (!m_protect)
		m_emccr0 = data & 0x7f;
}

void tmp91c219_device::emccr1_w(uint8_t data)
{
	m_protect = (data != 0x1f);
}


//**************************************************************************
//  TIMERS
//**************************************************************************

// The prescalers count fFPH, two to a state. Their input is fFPH, or fc/16 when
// SYSCR0<PRCK> selects it, and they tap off it at /8 (phiT1), /32 (phiT4),
// /128 (phiT16) and /2048 (phiT256). This returns log2 of the input's period in fFPH.
int tmp91c219_device::prescaler_shift() const
{
	return (BIT(m_syscr[0], 0, 2) == 2) ? (4 - std::min(m_syscr[1] & 0x07, 4)) : 0;
}

uint32_t tmp91c219_device::prescaler_ticks(uint32_t old_pre, uint32_t new_pre, unsigned divide_log2) const
{
	unsigned const shift = prescaler_shift() + divide_log2;
	return (new_pre >> shift) - (old_pre >> shift);
}

template <unsigned Pair>
uint8_t tmp91c219_device::tarun_r()
{
	return m_ta_run[Pair];
}

template <unsigned Pair>
void tmp91c219_device::tarun_w(uint8_t data)
{
	m_ta_run[Pair] = data & 0x8f;
	if (!BIT(data, 0))
		m_ta_uc[Pair * 2] = 0;
	if (!BIT(data, 1))
		m_ta_uc[Pair * 2 + 1] = 0;
	if (!BIT(data, 2))
		m_ta_pre[Pair] = 0;
}

template <unsigned Timer>
void tmp91c219_device::tareg_w(uint8_t data)
{
	m_ta_reg[Timer] = data;
}

template <unsigned Pair>
uint8_t tmp91c219_device::tamod_r()
{
	return m_ta_mod[Pair];
}

template <unsigned Pair>
void tmp91c219_device::tamod_w(uint8_t data)
{
	m_ta_mod[Pair] = data;
	if (BIT(data, 7))
		LOGUNEMULATED("%s: TMRA%d%d %s mode not emulated\n", machine().describe_context(), Pair * 2, Pair * 2 + 1, BIT(data, 6) ? "PWM" : "PPG");
}

template <unsigned Pair>
uint8_t tmp91c219_device::taffcr_r()
{
	return m_ta_ffcr[Pair] | 0xf0;
}

template <unsigned Pair>
void tmp91c219_device::taffcr_w(uint8_t data)
{
	m_ta_ffcr[Pair] = (data & 0x03) | 0x0c;
}

// count one pair of 8-bit timers: the even timer's clock, then the odd timer's
void tmp91c219_device::ta_count(unsigned pair, unsigned even_ticks, unsigned odd_ticks)
{
	unsigned const even = pair * 2, odd = pair * 2 + 1;
	uint8_t const run = m_ta_run[pair], mod = m_ta_mod[pair];

	switch (BIT(mod, 6, 2))
	{
	case 0: // two 8-bit interval timers
	{
		unsigned matches = 0;
		if (BIT(run, 0))
		{
			for (; even_ticks; even_ticks--)
			{
				if (++m_ta_uc[even] == m_ta_reg[even])
				{
					m_ta_uc[even] = 0;
					set_int_flag(ta_int_reg[pair], 0x08);
					matches++;
				}
			}
		}
		if (BIT(run, 1))
		{
			if (BIT(mod, 2, 2) == 0)
				odd_ticks = matches;
			for (; odd_ticks; odd_ticks--)
			{
				if (++m_ta_uc[odd] == m_ta_reg[odd])
				{
					m_ta_uc[odd] = 0;
					set_int_flag(ta_int_reg[pair], 0x80);
				}
			}
		}
		break;
	}

	case 1: // one 16-bit interval timer, the odd timer counting the even timer's overflows
		if (BIT(run, 0))
		{
			for (; even_ticks; even_ticks--)
			{
				if (++m_ta_uc[even] == 0 && BIT(run, 1))
					m_ta_uc[odd]++;
				if (m_ta_uc[even] == m_ta_reg[even] && m_ta_uc[odd] == m_ta_reg[odd])
				{
					m_ta_uc[even] = m_ta_uc[odd] = 0;
					set_int_flag(ta_int_reg[pair], 0x80);
				}
			}
		}
		break;

	default: // PPG and PWM, not emulated
		break;
	}
}

uint8_t tmp91c219_device::tb0run_r()
{
	return m_tb0_run;
}

void tmp91c219_device::tb0run_w(uint8_t data)
{
	m_tb0_run = data & 0x8d;
	if (!BIT(data, 0))
		m_tb0_uc = 0;
	if (!BIT(data, 2))
		m_tb0_pre = 0;
}

uint8_t tmp91c219_device::tb0mod_r()
{
	return m_tb0_mod | 0x20;
}

// writing 0 to TB0CPOI captures the up-counter into TB0CP0
void tmp91c219_device::tb0mod_w(uint8_t data)
{
	if (!BIT(data, 5))
		tb0_capture(0);
	m_tb0_mod = data | 0x20;
}

uint8_t tmp91c219_device::tb0ffcr_r()
{
	return m_tb0_ffcr | 0xc3;
}

void tmp91c219_device::tb0ffcr_w(uint8_t data)
{
	m_tb0_ffcr = data & 0x3c;
}

void tmp91c219_device::tb0rg_w(offs_t offset, uint8_t data)
{
	uint16_t &reg = m_tb0_rg[offset >> 1];
	if (BIT(offset, 0))
		reg = (reg & 0x00ff) | (data << 8);
	else
		reg = (reg & 0xff00) | data;
}

uint8_t tmp91c219_device::tb0cp_r(offs_t offset)
{
	uint16_t const cp = m_tb0_cp[offset >> 1];
	return BIT(offset, 0) ? (cp >> 8) : (cp & 0xff);
}

void tmp91c219_device::tb0_capture(unsigned reg)
{
	m_tb0_cp[reg] = m_tb0_uc;
}

void tmp91c219_device::tb0_count(unsigned ticks)
{
	if (!BIT(m_tb0_run, 0))
		return;

	for (; ticks; ticks--)
	{
		if (++m_tb0_uc == 0)
			set_int_flag(INTETB0V, 0x08);
		if (m_tb0_uc == m_tb0_rg[0])
			set_int_flag(INTETB0, 0x08);
		if (m_tb0_uc == m_tb0_rg[1])
		{
			set_int_flag(INTETB0, 0x80);
			if (BIT(m_tb0_mod, 2))
				m_tb0_uc = 0;
		}
	}
}

void tmp91c219_device::tb0in0_w(int state)
{
	bool const rising = !m_tb0_in[0] && state;
	bool const falling = m_tb0_in[0] && !state;
	m_tb0_in[0] = state;

	if (rising && BIT(m_tb0_mod, 0, 2) == 0)
		tb0_count(1);

	switch (BIT(m_tb0_mod, 3, 2))
	{
	case 1:
	case 2:
		if (rising)
			tb0_capture(0);
		else if (falling && BIT(m_tb0_mod, 3, 2) == 2)
			tb0_capture(1);
		break;
	case 3:
		LOGUNEMULATED("%s: TMRB0 capture by TA1OUT not emulated\n", machine().describe_context());
		break;
	}
}

void tmp91c219_device::tb0in1_w(int state)
{
	bool const rising = !m_tb0_in[1] && state;
	m_tb0_in[1] = state;

	if (rising && BIT(m_tb0_mod, 3, 2) == 1)
		tb0_capture(1);
}

void tmp91c219_device::tlcs900_handle_timers()
{
	uint32_t const fph = m_cycles * 2;

	for (unsigned pair = 0; pair < 3; pair++)
	{
		if (!BIT(m_ta_run[pair], 2))
			continue;

		uint32_t const old_pre = m_ta_pre[pair];
		uint32_t const new_pre = old_pre + fph;
		uint8_t const mod = m_ta_mod[pair];

		static constexpr int even_divide[4] = { -1, 3, 5, 7 };   // TAxIN pin, phiT1, phiT4, phiT16
		static constexpr int odd_divide[4] = { -1, 3, 7, 11 };   // even timer's match, phiT1, phiT16, phiT256
		int const even = even_divide[BIT(mod, 0, 2)];
		int const odd = odd_divide[BIT(mod, 2, 2)];
		unsigned const even_ticks = (even < 0) ? 0 : prescaler_ticks(old_pre, new_pre, even);
		unsigned const odd_ticks = (odd < 0) ? 0 : prescaler_ticks(old_pre, new_pre, odd);
		ta_count(pair, even_ticks, odd_ticks);

		// every period is a power of two below 2^16, so wrapping here loses no ticks
		m_ta_pre[pair] = new_pre & 0x3fffffff;
	}

	if (BIT(m_tb0_run, 2))
	{
		uint32_t const old_pre = m_tb0_pre;
		uint32_t const new_pre = old_pre + fph;

		static constexpr int divide[4] = { -1, 3, 5, 7 };   // TB0IN0 pin, phiT1, phiT4, phiT16
		int const div = divide[BIT(m_tb0_mod, 0, 2)];
		if (div >= 0)
			tb0_count(prescaler_ticks(old_pre, new_pre, div));

		m_tb0_pre = new_pre & 0x3fffffff;
	}

	// the watchdog overflows after 2^15, 2^17, 2^19 or 2^21 states
	if (m_wd_enabled)
	{
		m_wd_count += m_cycles;
		if (m_wd_count >= (1U << (15 + 2 * BIT(m_wd_mod, 5, 2))))
		{
			m_wd_count = 0;
			m_intwd_pending = true;
			m_check_irqs = 1;
			if (BIT(m_wd_mod, 1))
				pulse_input_line(INPUT_LINE_RESET, attotime::zero);
		}
	}
}

uint8_t tmp91c219_device::wdmod_r()
{
	return m_wd_mod;
}

void tmp91c219_device::wdmod_w(uint8_t data)
{
	m_wd_mod = data & 0xe6;
	if (BIT(data, 7))
		m_wd_enabled = true;
}

// B1 disables the watchdog once WDTE is clear; 4E clears it
void tmp91c219_device::wdcr_w(uint8_t data)
{
	if (data == 0x4e)
		m_wd_count = 0;
	else if (data == 0xb1 && !BIT(m_wd_mod, 7))
		m_wd_enabled = false;
}


//**************************************************************************
//  SERIAL CHANNEL 0
//**************************************************************************

void tmp91c219_device::rx_byte(uint8_t data)
{
	if (!BIT(m_sc0_mod0, 5))
		return;

	if (m_sc0_rx_full)
		m_sc0_cr |= 0x10;
	m_sc0_rx = data;
	m_sc0_rx_full = true;
	set_int_flag(INTES0, 0x08);
}

// in I/O interface mode with SCLK0 an output (IOC clear), the chip clocks a
// byte out when there is one to send, otherwise one in if receiving is enabled
// and the last one has been read; either takes no time here
bool tmp91c219_device::sc0_clock_output() const
{
	return BIT(m_sc0_mod0, 2, 2) == 0 && !BIT(m_sc0_cr, 0);
}

void tmp91c219_device::sc0_clock()
{
	if (m_sc0_tx_full)
	{
		m_sc0_tx_full = false;
		m_tx_byte_cb(m_sc0_tx);
		set_int_flag(INTES0, 0x80);
	}
	else if (BIT(m_sc0_mod0, 5) && !m_sc0_rx_full)
	{
		rx_byte(m_rx_clocked_cb());
	}
}

uint8_t tmp91c219_device::sc0buf_r()
{
	uint8_t const data = m_sc0_rx;
	if (!machine().side_effects_disabled())
	{
		m_sc0_rx_full = false;
		m_int_reg[INTES0] &= ~0x08;
		if (sc0_clock_output())
			sc0_clock();
	}
	return data;
}

// in I/O interface mode with SCLK0 an input the byte waits for the clock,
// which the program here always gives by switching SCLK0 to an output
void tmp91c219_device::sc0buf_w(uint8_t data)
{
	m_sc0_tx = data;
	m_sc0_tx_full = true;
	if (BIT(m_sc0_mod0, 2, 2) != 0 || sc0_clock_output())
		sc0_clock();
}

// the error flags clear when read
uint8_t tmp91c219_device::sc0cr_r()
{
	uint8_t const data = m_sc0_cr;
	if (!machine().side_effects_disabled())
		m_sc0_cr &= ~0x1c;
	return data;
}

void tmp91c219_device::sc0cr_w(uint8_t data)
{
	bool const was_output = sc0_clock_output();
	m_sc0_cr = (m_sc0_cr & 0x9c) | (data & 0x63);
	if (!was_output && sc0_clock_output())
		sc0_clock();
}

uint8_t tmp91c219_device::sc0mod0_r()
{
	return m_sc0_mod0;
}

void tmp91c219_device::sc0mod0_w(uint8_t data)
{
	m_sc0_mod0 = data;
}

uint8_t tmp91c219_device::br0cr_r()
{
	return m_br0_cr;
}

void tmp91c219_device::br0cr_w(uint8_t data)
{
	m_br0_cr = data & 0x7f;
}

uint8_t tmp91c219_device::br0add_r()
{
	return m_br0_add;
}

void tmp91c219_device::br0add_w(uint8_t data)
{
	m_br0_add = data & 0x0f;
}

uint8_t tmp91c219_device::sc0mod1_r()
{
	return m_sc0_mod1;
}

void tmp91c219_device::sc0mod1_w(uint8_t data)
{
	m_sc0_mod1 = data & 0xc0;
}


//**************************************************************************
//  A/D CONVERTER
//**************************************************************************

// the scan modes convert AN0 up to the channel in ADMOD1<ADCH>
uint8_t tmp91c219_device::ad_channel_count() const
{
	return (m_ad_mod1 & 0x03) + 1;
}

void tmp91c219_device::ad_start()
{
	m_ad_mod0 = (m_ad_mod0 & ~0x80) | 0x40;
	m_ad_next = BIT(m_ad_mod0, 1) ? 0 : (m_ad_mod1 & 0x03);
	m_ad_cycles_left = AD_CONVERSION_STATES;
}

uint8_t tmp91c219_device::adreg_r(offs_t offset)
{
	unsigned const channel = offset >> 1;
	if (!machine().side_effects_disabled())
	{
		m_ad_stored &= ~(1 << channel);
		m_ad_mod0 &= ~0x80;
	}
	if (BIT(offset, 0))
		return m_ad_result[channel] >> 2;
	return ((m_ad_result[channel] & 0x03) << 6) | 0x3e | BIT(m_ad_stored, channel);
}

uint8_t tmp91c219_device::admod0_r()
{
	return m_ad_mod0 & 0xce;
}

void tmp91c219_device::admod0_w(uint8_t data)
{
	m_ad_mod0 = (m_ad_mod0 & 0xc0) | (data & 0x0e);
	if (BIT(data, 0))
		ad_start();
}

uint8_t tmp91c219_device::admod1_r()
{
	return m_ad_mod1;
}

void tmp91c219_device::admod1_w(uint8_t data)
{
	m_ad_mod1 = data & 0xd7;
	if (BIT(data, 4))
		LOGUNEMULATED("%s: A/D start by ADTRG not emulated\n", machine().describe_context());
}

void tmp91c219_device::tlcs900_handle_ad()
{
	if (m_ad_cycles_left <= 0)
		return;

	m_ad_cycles_left -= m_cycles;
	if (m_ad_cycles_left > 0)
		return;

	unsigned const channel = m_ad_next;
	m_ad_result[channel] = m_an_read[channel](0) & 0x3ff;
	m_ad_stored |= 1 << channel;

	bool const scan = BIT(m_ad_mod0, 1);
	if (scan && channel + 1 < ad_channel_count())
	{
		m_ad_next = channel + 1;
		m_ad_cycles_left = AD_CONVERSION_STATES;
		return;
	}

	// a conversion, or a scan, is complete
	m_ad_mod0 |= 0x80;
	bool interrupt = true;
	if (BIT(m_ad_mod0, 2))
	{
		// repeat mode: in channel fixed mode ITM0 asks for an interrupt every fourth conversion
		if (!scan && BIT(m_ad_mod0, 3))
			interrupt = (++m_ad_count & 0x03) == 0;
		m_ad_next = scan ? 0 : (m_ad_mod1 & 0x03);
		m_ad_cycles_left = AD_CONVERSION_STATES;
	}
	else
	{
		m_ad_mod0 &= ~0x40;
	}

	if (interrupt)
		set_int_flag(INTE0AD, 0x80);
}


//**************************************************************************
//  EXTERNAL INTERRUPTS AND INPUT LINES
//**************************************************************************

// INT0-INT5 follow the pin level. In edge mode IIMC's EDGE bit picks the rising or
// falling edge; in level mode it picks the high or low level.
void tmp91c219_device::ext_int(int line, uint8_t reg, uint8_t flag, int level_bit, int edge_bit, uint8_t iimc, bool enabled, int state)
{
	bool const active_low = BIT(iimc, edge_bit);
	bool const was_active = (m_level[line] == ASSERT_LINE) != active_low;
	bool const active = (state == ASSERT_LINE) != active_low;
	m_level[line] = state;

	if (!enabled)
		return;

	if (BIT(iimc, level_bit))
	{
		if (active)
			set_int_flag(reg, flag);
		else
			m_int_reg[reg] &= ~flag;
	}
	else if (active && !was_active)
	{
		set_int_flag(reg, flag);
	}
}

void tmp91c219_device::execute_set_input(int inputnum, int state)
{
	switch (inputnum)
	{
	case INPUT_LINE_NMI:
	case TLCS900_NMI:
		// asserting the line is the pin's falling edge; NMIREE adds the rising edge
		if ((m_level[TLCS900_NMI] == CLEAR_LINE && state == ASSERT_LINE) ||
				(BIT(m_iimc[0], 0) && m_level[TLCS900_NMI] == ASSERT_LINE && state == CLEAR_LINE))
		{
			m_nmi_state = ASSERT_LINE;
			m_check_irqs = 1;
		}
		m_level[TLCS900_NMI] = state;
		break;

	case TLCS900_INT0:
		ext_int(inputnum, INTE0AD, 0x08, 1, 2, m_iimc[0], BIT(m_port_function[PORT_5], 6), state);
		break;

	case TLCS900_INT1:
		ext_int(inputnum, INTE12, 0x08, 3, 4, m_iimc[0], BIT(m_port_function[PORT_7], 0), state);
		break;

	case TLCS900_INT2:
		ext_int(inputnum, INTE12, 0x80, 5, 6, m_iimc[0], BIT(m_port_function[PORT_7], 7), state);
		break;

	case TLCS900_INT3:
		ext_int(inputnum, INTE34, 0x08, 1, 2, m_iimc[1], BIT(m_port_function[PORT_7], 3), state);
		break;

	case TLCS900_INT4:
		ext_int(inputnum, INTE34, 0x80, 3, 4, m_iimc[1], BIT(m_port_function[PORT_7], 5), state);
		break;

	case TLCS900_INT5:
		ext_int(inputnum, INTE5, 0x08, 5, 6, m_iimc[1], BIT(m_port_function[PORT_9], 0), state);
		break;

	case TLCS900_TIO: // TA0IN, an external clock for TMRA0
		if (m_level[TLCS900_TIO] == CLEAR_LINE && state == ASSERT_LINE && BIT(m_ta_mod[0], 0, 2) == 0)
			ta_count(0, 1, 0);
		m_level[TLCS900_TIO] = state;
		break;
	}
}


//**************************************************************************
//  INTERRUPT AND MICRO DMA PROCESSING
//**************************************************************************

// non-maskable interrupts and those taken at level 7 leave IFF at 7; the rest set it one above their level
void tmp91c219_device::take_interrupt(int irq)
{
	uint8_t vector;
	int level;
	if (irq < 0)
	{
		vector = (irq == -1) ? 0x20 : 0x24;
		level = 7;
	}
	else
	{
		auto const &entry = irq_vector_map[irq];
		vector = entry.vector;
		level = std::min<int>(BIT(m_int_reg[entry.reg], (entry.iff == 0x80) ? 4 : 0, 3) + 1, 7);
		m_int_reg[entry.reg] &= ~entry.iff;

		// in level mode an external interrupt's flag follows the pin
		static constexpr uint8_t level_bit[6] = { 1, 3, 5, 1, 3, 5 };
		static constexpr uint8_t edge_bit[6] = { 2, 4, 6, 2, 4, 6 };
		static constexpr int line[6] = { TLCS900_INT0, TLCS900_INT1, TLCS900_INT2, TLCS900_INT3, TLCS900_INT4, TLCS900_INT5 };
		if (irq - IRQ_INT0 < 6)
		{
			unsigned const n = irq - IRQ_INT0;
			uint8_t const iimc = m_iimc[n / 3];
			if (BIT(iimc, level_bit[n]) && ((m_level[line[n]] == ASSERT_LINE) != BIT(iimc, edge_bit[n])))
				m_int_reg[entry.reg] |= entry.iff;
		}
	}

	tlcs900_intnest_accept();

	m_xssp.d -= 4;
	WRMEML(m_xssp.d, m_pc.d);
	m_xssp.d -= 2;
	WRMEMW(m_xssp.d, m_sr.w.l);

	m_sr.b.h = (m_sr.b.h & 0x8f) | (level << 4);

	offs_t const base = (vector >= 0x28) ? ((m_mvec[1] << 16) | (m_mvec[0] << 8)) : 0xffff00;
	m_pc.d = RDMEML(base | vector) & 0xffffff;
	m_cycles += 18;
	m_prefetch_clear = true;
	m_halted = 0;
}

void tmp91c219_device::tlcs900_check_irqs()
{
	if (m_nmi_state == ASSERT_LINE)
	{
		m_nmi_state = CLEAR_LINE;
		take_interrupt(-1);
		return;
	}

	if (m_intwd_pending)
	{
		m_intwd_pending = false;
		take_interrupt(-2);
		return;
	}

	// the highest level wins, then the lowest vector; requests that start micro DMA are left to it
	int irq = -1;
	int best = 0;
	int const mask = BIT(m_sr.b.h, 4, 3);
	for (int i = 0; i < int(std::size(irq_vector_map)); i++)
	{
		auto const &entry = irq_vector_map[i];
		if (!(m_int_reg[entry.reg] & entry.iff))
			continue;

		bool dma = false;
		for (uint8_t v : m_dma_vector)
			dma = dma || (v && v == entry.vector / 4);
		if (dma)
			continue;

		int const level = BIT(m_int_reg[entry.reg], (entry.iff == 0x80) ? 4 : 0, 3);
		if (level == 0 || level == 7 || level < mask)
			continue;
		if (level > best)
		{
			best = level;
			irq = i;
		}
	}

	if (irq >= 0)
		take_interrupt(irq);
}

// one transfer for a channel; returns the states it took, or 0 if nothing was done
int tmp91c219_device::process_micro_dma(unsigned channel)
{
	uint32_t &src = m_dmas[channel].d;
	uint32_t &dst = m_dmad[channel].d;
	uint8_t const mode = m_dmam[channel].b.l & 0x1f;
	unsigned const size = 1 << (mode & 0x03);

	if (mode == 0x14)
	{
		src++;
	}
	else if ((mode & 0x03) == 3 || mode > 0x14)
	{
		LOGUNEMULATED("%s: micro DMA channel %d undefined mode %02X\n", machine().describe_context(), channel, mode);
		return 0;
	}
	else
	{
		switch (size)
		{
		case 1: WRMEM(dst, RDMEM(src)); break;
		case 2: WRMEMW(dst, RDMEMW(src)); break;
		case 4: WRMEML(dst, RDMEML(src)); break;
		}
		switch (BIT(mode, 2, 3))
		{
		case 0: dst += size; break;
		case 1: dst -= size; break;
		case 2: src += size; break;
		case 3: src -= size; break;
		case 4: break;
		}
	}

	int const states = (mode == 0x14) ? 5 : (size == 1) ? 8 : 12;
	m_cycles += states;

	if (--m_dmac[channel].w.l == 0)
	{
		m_dma_vector[channel] = 0;
		set_int_flag((channel < 2) ? INTETC01 : INTETC23, BIT(channel, 0) ? 0x80 : 0x08);
	}
	return states;
}

// micro DMA runs at level 6, so it waits while IFF is 7
void tmp91c219_device::tlcs900_check_hdma()
{
	if (BIT(m_sr.b.h, 4, 3) == 7)
		return;

	for (unsigned channel = 0; channel < 4; channel++)
	{
		uint8_t const vector = m_dma_vector[channel];
		if (!vector)
			continue;

		for (auto const &entry : irq_vector_map)
		{
			if (entry.vector / 4 != vector || !(m_int_reg[entry.reg] & entry.iff))
				continue;

			m_int_reg[entry.reg] &= ~entry.iff;
			do
			{
				if (!process_micro_dma(channel))
					break;
			}
			while (BIT(m_dmab, channel) && m_dma_vector[channel]);
			return;
		}
	}
}


//**************************************************************************
//  DISASSEMBLER
//**************************************************************************

static std::pair<u16, char const *> const tmp91c219_syms[] = {
	{ 0x01, "P1" }, { 0x04, "P1CR" }, { 0x06, "P2" }, { 0x09, "P2FC" },
	{ 0x0d, "P5" }, { 0x10, "P5CR" }, { 0x11, "P5FC" },
	{ 0x12, "P6" }, { 0x13, "P7" }, { 0x15, "P6FC" }, { 0x16, "P7CR" }, { 0x17, "P7FC" },
	{ 0x18, "P8" }, { 0x19, "P9" }, { 0x1a, "P8CR" }, { 0x1b, "P8FC" }, { 0x1c, "P9CR" }, { 0x1d, "P9FC" },
	{ 0x1e, "PA" }, { 0x2f, "ODE" }, { 0x7d, "PZ" }, { 0x7e, "PZCR" }, { 0x7f, "PZFC" },
	{ 0x80, "DMA0V" }, { 0x81, "DMA1V" }, { 0x82, "DMA2V" }, { 0x83, "DMA3V" },
	{ 0x88, "INTCLR" }, { 0x89, "DMAR" }, { 0x8a, "DMAB" }, { 0x8c, "IIMC0" }, { 0x8d, "IIMC1" },
	{ 0x90, "INTE0AD" }, { 0x91, "INTE12" }, { 0x92, "INTE34" }, { 0x93, "INTE5" },
	{ 0x95, "INTETA01" }, { 0x96, "INTETA23" }, { 0x97, "INTETA45" },
	{ 0x99, "INTETB0" }, { 0x9b, "INTETB0V" }, { 0x9c, "INTES0" },
	{ 0xa0, "INTETC01" }, { 0xa1, "INTETC23" }, { 0xae, "MVEC0" }, { 0xaf, "MVEC1" },
	{ 0xc0, "B0CS" }, { 0xc1, "B1CS" }, { 0xc2, "B2CS" }, { 0xc3, "B3CS" }, { 0xc7, "BEXCS" },
	{ 0xc8, "MSAR0" }, { 0xc9, "MAMR0" }, { 0xca, "MSAR1" }, { 0xcb, "MAMR1" },
	{ 0xcc, "MSAR2" }, { 0xcd, "MAMR2" }, { 0xce, "MSAR3" }, { 0xcf, "MAMR3" },
	{ 0xe0, "SYSCR0" }, { 0xe1, "SYSCR1" }, { 0xe2, "SYSCR2" }, { 0xe3, "EMCCR0" }, { 0xe4, "EMCCR1" },
	{ 0x100, "TA01RUN" }, { 0x102, "TA0REG" }, { 0x103, "TA1REG" }, { 0x104, "TA01MOD" }, { 0x105, "TA1FFCR" },
	{ 0x108, "TA23RUN" }, { 0x10a, "TA2REG" }, { 0x10b, "TA3REG" }, { 0x10c, "TA23MOD" }, { 0x10d, "TA3FFCR" },
	{ 0x110, "TA45RUN" }, { 0x112, "TA4REG" }, { 0x113, "TA5REG" }, { 0x114, "TA45MOD" }, { 0x115, "TA5FFCR" },
	{ 0x180, "TB0RUN" }, { 0x182, "TB0MOD" }, { 0x183, "TB0FFCR" },
	{ 0x188, "TB0RG0L" }, { 0x189, "TB0RG0H" }, { 0x18a, "TB0RG1L" }, { 0x18b, "TB0RG1H" },
	{ 0x18c, "TB0CP0L" }, { 0x18d, "TB0CP0H" }, { 0x18e, "TB0CP1L" }, { 0x18f, "TB0CP1H" },
	{ 0x200, "SC0BUF" }, { 0x201, "SC0CR" }, { 0x202, "SC0MOD0" }, { 0x203, "BR0CR" }, { 0x204, "BR0ADD" }, { 0x205, "SC0MOD1" },
	{ 0x2a0, "ADREG04L" }, { 0x2a1, "ADREG04H" }, { 0x2a2, "ADREG15L" }, { 0x2a3, "ADREG15H" },
	{ 0x2a4, "ADREG26L" }, { 0x2a5, "ADREG26H" }, { 0x2a6, "ADREG37L" }, { 0x2a7, "ADREG37H" },
	{ 0x2b0, "ADMOD0" }, { 0x2b1, "ADMOD1" },
	{ 0x300, "WDMOD" }, { 0x301, "WDCR" }
};

static tlcs900_disassembler::cr_sym const tmp91c219_cr_syms[] = {
	{ 8,  0x22, "DMAM0" }, { 8,  0x26, "DMAM1" }, { 8,  0x2a, "DMAM2" }, { 8,  0x2e, "DMAM3" },
	{ 16, 0x20, "DMAC0" }, { 16, 0x24, "DMAC1" }, { 16, 0x28, "DMAC2" }, { 16, 0x2c, "DMAC3" },
	{ 32, 0x00, "DMAS0" }, { 32, 0x04, "DMAS1" }, { 32, 0x08, "DMAS2" }, { 32, 0x0c, "DMAS3" },
	{ 32, 0x10, "DMAD0" }, { 32, 0x14, "DMAD1" }, { 32, 0x18, "DMAD2" }, { 32, 0x1c, "DMAD3" },
};

std::unique_ptr<util::disasm_interface> tmp91c219_device::create_disassembler()
{
	return std::make_unique<tlcs900_disassembler>(tmp91c219_syms, tmp91c219_cr_syms);
}
