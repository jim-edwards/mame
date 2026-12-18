// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the serial peripheral bus

    An I2C master and slave on GPIO 2 (SCL) and 3 (SDA), driven over the
    Communication Bus (unit 4B).  The info byte of a packet gives the
    register, with bit 7 set to read it.  A read is answered with a
    packet laid out as the register is written; the HAL does not look at
    the answer's info byte, which here is the request's.

      00  master command: eight 16-bit fields, the first in the top half of
          the first long, each a type in bits 8-10 and a byte in bits 0-7.
          Types: 0 end, 1 send the byte, 2 receive one, 3 send it after a
          start condition, 4 send it and then a stop condition, 5 receive
          one and then send a stop condition, 6 send it after a repeated
          start (Aries 3 only).  Reading it back gives the bytes received.
      01  master status, in the last long: bit 31 abort, 30 400 kbit/s
          (else 100), 29 no arbitration, 28 a command came while busy, 27 a
          byte was not acknowledged, 26 arbitration was lost; bits 0-3 how
          many bytes of the command are left
      10  slave transmit data, 11 slave receive data, 12 slave status (bits
          24-30 its address, 0x42 by default), 20 input hysteresis

    The master interrupts the MPEs (intsrc bit 20) when a command is done.
    It drives the lines through the spb_scl and spb_sda callbacks, open
    drain (1 lets a line float high), and reads SDA through spb_sda_in.

    TODO:
    - the slave, and clock stretching
    - arbitration and the abort bit beyond stopping the master
*/

#include "emu.h"
#include "aries.h"

#define VERBOSE 0
#include "logmacro.h"

namespace {

constexpr u8 COMM_SERIAL_BUS = 0x4b;

enum : u8
{
	SPB_MASTER_COMMAND = 0x00,
	SPB_MASTER_STATUS = 0x01,
	SPB_SLAVE_TX = 0x10,
	SPB_SLAVE_RX = 0x11,
	SPB_SLAVE_STATUS = 0x12,
	SPB_HYSTERESIS = 0x20
};

// spbMasterStatus
constexpr int STATUS_ABORT = 31;
constexpr int STATUS_FAST = 30;
constexpr int STATUS_NOT_EMPTY = 28;
constexpr int STATUS_NACK = 27;

// command field types
enum : u8
{
	TYPE_END = 0,
	TYPE_SEND,
	TYPE_RECEIVE,
	TYPE_START_SEND,
	TYPE_SEND_STOP,
	TYPE_RECEIVE_STOP
};

constexpr u32 INT_SERIAL_BUS = 1U << 20;

} // anonymous namespace

void nuon_aries2_device::spb_start()
{
	m_spb_timer = timer_alloc(FUNC(nuon_aries2_device::spb_done), this);
	save_item(NAME(m_spb_command));
	save_item(NAME(m_spb_status));
	save_item(NAME(m_spb_slave_tx));
	save_item(NAME(m_spb_slave_status));
	save_item(NAME(m_spb_bytes));
	save_item(NAME(m_spb_bit_time));
}

void nuon_aries2_device::spb_reset()
{
	std::fill(std::begin(m_spb_command), std::end(m_spb_command), 0);
	m_spb_status = 0;
	m_spb_slave_tx = 0;
	m_spb_slave_status = 0x42 << 24;
	m_spb_bytes = 0;
	m_spb_bit_time = attotime::from_hz(100'000);
	m_spb_timer->adjust(attotime::never);
	m_spb_sda(1);
	m_spb_scl(1);
}

bool nuon_aries2_device::spb_command(u8 from, const u32 *packet, u8 info)
{
	u8 const reg = info & 0x7f;
	if (BIT(info, 7))
	{
		u32 answer[4] = { 0, 0, 0, 0 };
		switch (reg)
		{
		case SPB_MASTER_COMMAND:
			std::copy(std::begin(m_spb_command), std::end(m_spb_command), answer);
			break;
		case SPB_MASTER_STATUS:
			answer[3] = m_spb_status | spb_bytes_left();
			break;
		case SPB_SLAVE_TX:
			answer[3] = m_spb_slave_tx;
			break;
		case SPB_SLAVE_STATUS:
			answer[3] = m_spb_slave_status;
			break;
		case SPB_SLAVE_RX:
			break;
		default:
			LOG("%s: serial bus register %02x read, which does not exist\n", machine().describe_context(), reg);
			break;
		}
		if (from >= 4)
			return true;
		return m_mpe[from]->comm_receive(COMM_SERIAL_BUS, answer, info, m_mpe[from]->local_time() + m_mpe[from]->clocks_to_attotime(18));
	}

	switch (reg)
	{
	case SPB_MASTER_COMMAND:
		if (spb_bytes_left())
			m_spb_status |= 1U << STATUS_NOT_EMPTY;
		else if (!BIT(m_spb_status, STATUS_ABORT))
		{
			std::copy(packet, packet + 4, m_spb_command);
			spb_transfer();
		}
		break;
	case SPB_MASTER_STATUS:
		m_spb_status = packet[3] & 0xfc000000;
		if (BIT(m_spb_status, STATUS_ABORT))
		{
			m_spb_timer->adjust(attotime::never);
			m_spb_bytes = 0;
		}
		break;
	case SPB_SLAVE_TX:
		m_spb_slave_tx = packet[3];
		break;
	case SPB_SLAVE_STATUS:
		m_spb_slave_status = packet[3] & 0xffe00000;
		break;
	case SPB_HYSTERESIS:
		break;
	default:
		LOG("%s: serial bus register %02x = %08x, which does not exist\n", machine().describe_context(), reg, packet[3]);
		break;
	}
	return true;
}

// Run a master command on the lines at once; the master reports it done,
// and interrupts, after the time the bits take on the bus
void nuon_aries2_device::spb_transfer()
{
	unsigned bytes = 0, bits = 0;
	for (int i = 0; i < 8; i++)
	{
		u32 &word = m_spb_command[i / 2];
		int const shift = BIT(i, 0) ? 0 : 16;
		u8 const type = BIT(word, shift + 8, 3);
		u8 data = BIT(word, shift, 8);
		bool ack = true;

		switch (type)
		{
		case TYPE_SEND:
			ack = spb_send(data);
			break;
		case TYPE_RECEIVE:
			data = spb_receive(true);
			break;
		case TYPE_START_SEND:
			spb_start_condition();
			ack = spb_send(data);
			bits++;
			break;
		case TYPE_SEND_STOP:
			ack = spb_send(data);
			spb_stop_condition();
			bits++;
			break;
		case TYPE_RECEIVE_STOP:
			data = spb_receive(false);
			spb_stop_condition();
			bits++;
			break;
		default:
			if (type != TYPE_END)
				LOG("%s: serial bus command type %d, not on Aries 2\n", machine().describe_context(), type);
			i = 8;
			continue;
		}
		word = (word & ~(0xffU << shift)) | (u32(data) << shift);
		bytes++;
		bits += 9;
		if (!ack)
		{
			LOG("%s: serial bus byte %02x not acknowledged\n", machine().describe_context(), data);
			m_spb_status |= 1U << STATUS_NACK;
			spb_stop_condition();
			break;
		}
	}

	m_spb_bytes = bytes;
	m_spb_bit_time = attotime::from_hz(BIT(m_spb_status, STATUS_FAST) ? 400'000 : 100'000);
	m_spb_timer->adjust(m_spb_bit_time * bits);
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::spb_done)
{
	m_spb_bytes = 0;
	for (auto &mpe : m_mpe)
		mpe->raise_interrupt(INT_SERIAL_BUS);
}

// bytesToSend: counts down as the bytes go out
u32 nuon_aries2_device::spb_bytes_left()
{
	if (!m_spb_bytes)
		return 0;
	attotime const left = m_spb_timer->remaining();
	u32 const n = u32(left.as_double() / (m_spb_bit_time.as_double() * 9)) + 1;
	return std::min<u32>(n, m_spb_bytes);
}

void nuon_aries2_device::spb_start_condition()
{
	m_spb_sda(1);
	m_spb_scl(1);
	m_spb_sda(0);
	m_spb_scl(0);
}

void nuon_aries2_device::spb_stop_condition()
{
	m_spb_sda(0);
	m_spb_scl(1);
	m_spb_sda(1);
}

// a byte out, most significant bit first; whether the slave pulled SDA
// low for the acknowledge
bool nuon_aries2_device::spb_send(u8 data)
{
	for (int i = 7; i >= 0; i--)
	{
		m_spb_sda(BIT(data, i));
		m_spb_scl(1);
		m_spb_scl(0);
	}
	m_spb_sda(1);
	m_spb_scl(1);
	bool const ack = !m_spb_sda_in();
	m_spb_scl(0);
	return ack;
}

// a byte in, acknowledged or not
u8 nuon_aries2_device::spb_receive(bool ack)
{
	u8 data = 0;
	m_spb_sda(1);
	for (int i = 0; i < 8; i++)
	{
		m_spb_scl(1);
		data = (data << 1) | (m_spb_sda_in() ? 1 : 0);
		m_spb_scl(0);
	}
	m_spb_sda(ack ? 0 : 1);
	m_spb_scl(1);
	m_spb_scl(0);
	m_spb_sda(1);
	return data;
}
