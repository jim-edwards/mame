// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the coded data interface

    Takes a byte stream from a drive or a demultiplexer (CVDATA0-7, with a
    request line, CVREQ, and a top-of-sector or top-of-pack line, CVTOP),
    packs it into Communication Bus packets of 16 bytes, most significant
    byte first, and sends them to one MPE.

    An MPE drives it with the packet's info byte:
      80  read the configuration back (answered with info 80)
      90  write the configuration, from the first long (not answered, as
          measured on an N501)
      a0  read or write a register: the first long has the register in
          bits 0-15 and bit 31 set for a write, the second the value; a
          read is answered with the value in the first long (info 80)
      c0  align the stream (not emulated)
      e0  flush: send what is left over, padded
    The configuration: bit 0 a soft reset, bit 1 enable, bits 2-4 the
    stream type (1 a program stream, 2 transport, 5-7 elementary streams),
    bits 5-11 the MPE to send to, 29 I2S mode, the rest the pins'
    polarities and modes.  For a CD the N501's HAL sets I2S mode: the
    drive's CD output comes in (through audio input 2), and every byte of
    it goes on, past the DVD section.

    Between the pins and the packing sits a section for DVD drives, with
    these registers:
      0  the sector wanted (24 bits)
      3  the command: 1 halt, 2 read sectors, 4-6 CSS keys (below)
      4  control: bit 2 go on reading after the first sector, bit 3 pass
         every sector, bit 7 drop each sector's 12-byte header (bits 0, 1,
         4-6 are for CSS)
      5  status (FIFO overflow and underflow)
      8  how many bytes of each sector past 2060 to pass (the EDC)
      9  how near full the FIFO may get before it drops the request
    Reading waits for a sector whose ID matches register 0, passes it
    on, and in continuous mode goes on with the sectors that follow, each
    ID matched in turn.  Each sector arrives with CVTOP on its first byte.

    In a program stream the info byte of each packet is 00, or 2n when
    byte n of it is the first of a sector.

    The CSS section's key commands (4 gITDK, 5 gIMDK, 6 gIMK) answer with
    a 40-bit key, in bits 0-23 of the first long and 0-15 of the second,
    and leave it in registers 6 and 7.  At start-up the player reads the
    control data zone of every disc and asks for a key with gIMK, and waits
    for the answer.

    TODO:
    - CSS: the keys themselves (the player's master keys are not known;
      the key commands answer zero), the key input registers (1, 2) and
      descrambling
    - the elementary stream and transport stream modes, alignment, errors
    - the FIFO's size, and the bus's timing
*/

#include "emu.h"
#include "aries.h"

#define VERBOSE 0
#include "logmacro.h"

namespace {

constexpr u8 COMM_CODED_DATA = 0x4a;

enum : u32
{
	CDI_SECTOR = 0,
	CDI_COMMAND = 3,
	CDI_CONTROL = 4,
	CDI_STATUS = 5,
	CDI_KEY_OUT_LOW = 6,
	CDI_KEY_OUT_HIGH = 7,
	CDI_POST_FILTER = 8,
	CDI_FULL_MARGIN = 9
};

// CDI_COMMAND
constexpr u32 COMMAND_HALT = 1;
constexpr u32 COMMAND_READ = 2;
constexpr u32 COMMAND_KEY_FIRST = 4; // gITDK, gIMDK, gIMK
constexpr u32 COMMAND_KEY_LAST = 6;

// CDI_CONTROL
constexpr int CONTROL_CONTINUOUS = 2;
constexpr int CONTROL_ALL_SECTORS = 3;
constexpr int CONTROL_KILL_HEADER = 7;

// the configuration
constexpr int CONFIG_RESET = 0;
constexpr int CONFIG_ENABLE = 1;
constexpr int CONFIG_STOP_BUS = 26;
constexpr int CONFIG_I2S = 29;

constexpr unsigned SECTOR_PAYLOAD = 2060; // a DVD sector's header and data, before the EDC

} // anonymous namespace

void nuon_aries2_device::cdi_start()
{
	m_cdi_timer = timer_alloc(FUNC(nuon_aries2_device::cdi_send), this);
	save_item(NAME(m_cdi_config));
	save_item(NAME(m_cdi_reg));
	save_item(NAME(m_cdi_fifo));
	save_item(NAME(m_cdi_fifo_top));
	save_item(NAME(m_cdi_fifo_head));
	save_item(NAME(m_cdi_fifo_count));
	save_item(NAME(m_cdi_sector_pos));
	save_item(NAME(m_cdi_id));
	save_item(NAME(m_cdi_passing));
}

void nuon_aries2_device::cdi_reset()
{
	m_cdi_config = 0;
	std::fill(std::begin(m_cdi_reg), std::end(m_cdi_reg), 0);
	m_cdi_reg[CDI_COMMAND] = COMMAND_HALT;
	m_cdi_reg[CDI_CONTROL] = 0x19;
	m_cdi_reg[CDI_FULL_MARGIN] = 4;
	cdi_clear();
}

void nuon_aries2_device::cdi_clear()
{
	m_cdi_fifo_head = m_cdi_fifo_count = 0;
	std::fill(std::begin(m_cdi_fifo_top), std::end(m_cdi_fifo_top), false);
	m_cdi_sector_pos = SECTOR_NONE;
	m_cdi_passing = false;
	m_cdi_timer->adjust(attotime::never);
}

// CVREQ: room for the 16 bytes the drive sends at a time
bool nuon_aries2_device::cdi_request() const
{
	return m_cdi_fifo_count + 16 + m_cdi_reg[CDI_FULL_MARGIN] <= CDI_FIFO;
}

void nuon_aries2_device::cdi_write(const u8 *data, unsigned count, bool top)
{
	for (unsigned i = 0; i < count; i++)
		cdi_byte(data[i], top && !i);
	if (m_cdi_fifo_count >= 16 && m_cdi_timer->expire().is_never())
		m_cdi_timer->adjust(attotime::zero);
}

// one byte through the DVD section: hold a sector's ID until it can be
// matched, then pass the sector on or drop it
void nuon_aries2_device::cdi_byte(u8 data, bool top)
{
	// in I2S mode (a CD) every byte goes on, the DVD section passed by
	if (BIT(m_cdi_config, CONFIG_I2S))
	{
		if (BIT(m_cdi_config, CONFIG_ENABLE))
			cdi_queue(data, top);
		return;
	}
	if (top)
		m_cdi_sector_pos = 0;
	else if (m_cdi_sector_pos == SECTOR_NONE)
		return;

	u16 const pos = m_cdi_sector_pos++;
	if (pos < 4)
	{
		m_cdi_id = (m_cdi_id << 8) | data;
		if (pos < 3)
			return;

		u32 const control = m_cdi_reg[CDI_CONTROL];
		m_cdi_passing = false;
		if (BIT(m_cdi_config, CONFIG_ENABLE) && m_cdi_reg[CDI_COMMAND] == COMMAND_READ)
		{
			if (BIT(control, CONTROL_ALL_SECTORS))
				m_cdi_passing = true;
			else if ((m_cdi_id & 0xffffff) == m_cdi_reg[CDI_SECTOR])
			{
				m_cdi_passing = true;
				if (BIT(control, CONTROL_CONTINUOUS))
					m_cdi_reg[CDI_SECTOR] = (m_cdi_reg[CDI_SECTOR] + 1) & 0xffffff;
				else
					m_cdi_reg[CDI_COMMAND] = COMMAND_HALT;
			}
		}
		if (m_cdi_passing && !BIT(control, CONTROL_KILL_HEADER))
			for (int i = 0; i < 4; i++)
				cdi_queue(BIT(m_cdi_id, 24 - 8 * i, 8), !i);
		return;
	}

	if (!m_cdi_passing || pos >= SECTOR_PAYLOAD + (m_cdi_reg[CDI_POST_FILTER] & 7))
		return;
	if (BIT(m_cdi_reg[CDI_CONTROL], CONTROL_KILL_HEADER) && pos < 12)
		return;
	cdi_queue(data, BIT(m_cdi_reg[CDI_CONTROL], CONTROL_KILL_HEADER) && pos == 12);
}

void nuon_aries2_device::cdi_queue(u8 data, bool top)
{
	if (m_cdi_fifo_count == CDI_FIFO)
	{
		m_cdi_reg[CDI_STATUS] |= 1; // overflow
		return;
	}
	unsigned const i = (m_cdi_fifo_head + m_cdi_fifo_count++) % CDI_FIFO;
	m_cdi_fifo[i] = data;
	m_cdi_fifo_top[i] = top;
}

// Send a packet to the MPE, if it has room for one; the bus could carry
// one every few ticks, much faster than the drive sends
TIMER_CALLBACK_MEMBER(nuon_aries2_device::cdi_send)
{
	if (m_cdi_fifo_count < 16 || BIT(m_cdi_config, CONFIG_STOP_BUS))
		return;

	u32 packet[4] = { 0, 0, 0, 0 };
	u8 info = 0x00;
	for (int i = 0; i < 16; i++)
	{
		unsigned const j = (m_cdi_fifo_head + i) % CDI_FIFO;
		packet[i / 4] |= u32(m_cdi_fifo[j]) << (24 - 8 * (i % 4));
		if (m_cdi_fifo_top[j])
			info = 0x20 | i;
	}

	u8 const dest = BIT(m_cdi_config, 5, 7);
	if (dest < 4 && !m_mpe[dest]->comm_receive(COMM_CODED_DATA, packet, info, machine().time()))
	{
		m_cdi_timer->adjust(attotime::from_ticks(16, clock()));
		return;
	}
	for (int i = 0; i < 16; i++)
		m_cdi_fifo_top[(m_cdi_fifo_head + i) % CDI_FIFO] = false;
	m_cdi_fifo_head = (m_cdi_fifo_head + 16) % CDI_FIFO;
	m_cdi_fifo_count -= 16;
	if (m_cdi_fifo_count >= 16)
		m_cdi_timer->adjust(attotime::from_ticks(16, clock()));
}

// A packet from an MPE, as the info byte says
bool nuon_aries2_device::cdi_command(u8 from, const u32 *packet, u8 info)
{
	switch (info & 0xf0)
	{
	case 0x80:
		return comm_answer(from, COMM_CODED_DATA, m_cdi_config, 0, 0x80);

	case 0x90:
		m_cdi_config = packet[0];
		if (BIT(m_cdi_config, CONFIG_RESET))
			cdi_clear();
		return true;

	case 0xa0:
	{
		u32 const reg = BIT(packet[0], 0, 16);
		if (reg >= std::size(m_cdi_reg))
		{
			LOG("%s: coded data interface register %x, which does not exist\n", machine().describe_context(), reg);
			return BIT(packet[0], 31) || comm_answer(from, COMM_CODED_DATA, 0, 0, 0x80);
		}
		if (!BIT(packet[0], 31))
			return comm_answer(from, COMM_CODED_DATA, m_cdi_reg[reg], 0, 0x80);
		m_cdi_reg[reg] = packet[1] & 0xffffff;
		if (reg == CDI_COMMAND || (reg == CDI_CONTROL && BIT(packet[1], 0)))
			m_cdi_passing = false;
		if (reg == CDI_COMMAND && m_cdi_reg[reg] >= COMMAND_KEY_FIRST && m_cdi_reg[reg] <= COMMAND_KEY_LAST)
		{
			// a key the CSS section works out with its LFSRs, from the
			// player's master keys, which are not known: zero for now
			m_cdi_reg[CDI_KEY_OUT_LOW] = m_cdi_reg[CDI_KEY_OUT_HIGH] = 0;
			return comm_answer(from, COMM_CODED_DATA, m_cdi_reg[CDI_KEY_OUT_LOW], m_cdi_reg[CDI_KEY_OUT_HIGH], 0x80);
		}
		return true;
	}

	case 0xe0:
		// flush: what is left, padded out to a packet
		if (m_cdi_fifo_count)
		{
			while (m_cdi_fifo_count % 16)
				cdi_queue(0, false);
			m_cdi_timer->adjust(attotime::zero);
		}
		return true;
	}

	LOG("%s: coded data interface command %02x, not emulated: %08x %08x\n", machine().describe_context(), info, packet[0], packet[1]);
	return true;
}
