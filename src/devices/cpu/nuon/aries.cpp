// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2 (Motorola MMP-L3C)

    The MPEs see one 32-bit byte address space, but each part of it is
    reached through one of two buses:

      Address            Main  Other  Contents
      20000000-2fffffff   x     x     MPE local memory, 8 Mbytes per MPE
                                      (MPE n at 20000000 + n * 00800000)
      40000000-7fffffff   x           Main Bus SDRAM (media memory)
      80000000-8fffffff         x     System Bus SDRAM
      90000000-9fffffff         x     System Bus ROM / SRAM 0
      a0000000-afffffff         x     System Bus ROM / SRAM 1
      f0000000-f0ffffff         x     ROM bus (boot flash)
      fff00000-ffffffff         x     Other Bus IO

    What is fitted in the SDRAM, ROM and SRAM areas depends on the board;
    the driver maps it.  The MPEs run at half the input clock (54 MHz from
    a 108 MHz crystal).  Aries 1 and 2 give MPE 0 8K of data RAM, 8K of
    instruction RAM and a 16K data ROM, and MPEs 1-3 4K of each; MPEs 0 and
    3 have cache tag RAM.

    Revisions: Oz (MMP-L3A) was the prototype, Aries 1 (MMP-L3B) the
    first production chip and Aries 2 (MMP-L3C) its successor, with
    System Bus SDRAM, 4-bank Main Bus SDRAM, a separable I2C slave and a
    list of fixes.  Players also carry metal revisions such as Aries 2.1,
    which VM Labs' manual does not describe.  Aries 3 is a different chip:
    a PLL from 27 MHz, MPEs at 54 or 108 MHz, much more MPE RAM in place
    of the data ROM, a second audio PLL, two more I2S outputs, two serial
    ports and a glueless ROM bus.  It would be its own device type,
    sharing the MPEs.

    TODO:
    - the Communication Bus units: video output (id 65) beyond its
      counters, video input (66), audio (67) beyond its main DMA output,
      debug (68) beyond the MCU's soft reset, miscellaneous IO (69) beyond
      its timers and GPIO pins 0-15, ROM bus (70), DMA controller (71)
      beyond the video channels and the motion compensation unit, and
      external host (72); bus arbitration and latency
    - what the Other Bus IO area holds
    - the boot: MPE 0 starts in its instruction ROM and the others halted
      (configa's reset field on an N501); what sets the top bits of
      mpectl that MPE 0's boot loader tests is not known
    - the version number, 02 for Aries 2, in the top byte of the host
      interrupt control register
    - the Aries 2 bugs that software can see (VM Labs' MMP-L3C bug list)
*/

#include "emu.h"
#include "aries.h"

#define LOG_UNMAPPED (1U << 1)
#define LOG_COMM     (1U << 2)

#define VERBOSE 0
#include "logmacro.h"

#define LOGUNMAPPED(...) LOGMASKED(LOG_UNMAPPED, __VA_ARGS__)
#define LOGCOMM(...)     LOGMASKED(LOG_COMM, __VA_ARGS__)

namespace {

// Communication Bus IDs: MPEs use their number; the other units have
// fixed ones
enum : u8
{
	COMM_VIDEO_OUT = 0x41,
	COMM_VIDEO_IN = 0x42,
	COMM_AUDIO = 0x43,
	COMM_DEBUG = 0x44,
	COMM_MISC_IO = 0x45,
	COMM_ROM_BUS = 0x46,
	COMM_DMA = 0x47,
	COMM_HOST = 0x48,
	COMM_BDU = 0x49,
	COMM_CODED_DATA = 0x4a,
	COMM_SERIAL_BUS = 0x4b
};

// miscellaneous IO registers
enum : u32
{
	MISC_TIMER_PRESCALE = 0x000,
	MISC_TIMER0 = 0x001,
	MISC_TIMER1 = 0x002,
	MISC_TIMER2 = 0x003,
	MISC_GPIO_CTRL0 = 0x020, // pins 0-7, and 8-15 in the next
	MISC_GPIO_AT0 = 0x028,
	MISC_CTRL = 0x200
};

// debug controller registers
enum : u32
{
	DEBUG_CTRL = 0x000
};

} // anonymous namespace


DEFINE_DEVICE_TYPE(NUON_ARIES2, nuon_aries2_device, "nuon_aries2", "VM Labs NUON Aries 2 (MMP-L3C)")

ROM_START(nuon_aries2)
	// tables for MPE 0: reciprocal at 0000, sine at 0200, reciprocal square
	// root at 0604, AC-3 at 0940, MPEG audio at 2ff0
	ROM_REGION32_BE(0x4000, "mpe0_dtrom", 0)
	ROM_LOAD("mpe0_dtrom.bin", 0x0000, 0x4000, CRC(2faf1c47) SHA1(9348633ce32fbbe2f2691722b4e0b3e548a4ce8c))

	// boot loader for MPE 0: with mpectl's top four bits clear it jumps to
	// the flash at f0000000, otherwise it copies data ROM 0000-093f into
	// instruction RAM and runs it
	ROM_REGION32_BE(0x80, "mpe0_irom", 0)
	ROM_LOAD("mpe0_irom.bin", 0x00, 0x80, CRC(2a906ed2) SHA1(513439918a1bafaaedb4aebff547cf8b3f9e2910))
ROM_END

nuon_aries2_device::nuon_aries2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, NUON_ARIES2, tag, owner, clock)
	, device_memory_interface(mconfig, *this)
	, device_sound_interface(mconfig, *this)
	, m_main_bus_config("main_bus", ENDIANNESS_BIG, 32, 32, 0, address_map_constructor(FUNC(nuon_aries2_device::main_bus_map), this))
	, m_other_bus_config("other_bus", ENDIANNESS_BIG, 32, 32, 0, address_map_constructor(FUNC(nuon_aries2_device::other_bus_map), this))
	, m_mpe(*this, "mpe%u", 0U)
	, m_ctrl_exchange(*this)
	, m_ctrl_reset(*this)
	, m_spb_scl(*this)
	, m_spb_sda(*this)
	, m_spb_sda_in(*this, 1)
	, m_gpio_out(*this)
	, m_audio_clock(0)
{
}

const tiny_rom_entry *nuon_aries2_device::device_rom_region() const
{
	return ROM_NAME(nuon_aries2);
}

device_memory_interface::space_config_vector nuon_aries2_device::memory_space_config() const
{
	return space_config_vector{
		std::make_pair(AS_MAIN_BUS, &m_main_bus_config),
		std::make_pair(AS_OTHER_BUS, &m_other_bus_config) };
}

void nuon_aries2_device::device_add_mconfig(machine_config &config)
{
	for (int i = 0; i < 4; i++)
	{
		NUON_MPE(config, m_mpe[i], DERIVED_CLOCK(1, 2));
		m_mpe[i]->set_number(i);
		m_mpe[i]->set_comm_send(*this, FUNC(nuon_aries2_device::comm_send));
		m_mpe[i]->set_dma_request(*this, FUNC(nuon_aries2_device::dma_request));
		m_mpe[i]->set_bus_read(*this, FUNC(nuon_aries2_device::bus_read));
		m_mpe[i]->set_bus_write(*this, FUNC(nuon_aries2_device::bus_write));
		m_mpe[i]->set_display_fetching(*this, FUNC(nuon_aries2_device::display_fetching));
		m_mpe[i]->set_display_hold(*this, FUNC(nuon_aries2_device::display_hold));
		m_mpe[i]->set_sdram_fill(*this, FUNC(nuon_aries2_device::sdram_fill));
	}
	for (int i = 1; i < 3; i++)
	{
		m_mpe[i]->set_unit_read(*this, FUNC(nuon_aries2_device::unit_read));
		m_mpe[i]->set_unit_write(*this, FUNC(nuon_aries2_device::unit_write));
	}

	m_mpe[0]->set_memory(0x2000, 0x2000, 0x400);
	m_mpe[0]->set_data_rom("^mpe0_dtrom", 0x4000);
	m_mpe[0]->set_instruction_rom("^mpe0_irom", 0x80);
	m_mpe[1]->set_memory(0x1000, 0x1000, 0);
	m_mpe[2]->set_memory(0x1000, 0x1000, 0);
	m_mpe[3]->set_memory(0x1000, 0x1000, 0x200);
}

void nuon_aries2_device::main_bus_map(address_map &map)
{
	map(0x20000000, 0x21ffffff).rw(FUNC(nuon_aries2_device::mpe_r), FUNC(nuon_aries2_device::mpe_w));
}

void nuon_aries2_device::other_bus_map(address_map &map)
{
	map(0x20000000, 0x21ffffff).rw(FUNC(nuon_aries2_device::mpe_r), FUNC(nuon_aries2_device::mpe_w));
	map(0xfff00000, 0xffffffff).rw(FUNC(nuon_aries2_device::other_io_r), FUNC(nuon_aries2_device::other_io_w));
}

void nuon_aries2_device::device_start()
{
	save_item(NAME(m_main_bus_free));
	save_item(NAME(m_sdram_start));
	save_item(NAME(m_sdram_done));
	save_item(NAME(m_sdram_part));
	save_item(NAME(m_sdram_mpe));
	save_item(NAME(m_sdram_other_bus));
	save_item(NAME(m_sdram_fill_end));
	save_item(NAME(m_other_bus_free));
	save_item(NAME(m_io));
	save_item(NAME(m_io_packed));
	save_item(NAME(m_dmac));
	save_item(NAME(m_dmac_channel));
	save_item(NAME(m_field_start));
	save_item(NAME(m_field_fetched));

	for (auto &t : m_system_timer)
		t = timer_alloc(FUNC(nuon_aries2_device::system_timer), this);
	m_video_beam = timer_alloc(FUNC(nuon_aries2_device::video_beam), this);
	m_sub_field_timer = timer_alloc(FUNC(nuon_aries2_device::sub_field_end), this);
	m_sub_picture.allocate(720, 576);

	m_ctrl_exchange.resolve();
	m_ctrl_reset.resolve();
	cdi_start();
	spb_start();
	audio_start();
	bdu_start();
	mcu_start();

	m_ctrl_timer = timer_alloc(FUNC(nuon_aries2_device::ctrl_done), this);
	m_ctrl_forward_timer = timer_alloc(FUNC(nuon_aries2_device::ctrl_forward), this);
	save_item(NAME(m_ctrl_tx));
	save_item(NAME(m_ctrl_tx_command));
	save_item(NAME(m_ctrl_tx_pending));
	save_item(NAME(m_ctrl_rx));
	save_item(NAME(m_ctrl_flags));
	save_item(NAME(m_ctrl_shared));
	save_item(NAME(m_ctrl_busy));
}

void nuon_aries2_device::device_reset()
{
	m_main_bus_free = attotime::zero;
	std::fill(std::begin(m_sdram_start), std::end(m_sdram_start), attotime::zero);
	std::fill(std::begin(m_sdram_done), std::end(m_sdram_done), attotime::zero);
	std::fill(std::begin(m_sdram_part), std::end(m_sdram_part), 0);
	std::fill(std::begin(m_sdram_mpe), std::end(m_sdram_mpe), 0);
	std::fill(std::begin(m_sdram_other_bus), std::end(m_sdram_other_bus), false);
	std::fill(std::begin(m_sdram_fill_end), std::end(m_sdram_fill_end), attotime::zero);
	std::fill(&m_io[0][0], &m_io[0][0] + IO_UNITS * IO_REGS, 0);
	std::fill(&m_io_packed[0][0], &m_io_packed[0][0] + IO_UNITS * 64, 0);
	std::fill(std::begin(m_dmac), std::end(m_dmac), 0);
	std::fill(&m_dmac_channel[0][0], &m_dmac_channel[0][0] + 4 * 16, 0);
	std::fill(&m_field_start[0][0][0], &m_field_start[0][0][0] + 2 * 2 * 2, 0);
	for (auto &t : m_system_timer)
		t->adjust(attotime::never);
	m_video_beam->adjust(attotime::never);
	// the sub-picture unit starts held in reset (subDebug_2 bit 0)
	vdg(0x348) = 1;
	m_sub_picture.fill(0xff);
	std::fill(&m_main_line_time[0][0], &m_main_line_time[0][0] + std::size(m_main_line_time) * std::size(m_main_line_time[0]), attotime::never);
	start_sub_field();
	m_field_fetched = 0;
	std::fill(std::begin(m_other_bus_free), std::end(m_other_bus_free), attotime::zero);

	m_ctrl_timer->adjust(attotime::never);
	m_ctrl_forward_timer->adjust(attotime::never);
	for (int i = 0; i < 2; i++)
	{
		m_ctrl_tx[i] = m_ctrl_rx[i] = m_ctrl_flags[i] = 0;
		m_ctrl_tx_command[i] = m_ctrl_tx_pending[i] = false;
	}
	m_ctrl_shared = 0;
	m_ctrl_busy = false;

	cdi_reset();
	spb_reset();
	audio_reset();
	bdu_reset();
	mcu_reset(true);
}

// MPE n's local memory, as the buses see it at 20000000 + n * 00800000
u32 nuon_aries2_device::mpe_r(offs_t offset, u32 mem_mask)
{
	return m_mpe[BIT(offset, 21, 2)]->space(AS_PROGRAM).read_dword(0x20000000 | ((offset & 0x1fffff) << 2), mem_mask);
}

void nuon_aries2_device::mpe_w(offs_t offset, u32 data, u32 mem_mask)
{
	m_mpe[BIT(offset, 21, 2)]->space(AS_PROGRAM).write_dword(0x20000000 | ((offset & 0x1fffff) << 2), data, mem_mask);
}

u32 nuon_aries2_device::other_io_r(offs_t offset)
{
	if (!machine().side_effects_disabled())
		LOGUNMAPPED("%s: Other Bus IO %08x read\n", machine().describe_context(), 0xfff00000 + offset * 4);
	return 0;
}

void nuon_aries2_device::other_io_w(offs_t offset, u32 data, u32 mem_mask)
{
	LOGUNMAPPED("%s: Other Bus IO %08x = %08x & %08x\n", machine().describe_context(), 0xfff00000 + offset * 4, data, mem_mask);
}

// A packet on the Communication Bus.  MPEs take it into their receive
// buffer.  The IO units take commands: the first long holds a register
// address in bits 15-0 and, in bit 31, whether to write the second long
// to it or read it; the video output unit also takes up to four 24-bit
// writes in one packet (bit 30 set, bit 31 clear).  A read is answered by
// a packet back to the sender with the register address in bits 31-16 of
// the first long and the value in the second.  A unit that cannot answer
// yet (the sender's receive buffer is full) refuses the request.  The
// DMA controller takes four commands a packet, each long one, and answers
// the first that asks for an answer (see dmac_command); other units'
// four-at-a-time writes are kept by number.
bool nuon_aries2_device::comm_send(u8 from, u8 target, const u32 *packet, u8 info)
{
	if (target < 4)
	{
		// the packet crosses the bus in five ticks: the IDs, then four longs
		attotime const sent = from < 4 ? m_mpe[from]->local_time() : machine().time();
		return m_mpe[target]->comm_receive(from, packet, info, sent + m_mpe[target]->clocks_to_attotime(5));
	}
	if (target == COMM_CODED_DATA)
		return cdi_command(from, packet, info);
	if (target == COMM_SERIAL_BUS)
		return spb_command(from, packet, info);
	if (target == COMM_BDU)
		return bdu_comm(from, packet, info);
	if (target == COMM_VIDEO_IN)
	{
		// the NUON kernel's start-up sends this unit a packet of zeros and
		// throws away whatever is in its receive buffer a few ticks later;
		// an answer arriving after that would wedge its next request, so
		// the unit (unused on players) is taken to answer nothing
		LOGCOMM("%s: packet for the video input unit: %08x %08x %08x %08x\n", machine().describe_context(),
				packet[0], packet[1], packet[2], packet[3]);
		return true;
	}
	if (target < COMM_VIDEO_OUT || target >= COMM_VIDEO_OUT + IO_UNITS)
	{
		LOGCOMM("%s: packet for unit %02x, which does not exist: %08x %08x %08x %08x\n", machine().describe_context(), target,
				packet[0], packet[1], packet[2], packet[3]);
		return true;
	}

	if (target == COMM_DMA)
	{
		bool answered = false;
		u32 answer = 0;
		for (int i = 0; i < 4; i++)
		{
			u32 result;
			if ((!answered || !BIT(packet[i], 31)) && dmac_command(packet[i], result) && !answered)
			{
				answered = true;
				answer = result;
			}
		}
		return !answered || comm_answer(from, target, answer, 0);
	}
	if (BIT(packet[0], 30, 2) == 1)
	{
		for (int i = 0; i < 4; i++)
		{
			if (target == COMM_VIDEO_OUT)
				video_out_write_mode2(packet[i]);
			else
			{
				LOGCOMM("%s: unit %02x register %02x = %06x (packed), not emulated\n", machine().describe_context(), target,
						BIT(packet[i], 24, 6), BIT(packet[i], 0, 24));
				m_io_packed[target - COMM_VIDEO_OUT][BIT(packet[i], 24, 6)] = BIT(packet[i], 0, 24);
			}
		}
		return true;
	}
	u32 const reg = BIT(packet[0], 0, 16);
	if (BIT(packet[0], 31))
	{
		io_write(target, reg, packet[1]);
		return true;
	}
	return comm_answer(from, target, reg << 16, io_read(from, target, reg));
}

// A unit's answer to an MPE.  It arrives 18 ticks after the request was
// sent: the request and the answer cross the bus, and the unit takes the
// rest (fitted to nuon-probe's time base test on an N501).
bool nuon_aries2_device::comm_answer(u8 from, u8 unit, u32 first, u32 second, u8 info)
{
	if (from >= 4)
		return true;
	u32 const reply[4] = { first, second, 0, 0 };
	return m_mpe[from]->comm_receive(unit, reply, info, m_mpe[from]->local_time() + m_mpe[from]->clocks_to_attotime(18));
}

u32 nuon_aries2_device::io_read(u8 from, u8 unit, u32 reg)
{
	switch (unit)
	{
	case COMM_VIDEO_OUT:
		return video_out_read(from, reg);
	case COMM_AUDIO:
		return audio_read(reg);
	case COMM_MISC_IO:
		return misc_io_read(reg);
	default:
		LOGCOMM("%s: unit %02x register %x read, not emulated\n", machine().describe_context(), unit, reg);
		return m_io[unit - COMM_VIDEO_OUT][reg & (IO_REGS - 1)];
	}
}

void nuon_aries2_device::io_write(u8 unit, u32 reg, u32 data)
{
	switch (unit)
	{
	case COMM_VIDEO_OUT:
		video_out_write(reg, data);
		return;
	case COMM_AUDIO:
		audio_write(reg, data);
		return;
	case COMM_MISC_IO:
		misc_io_write(reg, data);
		return;
	case COMM_DEBUG:
		debug_write(reg, data);
		return;
	}
	LOGCOMM("%s: unit %02x register %x = %08x, not emulated\n", machine().describe_context(), unit, reg, data);
	m_io[unit - COMM_VIDEO_OUT][reg & (IO_REGS - 1)] = data;
}

// The debug controller.  Bit 7 of its control register holds the motion
// compensation unit in reset; Iron Soldier 3's movie player sets and
// clears it before each movie, emptying the MCU of macroblocks left from
// the last one.  The other bits, the watchdog and the debug DMA are only
// kept.
void nuon_aries2_device::debug_write(u32 reg, u32 data)
{
	m_io[COMM_DEBUG - COMM_VIDEO_OUT][reg & (IO_REGS - 1)] = data;
	if (reg == DEBUG_CTRL && BIT(data, 7))
		mcu_reset(false);
	if (reg != DEBUG_CTRL)
		LOGCOMM("%s: debug controller register %x = %08x, not emulated\n", machine().describe_context(), reg, data);
}

bool nuon_aries2_device::mcu_held() const
{
	return BIT(m_io[COMM_DEBUG - COMM_VIDEO_OUT][DEBUG_CTRL], 7);
}

// The miscellaneous IO unit: register 0 divides the system clock by
// 1 + n for the three timers (registers 1-3); timer n counts down from
// its register's value at that rate, interrupting every MPE each time it
// passes one, and reloads.  0 stops it.  Reading a timer gives its count.
u32 nuon_aries2_device::misc_io_read(u32 reg)
{
	if (reg >= MISC_TIMER0 && reg <= MISC_TIMER2)
		return system_timer_count(reg - MISC_TIMER0);
	if (reg >= MISC_CTRL && reg < MISC_CTRL + 0x100)
		return ctrl_read(reg);
	if (reg == MISC_GPIO_CTRL0 || reg == MISC_GPIO_CTRL0 + 1)
		return gpio_read(reg - MISC_GPIO_CTRL0);
	LOGCOMM("%s: miscellaneous IO register %x read, not emulated\n", machine().describe_context(), reg);
	return misc(reg);
}

void nuon_aries2_device::misc_io_write(u32 reg, u32 data)
{
	if (reg >= MISC_CTRL && reg < MISC_CTRL + 0x100)
	{
		ctrl_write(reg, data);
		return;
	}
	if (reg == MISC_GPIO_CTRL0 || reg == MISC_GPIO_CTRL0 + 1)
	{
		gpio_write(reg - MISC_GPIO_CTRL0, data, false);
		return;
	}
	if (reg == MISC_GPIO_AT0 || reg == MISC_GPIO_AT0 + 1)
	{
		gpio_write(reg - MISC_GPIO_AT0, data, true);
		return;
	}
	misc(reg) = data;
	switch (reg)
	{
	case MISC_TIMER_PRESCALE:
		for (int n = 0; n < 3; n++)
			start_system_timer(n);
		break;
	case MISC_TIMER0:
	case MISC_TIMER1:
	case MISC_TIMER2:
		start_system_timer(reg - MISC_TIMER0);
		break;
	default:
		LOGCOMM("%s: miscellaneous IO register %x = %08x, not emulated\n", machine().describe_context(), reg, data);
		break;
	}
}

// GPIO pins 0-15, eight to a register, four bits a pin (bit 0 up): the
// output enable, the output, and the pin as read.  The atomic registers
// take four bits a pin as well: clear and set the enable, clear and set
// the output; zeros leave a pin as it is.  A pin goes to the gpio_out
// callback while it is an output.  Pins taken by their special functions
// (2 and 3, the serial peripheral bus) are not told apart yet.
void nuon_aries2_device::gpio_write(int group, u32 data, bool atomic)
{
	u32 &ctrl = misc(MISC_GPIO_CTRL0 + group);
	u32 const old = ctrl;
	if (!atomic)
		ctrl = data & 0x33333333;
	else
	{
		for (int pin = 0; pin < 8; pin++)
		{
			int const shift = pin * 4;
			if (BIT(data, shift))
				ctrl &= ~(1U << shift);
			if (BIT(data, shift + 1))
				ctrl |= 1U << shift;
			if (BIT(data, shift + 2))
				ctrl &= ~(2U << shift);
			if (BIT(data, shift + 3))
				ctrl |= 2U << shift;
		}
	}
	for (int pin = 0; pin < 8; pin++)
	{
		int const shift = pin * 4;
		if (BIT(ctrl, shift) && (!BIT(old, shift) || BIT(old, shift + 1) != BIT(ctrl, shift + 1)))
			m_gpio_out[group * 8 + pin](BIT(ctrl, shift + 1));
	}
}

// a pin that is an output reads as it is driven; the others read 0 (what
// the boards put on them is not emulated)
u32 nuon_aries2_device::gpio_read(int group)
{
	u32 const ctrl = misc(MISC_GPIO_CTRL0 + group);
	u32 data = ctrl;
	for (int pin = 0; pin < 8; pin++)
		if (BIT(ctrl, pin * 4) && BIT(ctrl, pin * 4 + 1))
			data |= 4U << (pin * 4);
	return data;
}

attotime nuon_aries2_device::system_timer_period(int n)
{
	u32 const prescale = BIT(misc(MISC_TIMER_PRESCALE), 0, 8) + 1;
	u32 const count = BIT(misc(MISC_TIMER0 + n), 0, 20);
	return count ? clocks_to_attotime(u64(prescale) * (count + 1) * 2) : attotime::never;
}

void nuon_aries2_device::start_system_timer(int n)
{
	attotime const period = system_timer_period(n);
	m_system_timer[n]->adjust(period, n, period);
}

u32 nuon_aries2_device::system_timer_count(int n)
{
	attotime const period = system_timer_period(n);
	if (period.is_never())
		return 0;
	u32 const prescale = BIT(misc(MISC_TIMER_PRESCALE), 0, 8) + 1;
	return m_system_timer[n]->remaining().as_ticks(clock() / 2) / prescale;
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::system_timer)
{
	static u32 const source[3] = { 1U << 29, 1U << 30, 1U << 16 };
	for (auto &mpe : m_mpe)
		mpe->raise_interrupt(source[param]);
}

// Main Bus SDRAM is at 40000000-7fffffff; everything from 80000000 up is
// on the Other Bus
u32 nuon_aries2_device::bus_read(u32 addr)
{
	return space(addr >= 0x80000000 ? AS_OTHER_BUS : AS_MAIN_BUS).read_dword(addr & ~3U);
}

void nuon_aries2_device::bus_write(u32 addr, u32 data)
{
	space(addr >= 0x80000000 ? AS_OTHER_BUS : AS_MAIN_BUS).write_dword(addr & ~3U, data);
}

