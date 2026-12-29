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

    The windows are 1 Mbyte; only the start of each is populated.  On an
    N501, MPE 0's 128-byte instruction ROM repeats through
    20200000-20207fff; MPEs 1 and 2 read zeros there.  A DMA from
    20208000-2020ffff finishes without writing anything.  Loads from the
    instruction ROM, and from past the end of the data ROM, the tag RAMs or
    the data and instruction RAMs, set excepsrc bit 7.

    Execution: an instruction is a group of packets, one per unit (ALU,
    MUL, MEM, RCU, ECU), all reading the registers as they were at the start
    of the tick.  Results go through a queue: most land at the end of the
    tick, loads and multiplies at the end of the next one.  Two results
    landing through the same register file write port on the same tick (a
    load followed by mv_s) raise a port conflict exception, as on an N501.
    The two packets after a taken branch execute before the target, except
    in the nop form, which skips them.  There are no interlocks.

    TODO:
    - the data cache's replacement order, and the timing of its misses to
      SDRAM, which differ from an N501's in nuon-probe's cache tests
    - the instruction ROM can only be read by DMA and instruction fetch
    - the Main Bus DMA debug interrupts, mdmaotf and mdmafinish (intsrc
      bits 17 and 19), which an N501's idle MPEs read set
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
	, m_number(0)
	, m_dtrom_size(0)
	, m_irom_size(0)
	, m_dtram_size(0)
	, m_iram_size(0)
	, m_tag_size(0)
	, m_int_level(0)
	, m_unit_read(*this)
	, m_unit_write(*this)
	, m_comm_send(*this)
	, m_dma_request(*this)
	, m_bus_read(*this)
	, m_bus_write(*this)
	, m_display_fetching(*this)
	, m_display_hold(*this)
	, m_sdram_fill(*this)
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
	map(0x20501000, 0x20501fff).rw(FUNC(nuon_mpe_device::unit_r), FUNC(nuon_mpe_device::unit_w));
}

void nuon_mpe_device::device_resolve_objects()
{
	m_comm_send.resolve();
	m_dma_request.resolve();
	m_bus_read.resolve();
	m_bus_write.resolve();
	m_display_fetching.resolve();
	m_display_hold.resolve();
	m_sdram_fill.resolve();
	m_unit_read.resolve();
	m_unit_write.resolve();
}

void nuon_mpe_device::device_start()
{
	space(AS_PROGRAM).specific(m_program);
	set_icountptr(m_icount);

	state_add(STATE_GENPC, "GENPC", m_pc).noshow();
	state_add(STATE_GENPCBASE, "CURPC", m_pc).noshow();
	state_add(0, "PC", m_pc);
	for (int i = 0; i < 32; i++)
		state_add(1 + i, util::string_format("R%d", i).c_str(), m_r[i]);
	state_add(33, "RZ", m_ctl[CTL_RZ]);
	state_add(34, "RZI1", m_ctl[CTL_RZI1]);
	state_add(35, "RZI2", m_ctl[CTL_RZI2]);
	state_add(36, "RC0", m_ctl[CTL_RC0]);
	state_add(37, "RC1", m_ctl[CTL_RC1]);
	state_add(38, "RX", m_ctl[CTL_RX]);
	state_add(39, "RY", m_ctl[CTL_RY]);
	state_add(40, "RU", m_ctl[CTL_RU]);
	state_add(41, "RV", m_ctl[CTL_RV]);
	state_add(42, "SP", m_ctl[CTL_SP]);
	state_add(43, "CC", m_ctl[CTL_CC]).formatstr("%03X");
	state_add(44, "EXCEPSRC", m_ctl[CTL_EXCEPSRC]);

	m_unknown_pc = ~0U;

	save_item(NAME(m_pc));
	save_item(NAME(m_r));
	save_item(NAME(m_ctl));
	save_item(NAME(m_config));
	save_item(NAME(m_go));
	save_item(NAME(m_single_step));
	save_item(NAME(m_was_reset));
	save_item(NAME(m_int_level));
	save_item(NAME(m_branch_target));
	save_item(NAME(m_branch_slots));
	save_item(NAME(m_serial));
	save_item(NAME(m_comm_tx));
	save_item(NAME(m_comm_rx));
	save_item(NAME(m_commctl));
	save_item(NAME(m_comm_tx_info));
	save_item(NAME(m_comm_rx_info));
	save_item(NAME(m_comm_rx_source));
	save_item(NAME(m_comm_rx_full));
	save_item(NAME(m_comm_tx_full));
	save_item(NAME(m_comm_tx_failed));
	save_item(NAME(m_comm_rx_seen));
	save_item(NAME(m_comm_tx_sending));
	save_item(NAME(m_comm_tx_refused));
	save_item(NAME(m_comm_rx_at));
	save_item(NAME(m_comm_tx_until));
	save_item(NAME(m_dma_active));
	save_item(NAME(m_dma_head));
	save_item(NAME(m_dma_due));
	save_item(NAME(m_dma_taking));
	save_item(NAME(m_done_count));
	save_item(NAME(m_done_enabled));
	save_item(NAME(m_dma_read));
	save_item(NAME(m_dc_store_pending));
	save_item(NAME(m_dc_store_due));
	save_item(NAME(m_dc_store_addr));
	save_item(NAME(m_dc_store_data));
	save_item(NAME(m_dc_store_bytes));
	save_item(NAME(m_dc_open_row));
	save_item(NAME(m_dc_row_opened));
	save_item(NAME(m_dc_fill_end));
	m_saved_write_count = 0;
	save_item(STRUCT_MEMBER(m_saved_writes, reg));
	save_item(STRUCT_MEMBER(m_saved_writes, port));
	save_item(STRUCT_MEMBER(m_saved_writes, due));
	save_item(STRUCT_MEMBER(m_saved_writes, serial));
	save_item(STRUCT_MEMBER(m_saved_writes, value));
	save_item(STRUCT_MEMBER(m_saved_writes, mask));
	save_item(STRUCT_MEMBER(m_saved_writes, excep));
	save_item(NAME(m_saved_write_count));

	m_dtags = m_tag_size ? static_cast<u32 const *>(space(AS_PROGRAM).get_read_ptr(0x20400000)) : nullptr;
	m_itags = m_tag_size ? static_cast<u32 const *>(space(AS_PROGRAM).get_read_ptr(0x20480000)) : nullptr;

	// decoded instructions; every write to the instruction RAM, from the
	// MPE, DMA or the instruction cache, passes the tap
	m_decoded = std::make_unique<instruction []>((m_irom_size + m_iram_size) / 2);
	if (m_iram_size)
		m_iram_tap = space(AS_PROGRAM).install_write_tap(0x20300000, 0x20300000 + m_iram_size - 1, "decoded",
				[this] (offs_t offset, u32 &data, u32 mem_mask) { decoded_invalidate(offset); });
}

// results still on their way to the registers go in the state
void nuon_mpe_device::device_pre_save()
{
	if (m_writes.size() > SAVED_WRITES)
		logerror("%u pending writes, only %u saved\n", unsigned(m_writes.size()), SAVED_WRITES);
	m_saved_write_count = std::min<size_t>(m_writes.size(), SAVED_WRITES);
	std::copy_n(m_writes.begin(), m_saved_write_count, m_saved_writes);
}

void nuon_mpe_device::device_post_load()
{
	m_writes.assign(m_saved_writes, m_saved_writes + m_saved_write_count);
	// the instruction RAM came back without passing the tap
	for (u32 i = 0; i < (m_irom_size + m_iram_size) / 2; i++)
		m_decoded[i].length = 0;
}

void nuon_mpe_device::device_reset()
{
	reset_mpe();
	m_was_reset = true;
}

void nuon_mpe_device::reset_mpe()
{
	std::fill(std::begin(m_r), std::end(m_r), 0);
	std::fill(std::begin(m_ctl), std::end(m_ctl), 0);
	// both DMA controllers are ready for a command; an N501 shows the Main
	// Bus DMA's debug sources mdmaotf and mdmafinish always set, clearing
	// them or not
	m_int_level |= INT_MDMAREADY | INT_ODMAREADY | INT_MDMAOTF | INT_MDMAFINISH;
	m_ctl[CTL_INTSRC] = m_int_level;
	m_ctl[CTL_EXCEPHALTEN] = 0x1fff;
	m_writes.clear();
	m_serial = 0;
	m_branch_target = 0;
	m_branch_slots = 0;
	m_single_step = false;

	std::fill(std::begin(m_comm_tx), std::end(m_comm_tx), 0);
	std::fill(std::begin(m_comm_rx), std::end(m_comm_rx), 0);
	m_commctl = 0;
	m_comm_tx_info = m_comm_rx_info = m_comm_rx_source = 0;
	m_comm_rx_full = m_comm_tx_full = m_comm_tx_failed = false;
	m_comm_rx_seen = m_comm_tx_sending = m_comm_tx_refused = false;
	m_comm_rx_at = m_comm_tx_until = attotime::zero;
	m_dma_active[0] = m_dma_active[1] = 0;
	m_dma_head[0] = m_dma_head[1] = 0;
	m_dma_taking[0] = m_dma_taking[1] = attotime::zero;
	m_done_count[0] = m_done_count[1] = 0;
	m_done_enabled = false;
	std::fill(std::begin(m_dma_read), std::end(m_dma_read), false);
	m_dc_store_pending = false;
	m_dc_store_due = 0;
	m_stall = 0;
	m_dc_store_addr = m_dc_store_data = 0;
	m_dc_store_bytes = 0;
	m_dc_open_row = ~0U;
	m_dc_row_opened = attotime::zero;
	m_dc_fill_end = attotime::zero;

	// coming out of reset, MPE 0 runs its instruction ROM and the others
	// stay halted; configa says which
	bool const boots = m_irom_size != 0;
	m_config[0] = 0x03030000 | (m_number << 8) | (boots ? 1 : 0);
	m_config[1] = m_config[2] = 0;
	// the boot loader jumps to the flash at f0000000 without setting up the
	// instruction cache, and the flash's code goes on in instruction RAM
	// through 2030005b: the first miss must have filled 128 bytes there,
	// so the cache comes out of reset with 128-byte blocks
	m_config[3] = 3;
	m_pc = boots ? 0x20200000 : 0x20300000;
	m_go = boots;
}

u32 nuon_mpe_device::ctl_read(u16 slot)
{
	switch (slot)
	{
	case CTL_MPECTL:
		return (m_ctl[CTL_MPECTL] & 0x0ff0) | (m_was_reset ? 0x8000 : 0) | (m_single_step ? 0x8 : 0) | (m_go ? 0x2 : 0);
	case CTL_EXCEPCLR:
		return 0;
	case CTL_COMMINFO:
		return (m_comm_rx_info << 16) | m_comm_tx_info;
	case CTL_INTCLR:
	case CTL_INTEN1CLR:
		return 0;
	case CTL_INTEN1SET:
		return m_ctl[CTL_INTEN1];
	case CTL_MDMACTL:
	case CTL_ODMACTL:
	{
		// priority, pending, and the commands still active; and the Main
		// Bus's done counts, each with whether it holds a count (bits 11
		// and 10), and whether they are enabled
		dma_check();
		int const bus = slot == CTL_ODMACTL;
		attotime const now = executing() ? local_time() : machine().time();
		u32 data = (m_ctl[slot] & 0x60) | (dma_pending(bus, now) ? 0x10 : 0) | m_dma_active[bus];
		if (!bus)
		{
			auto const counted = [] (u8 count) { return count && count <= DONE_COUNT_MAX; };
			data |= (m_done_count[0] << 24) | (m_done_count[1] << 16) | (counted(m_done_count[0]) ? 0x800 : 0)
					| (counted(m_done_count[1]) ? 0x400 : 0) | (m_done_enabled ? 0x200 : 0);
		}
		return data;
	}
	case CTL_COMMCTL:
		return (comm_rx_visible() ? 0x80000000 : 0) | (m_comm_rx_source << 16) | (m_comm_tx_full ? 0x8000 : 0)
				| (m_comm_tx_failed ? 0x4000 : 0) | m_commctl;
	case CTL_PCFETCH:
	case CTL_PCROUTE:
	case CTL_PCEXEC:
		return m_pc;
	case CTL_ODMACPTR:
		// only the command's address within MPE space (bits 22-4) reads back
		return m_ctl[slot] & 0x007ffff0;
	default:
		if (slot >= CTL_R0 && slot < CTL_R0 + 32)
			return m_r[slot - CTL_R0];
		return m_ctl[slot];
	}
}

void nuon_mpe_device::ctl_write(u16 slot, u32 data)
{
	switch (slot)
	{
	case CTL_MPECTL:
		// pairs of bits: the upper one sets a flag, the lower one clears it
		if (BIT(data, 13))
		{
			reset_mpe();
			m_go = false;
			m_was_reset = true;
		}
		if (BIT(data, 14))
			m_was_reset = false;
		if (BIT(data, 0) && m_go)
		{
			m_go = false;
			commit_writes(true);
		}
		if (BIT(data, 1))
			m_go = true;
		if (BIT(data, 2))
			m_single_step = false;
		if (BIT(data, 3))
			m_single_step = true;
		for (int bit = 4; bit < 12; bit += 2)
		{
			if (BIT(data, bit))
				m_ctl[CTL_MPECTL] &= ~(2U << bit);
			if (BIT(data, bit + 1))
				m_ctl[CTL_MPECTL] |= 2U << bit;
		}
		break;
	case CTL_EXCEPSRC:
		m_ctl[CTL_EXCEPSRC] |= data & 0x1fff;
		break;
	case CTL_EXCEPCLR:
		m_ctl[CTL_EXCEPSRC] &= ~data;
		break;
	case CTL_CC:
		// cf0 and cf1 follow the coprocessor; a store cannot set them
		m_ctl[CTL_CC] = (data & 0x1ff) | (m_ctl[CTL_CC] & (CC_CF0 | CC_CF1));
		break;
	case CTL_PCFETCH:
	case CTL_PCEXEC:
		m_pc = data & ~1U;
		m_branch_slots = 0;
		break;
	case CTL_PCROUTE:
		break;
	case CTL_COMMINFO:
		m_comm_tx_info = data & 0xff;
		break;
	case CTL_INTSRC:
		m_ctl[CTL_INTSRC] |= data;
		break;
	case CTL_INTCLR:
		m_ctl[CTL_INTSRC] &= ~data | m_int_level;
		break;
	case CTL_INTCTL:
		// pairs of bits: the upper one sets a mask, the lower one clears it
		for (int bit = 1; bit < 8; bit += 2)
		{
			if (BIT(data, bit - 1))
				m_ctl[CTL_INTCTL] &= ~(1U << bit);
			if (BIT(data, bit))
				m_ctl[CTL_INTCTL] |= 1U << bit;
		}
		break;
	case CTL_INTEN1SET:
		m_ctl[CTL_INTEN1] |= data;
		break;
	case CTL_INTEN1CLR:
		m_ctl[CTL_INTEN1] &= ~data;
		break;
	case CTL_MDMACTL:
		// done count enable and disable together empty the counts
		dma_check();
		if (BIT(data, 8) && BIT(data, 9))
			m_done_count[0] = m_done_count[1] = 0;
		if (BIT(data, 8) || BIT(data, 9))
			m_done_enabled = BIT(data, 9);
		if (BIT(data, 11))
			done_count(0, false);
		if (BIT(data, 10))
			done_count(1, false);
		done_level();
		m_ctl[slot] = data & 0x60;
		break;
	case CTL_ODMACTL:
		m_ctl[slot] = data & 0x60;
		break;
	case CTL_MDMACPTR:
	case CTL_ODMACPTR:
	{
		bool const other = slot == CTL_ODMACPTR;
		m_ctl[slot] = data;
		dma_check();
		attotime const now = executing() ? local_time() : machine().time();
		if (dma_pending(other, now))
		{
			LOG("DMA command at %08x written while pending; dropped\n", data);
			break;
		}
		m_dma_taking[other] = now + clocks_to_attotime(DMA_TAKE_TICKS);
		bool read = false;
		attotime const due = m_dma_request.isnull() ? now : m_dma_request(m_number, other, data & ~15U, read);
		unsigned const entry = (m_dma_head[other] + m_dma_active[other]) % DMA_QUEUE;
		m_dma_due[other][entry] = due;
		if (!other)
			m_dma_read[entry] = read;
		m_dma_active[other]++;
		dma_ready(now);
		break;
	}
	case CTL_COMMCTL:
		m_commctl = data & 0x400030ff;
		break;
	case CTL_RC0:
	case CTL_RC1:
	{
		// c0z and c1z say whether the counter is zero, however it was set
		// (the BIOS's inflate loads rc0 and tests c0ne without a dec)
		u32 const flag = slot == CTL_RC0 ? CC_C0Z : CC_C1Z;
		m_ctl[slot] = data & 0xffff;
		m_ctl[CTL_CC] = m_ctl[slot] ? (m_ctl[CTL_CC] & ~flag) : (m_ctl[CTL_CC] | flag);
		break;
	}
	default:
		if (slot >= CTL_R0 && slot < CTL_R0 + 32)
			m_r[slot - CTL_R0] = data;
		else
			m_ctl[slot] = data;
		break;
	}
}

u32 nuon_mpe_device::ctlreg_r(offs_t offset)
{
	// slots with no register of their own: an N501's MPEs read the
	// configuration slot at 20500700-205007df and through 20500900-20500fef
	// (but for 20500f00-20500f3f, which hold an undocumented state of four
	// groups of three longs), and the DMA controllers' pair of registers
	// over their 256 bytes
	u16 slot = offset >> 2;
	if ((slot >= 0x70 && slot < CTL_COMMINFO) || (slot >= 0x90 && slot < 0xf0) || (slot >= 0xf4 && slot < CTL_CONFIG))
		slot = CTL_CONFIG;
	else if ((slot & 0xf0) == CTL_ODMACTL || (slot & 0xf0) == CTL_MDMACTL)
		slot &= 0xf1;
	offset = (slot << 2) | (offset & 3);
	if (slot == CTL_CONFIG)
	{
		// MPEs without caches read no cache controls
		if (!m_tag_size && (offset & 2))
			return 0;
		return m_config[offset & 3];
	}
	if ((offset >> 2) == CTL_COMMXMIT)
		return m_comm_tx[offset & 3];
	if ((offset >> 2) == CTL_COMMRECV)
	{
		// reading the last long empties the receive buffer
		if ((offset & 3) == 3 && !machine().side_effects_disabled())
			m_comm_rx_full = false;
		return m_comm_rx[offset & 3];
	}
	if (offset & 3) {
		LOGCTLREG("%s: ctlreg read from unaligned slot %08x\n", machine().describe_context(), 0x20500000 + offset * 4);
		return 0;
	}
	if (!machine().side_effects_disabled())
		LOGCTLREG("%s: ctlreg %08x read\n", machine().describe_context(), 0x20500000 + offset * 4);
	return ctl_read(offset >> 2);
}

void nuon_mpe_device::ctlreg_w(offs_t offset, u32 data, u32 mem_mask)
{
	LOGCTLREG("%s: ctlreg %08x = %08x & %08x\n", machine().describe_context(), 0x20500000 + offset * 4, data, mem_mask);
	if ((offset >> 2) == CTL_CONFIG)
	{
		if (offset & 3)
			COMBINE_DATA(&m_config[offset & 3]);
		return;
	}
	if ((offset >> 2) == CTL_COMMXMIT)
	{
		// writing the last long sends the packet
		COMBINE_DATA(&m_comm_tx[offset & 3]);
		if ((offset & 3) == 3)
			comm_transmit();
		return;
	}
	if ((offset >> 2) == CTL_COMMRECV)
		return;
	if (!(offset & 3))
	{
		u32 value = ctl_read(offset >> 2);
		COMBINE_DATA(&value);
		ctl_write(offset >> 2, value);
	}
}

// MPE 1's VLD DMA and MPE 2's BDU are outside the MPE
u32 nuon_mpe_device::unit_r(offs_t offset)
{
	if (m_unit_read.isnull())
		return 0;
	return m_unit_read(m_number, 0x20501000 + offset * 4);
}

void nuon_mpe_device::unit_w(offs_t offset, u32 data, u32 mem_mask)
{
	if (!m_unit_write.isnull())
		m_unit_write(m_number, 0x20501000 + offset * 4, data);
}

void nuon_mpe_device::set_interrupt_level(u32 bits, bool state)
{
	if (state)
	{
		m_int_level |= bits;
		m_ctl[CTL_INTSRC] |= bits;
	}
	else
		m_int_level &= ~bits;
}

void nuon_mpe_device::set_coprocessor_flags(bool cf0, bool cf1)
{
	m_ctl[CTL_CC] = (m_ctl[CTL_CC] & ~(CC_CF0 | CC_CF1)) | (cf0 ? CC_CF0 : 0) | (cf1 ? CC_CF1 : 0);
}

// A packet goes to its target when the bus allows; one that is refused is
// tried again every tick with the retry flag, or else marks the transmit
// as failed.  One taken keeps the transmit buffer full while it crosses
// the bus, five ticks: the IDs, then four longs.
void nuon_mpe_device::comm_transmit()
{
	m_comm_tx_failed = false;
	m_comm_tx_full = true;
	if (m_comm_send.isnull() || m_comm_send(m_number, m_commctl & 0xff, m_comm_tx, m_comm_tx_info))
	{
		m_comm_tx_sending = true;
		m_comm_tx_until = local_time() + clocks_to_attotime(COMM_PACKET_TICKS);
	}
	else if (!BIT(m_commctl, 13))
	{
		// a refusal ends the transfer after the IDs
		m_comm_tx_sending = true;
		m_comm_tx_refused = true;
		m_comm_tx_until = local_time() + clocks_to_attotime(COMM_REFUSED_TICKS);
	}
}

bool nuon_mpe_device::comm_receive(u8 from, const u32 *packet, u8 info, const attotime &arrival)
{
	if (m_comm_rx_full || BIT(m_commctl, 30))
		return false;
	std::copy_n(packet, 4, m_comm_rx);
	m_comm_rx_source = from;
	m_comm_rx_info = info;
	m_comm_rx_full = true;
	m_comm_rx_seen = false;
	m_comm_rx_at = arrival;
	return true;
}

// a packet in the receive buffer shows once it has crossed the bus
bool nuon_mpe_device::comm_rx_visible()
{
	if (!m_comm_rx_full || (executing() ? local_time() : machine().time()) < m_comm_rx_at)
		return false;
	if (!m_comm_rx_seen)
	{
		m_comm_rx_seen = true;
		m_ctl[CTL_INTSRC] |= INT_COMMRECV;
	}
	return true;
}

// a command pointer must not be written while the controller is taking
// the last command, or while as many commands as it holds are active: five
// on the Main Bus, two on the Other Bus
bool nuon_mpe_device::dma_pending(int bus, const attotime &now) const
{
	return now < m_dma_taking[bus] || m_dma_active[bus] >= (bus ? 2 : 5);
}

void nuon_mpe_device::dma_delay(int bus, const attotime &after, const attotime &delay)
{
	for (unsigned i = 0; i < m_dma_active[bus]; i++)
	{
		attotime &due = m_dma_due[bus][(m_dma_head[bus] + i) % DMA_QUEUE];
		if (due > after)
			due += delay;
	}
}

// commands finish in order, each when the bus has moved its data
void nuon_mpe_device::dma_check()
{
	if (!m_dma_active[0] && !m_dma_active[1])
		return;
	attotime const now = executing() ? local_time() : machine().time();
	for (int bus = 0; bus < 2; bus++)
	{
		while (m_dma_active[bus] && now >= m_dma_due[bus][m_dma_head[bus]])
		{
			if (!bus)
				done_count(m_dma_read[m_dma_head[bus]], true);
			m_dma_head[bus] = (m_dma_head[bus] + 1) % DMA_QUEUE;
			m_dma_active[bus]--;
			if (bus || !m_done_enabled)
				m_ctl[CTL_INTSRC] |= bus ? INT_ODMADONE : INT_MDMADONE;
		}
	}
	done_level();
	dma_ready(now);
}

// a done count runs from 0 to DONE_COUNT_MAX; counting on past it leaves
// fe (overflow), and back past 0 ff (underflow), until the counts are
// emptied (an N501 counts down from 0 to ff)
void nuon_mpe_device::done_count(int which, bool up)
{
	u8 &count = m_done_count[which];
	if (count > DONE_COUNT_MAX)
		return;
	if (up)
		count = count == DONE_COUNT_MAX ? 0xfe : count + 1;
	else
		count = count ? count - 1 : 0xff;
}

// with the done counters enabled, mdmadone is held while either holds a
// count; otherwise each Main Bus command sets it as it finishes
void nuon_mpe_device::done_level()
{
	auto const counted = [] (u8 count) { return count && count <= DONE_COUNT_MAX; };
	bool const level = m_done_enabled && (counted(m_done_count[0]) || counted(m_done_count[1]));
	if (level)
		set_interrupt_level(INT_MDMADONE, true);
	else if (m_int_level & INT_MDMADONE)
	{
		// the level is gone: so is the bit
		set_interrupt_level(INT_MDMADONE, false);
		m_ctl[CTL_INTSRC] &= ~INT_MDMADONE;
	}
}

// mdmaready and odmaready are held while a command pointer may be written
// (an N501's idle MPEs read both set in intsrc); Iron Soldier 3's video
// player starts its Other Bus transfers from odmaready
void nuon_mpe_device::dma_ready(const attotime &now)
{
	set_interrupt_level(INT_MDMAREADY, !dma_pending(0, now));
	set_interrupt_level(INT_ODMAREADY, !dma_pending(1, now));
}

bool nuon_mpe_device::dma_fits(u32 addr) const
{
	// as for loads, and the instruction ROM's 32K window, which reads
	// zeros on an MPE without one
	auto const in = [addr] (u32 base, u32 size) { return addr >= base && addr - base < size; };
	return load_fits(addr) || in(0x20200000, 0x8000);
}

void nuon_mpe_device::raise_exception(u32 bits)
{
	m_ctl[CTL_EXCEPSRC] |= bits;
	if (m_ctl[CTL_EXCEPHALTEN] & bits)
		m_go = false;
	else
		m_ctl[CTL_INTSRC] |= INT_EXCEPTION;
}

void nuon_mpe_device::unsupported(const unit_op &op)
{
	logerror("operation %03x at %08x is not emulated yet; MPE %d stopped\n", op.kind, m_pc, m_number);
	m_go = false;
}

void nuon_mpe_device::queue_write(u16 reg, u32 value, u8 port, int late, u32 mask)
{
	m_writes.push_back(pending_write{ reg, port, u8(late), m_serial, value, mask, 0 });
}

void nuon_mpe_device::commit_writes(bool drain)
{
	// results due this tick land, in the order they were made; two from
	// different instructions through the MEM or MUL port collide.  When
	// the MPE stops, everything still on its way lands.
	if (m_writes.empty())
		return;
	u32 mem_serial = 0, mul_serial = 0;
	bool mem_seen = false, mul_seen = false;
	u32 excep = 0;
	auto out = m_writes.begin();
	for (auto it = m_writes.begin(); it != m_writes.end(); ++it)
	{
		if (it->due && !drain)
		{
			it->due--;
			*out++ = *it;
			continue;
		}
		excep |= it->excep;
		if (it->port == PORT_MEM)
		{
			if (mem_seen && mem_serial != it->serial)
				excep |= EXCEP_RFMEMPORT;
			mem_seen = true;
			mem_serial = it->serial;
		}
		else if (it->port == PORT_MUL)
		{
			if (mul_seen && mul_serial != it->serial)
				excep |= EXCEP_RFMULPORT;
			mul_seen = true;
			mul_serial = it->serial;
		}
		if (it->reg < REG_CTL)
			m_r[it->reg] = (m_r[it->reg] & ~it->mask) | (it->value & it->mask);
		else
		{
			// cf0 and cf1 follow the coprocessor, whatever is loaded into cc (an
			// interrupt handler's pop of cc must not undo the BDU's flags)
			u32 const mask = it->reg == REG_CTL + CTL_CC ? it->mask & ~(CC_CF0 | CC_CF1) : it->mask;
			u32 &r = m_ctl[it->reg - REG_CTL];
			r = (r & ~mask) | (it->value & mask);
		}
	}
	m_writes.erase(out, m_writes.end());
	if (excep)
		raise_exception(excep);
}

bool nuon_mpe_device::condition(u8 code) const
{
	u32 const cc = m_ctl[CTL_CC];
	bool const z = cc & CC_Z, c = cc & CC_C, v = cc & CC_V, n = cc & CC_N;
	switch (code & 0x1f)
	{
	case 0x00: return !z;                         // ne
	case 0x01: return cc & CC_C0Z;                // c0eq
	case 0x02: return cc & CC_C1Z;                // c1eq
	case 0x03: return !c;                         // cc
	case 0x04: return z;                          // eq
	case 0x05: return c;                          // cs
	case 0x06: return !v;                         // vc
	case 0x07: return v;                          // vs
	case 0x08: return n != v;                     // lt
	case 0x09: return !(cc & CC_MV);              // mvc
	case 0x0a: return cc & CC_MV;                 // mvs
	case 0x0b: return !c && !z;                   // hi
	case 0x0c: return z || n != v;                // le
	case 0x0d: return c || z;                     // ls
	case 0x0e: return !n;                         // pl
	case 0x0f: return n;                          // mi
	case 0x10: return !z && n == v;               // gt
	case 0x11: return true;                       // t
	case 0x12: return cc & CC_MODMI;              // modmi
	case 0x13: return !(cc & CC_MODMI);           // modpl
	case 0x14: return n == v;                     // ge
	case 0x15: return cc & CC_MODGE;              // modge
	case 0x16: return !(cc & CC_MODGE);           // modlt
	case 0x18: return !(cc & CC_C0Z);             // c0ne
	case 0x1b: return !(cc & CC_CF0);             // cf0lo
	case 0x1c: return !(cc & CC_C1Z);             // c1ne
	case 0x1d: return cc & CC_CF0;                // cf0hi
	case 0x1e: return !(cc & CC_CF1);             // cf1lo
	case 0x1f: return cc & CC_CF1;                // cf1hi
	default:
		return false;
	}
}

// Between instructions, an interrupt that is pending, enabled and not
// masked jumps to its vector, leaving the address of the next instruction
// in rzi1 or rzi2 and setting the level's hardware mask; level 2 (the one
// source inten2sel picks) comes first.  It is five ticks from the interrupt
// to the handler's first packet (VM Labs' manual gives five as the most,
// and a software interrupt on an N501 takes that), and none is taken while
// a taken jump's delay slots run.
bool nuon_mpe_device::take_interrupt()
{
	if (m_branch_slots)
		return false;
	u32 const src = m_ctl[CTL_INTSRC], ctl = m_ctl[CTL_INTCTL];
	int level = 0;
	if (BIT(src, m_ctl[CTL_INTEN2SEL] & 31) && !(ctl & (IMASK_SW2 | IMASK_HW2)))
		level = 2;
	else if ((src & m_ctl[CTL_INTEN1]) && !(ctl & (IMASK_SW1 | IMASK_HW1 | IMASK_HW2)))
		level = 1;
	if (!level)
		return false;
	// results still on their way (a load in the packet before) land in
	// those ticks, before the handler can save the registers
	commit_writes(true);
	m_ctl[level == 2 ? CTL_RZI2 : CTL_RZI1] = m_pc;
	m_ctl[CTL_INTCTL] |= level == 2 ? IMASK_HW2 : IMASK_HW1;
	m_pc = m_ctl[level == 2 ? CTL_INTVEC2 : CTL_INTVEC1] & ~1U;
	m_icount -= 5;
	return true;
}

void nuon_mpe_device::step()
{
	if (take_interrupt())
		return;

	offs_t const pc = m_pc;
	if ((pc < 0x20200000 || pc >= 0x20400000) && !icache_present())
	{
		// code outside the instruction ROM and RAM runs through the
		// instruction cache
		logerror("fetch from %08x on an MPE without an instruction cache; MPE %d stopped\n", pc, m_number);
		m_go = false;
		commit_writes(true);
		return;
	}

	instruction const &insn = fetch_instruction(pc, m_scratch);
	u32 const length = insn.length;
	if (insn.unknown)
	{
		if (pc != m_unknown_pc)
			logerror("unknown instruction at %08x (%04x %04x %04x %04x); MPE %d stopped\n", pc,
					fetch16(pc), fetch16(pc + 2), fetch16(pc + 4), fetch16(pc + 6), m_number);
		m_unknown_pc = pc;
		m_go = false;
		commit_writes(true);
		return;
	}

	if (m_comm_tx_sending && local_time() >= m_comm_tx_until)
	{
		m_comm_tx_sending = false;
		m_comm_tx_full = false;
		m_comm_tx_failed = m_comm_tx_refused;
		m_comm_tx_refused = false;
		m_ctl[CTL_INTSRC] |= INT_COMMXMIT;
	}
	else if (m_comm_tx_full && !m_comm_tx_sending)
		comm_transmit();
	comm_rx_visible();
	dma_check();
	if (m_dc_store_pending && total_cycles() >= m_dc_store_due)
		dcache_finish_store();

	m_serial++;
	bool const in_delay_slot = m_branch_slots != 0;
	m_ecu_taken = false;
	u32 next = pc + length;

	if (insn.ecu.kind && !in_delay_slot)
		execute_ecu(insn.ecu, pc, length);
	if (insn.rcu.kind)
		execute_rcu(insn.rcu);
	if (insn.dec_rc0 || insn.dec_rc1)
		execute_dec(insn.dec_rc0, insn.dec_rc1);
	if (insn.alu.kind)
		execute_alu(insn.alu);
	if (insn.mul.kind)
		execute_mul(insn.mul);
	if (insn.mem.kind)
		execute_mem(insn.mem);
	if (insn.breakpoint)
		raise_exception(EXCEP_BREAKPOINT);

	commit_writes();
	if (!m_go)
		commit_writes(true);
	m_icount -= m_stall;
	m_stall = 0;

	if (in_delay_slot)
	{
		if (--m_branch_slots == 0)
			next = m_branch_target;
	}
	else if (m_ecu_taken)
	{
		if (insn.ecu.mode & ECU_NOP_FORM)
		{
			// the two packets after it are dropped: two dead ticks, in
			// which results on their way move on as in any other
			next = m_branch_target;
			m_icount -= 2;
			commit_writes();
			commit_writes();
		}
		else
			m_branch_slots = 2;
	}
	m_pc = next;
}

void nuon_mpe_device::execute_run()
{
	while (m_icount > 0)
	{
		if (!m_go)
		{
			m_icount = 0;
			return;
		}
		debugger_instruction_hook(m_pc);
		step();
		m_icount--;
		if (m_single_step)
			m_go = false;
	}
}
