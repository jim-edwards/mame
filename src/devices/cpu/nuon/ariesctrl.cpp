// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the controller interface

    Two controller ports in the miscellaneous IO unit, each with a
    register to send a command word, one to send a data word, a status
    and control register, and one for the word received (port 1 at 200,
    port 2 at 210).  Writing a word to port 1 clocks out a 34-bit packet
    on both ports at once (port 2 only if it has a word waiting): a start
    bit, the command or data flag, and the 32 bits.  A device may answer
    with 34 bits, which land in the receive register; no answer reads as
    a null one.  With commSend set, words received go to an MPE over the
    Communication Bus instead, the port's number (1 or 2) in the first
    long with bit 25 set, offered again until the MPE takes them.

    The answer is there 86 bus clocks after the command goes out: on an
    N501 with 1 microsecond bus clocks, a Logitech gamepad's answers to
    port 2's polls came 87 microseconds after the MPE's write, forwarding
    included (an adapter built on an RP2040 took 105).  The time matters:
    when the BIOS starts a program it polls the controllers, clears MPE
    3's interrupts 97.6 microseconds later and then empties its receive
    buffer, and an answer arriving between the two leaves the receive
    interrupt set with nothing to receive.  A word written to port 2 alone
    waits for port 1, as on an N501.

    The bus clock's half period is preScale system clocks.

    TODO:
    - answer times that depend on the device, and the timing of the reset
      and reframe sequences, measured
*/

#include "emu.h"
#include "aries.h"

namespace {

enum : u32
{
	CTRL_CMD = 0,
	CTRL_SDATA = 1,
	CTRL_STAT = 2,
	CTRL_RDATA = 3
};

// ctrlStat
constexpr u32 STAT_TX_FULL = 1U << 31;
constexpr u32 STAT_RX_FULL = 1U << 30;
constexpr u32 STAT_RX_NULL = 1U << 29;
constexpr u32 STAT_REFRAME = 1U << 28;
constexpr u32 STAT_RESET = 1U << 27;
constexpr u32 STAT_RX_OVERFLOW = 1U << 15;
constexpr u32 STAT_SHARED = (1U << 24) | (0x7fU << 16) | 0xfff; // commSend, commID, preScale

constexpr u8 COMM_MISC_IO = 0x45;

// a packet out, the device's time to answer and its packet back, in bus
// clocks (measured with a Logitech gamepad)
constexpr u32 CTRL_EXCHANGE_BITS = 34 + 18 + 34;

// set in the first long of every answer an N501 forwards
constexpr u32 CTRL_FORWARD_FLAG = 1U << 25;

// ticks before a word refused by its MPE is offered again
constexpr u32 CTRL_FORWARD_RETRY = 16;

} // anonymous namespace

u32 nuon_aries2_device::ctrl_read(u32 reg)
{
	int const port = BIT(reg, 4);
	switch (reg & 15)
	{
	case CTRL_STAT:
		return (m_ctrl_busy ? STAT_TX_FULL : 0) | m_ctrl_flags[port] | m_ctrl_shared;
	case CTRL_RDATA:
		if (!machine().side_effects_disabled())
			m_ctrl_flags[port] &= ~STAT_RX_FULL;
		return m_ctrl_rx[port];
	default:
		return 0;
	}
}

void nuon_aries2_device::ctrl_write(u32 reg, u32 data)
{
	int const port = BIT(reg, 4);
	attotime const bit = attotime::from_ticks(2 * std::max<u32>(BIT(m_ctrl_shared, 0, 12), 1), clock() / 2);
	switch (reg & 15)
	{
	case CTRL_CMD:
	case CTRL_SDATA:
		m_ctrl_tx[port] = data;
		m_ctrl_tx_command[port] = (reg & 15) == CTRL_CMD;
		m_ctrl_tx_pending[port] = true;
		// port 2 goes out with port 1
		if (port == 0 && !m_ctrl_busy)
		{
			m_ctrl_busy = true;
			m_ctrl_timer->adjust(bit * CTRL_EXCHANGE_BITS);
		}
		break;
	case CTRL_STAT:
		m_ctrl_shared = data & STAT_SHARED;
		if (data & STAT_RX_OVERFLOW)
			m_ctrl_flags[port] &= ~STAT_RX_OVERFLOW;
		if (data & (STAT_RESET | STAT_REFRAME))
		{
			// at least 34 bits of ones (reset) or zeros (reframe)
			if (data & STAT_RESET)
				for (int p = 0; p < 2; p++)
					if (!m_ctrl_reset.isnull())
						m_ctrl_reset(p);
			m_ctrl_tx_pending[0] = m_ctrl_tx_pending[1] = false;
			m_ctrl_busy = true;
			m_ctrl_timer->adjust(bit * 34);
		}
		break;
	}
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::ctrl_done)
{
	m_ctrl_busy = false;
	for (int port = 0; port < 2; port++)
	{
		if (!m_ctrl_tx_pending[port])
			continue;
		m_ctrl_tx_pending[port] = false;
		u32 answer = 0;
		bool const answered = !m_ctrl_exchange.isnull() && m_ctrl_exchange(port, m_ctrl_tx_command[port], m_ctrl_tx[port], answer);
		if (m_ctrl_flags[port] & STAT_RX_FULL)
			m_ctrl_flags[port] |= STAT_RX_OVERFLOW;
		m_ctrl_rx[port] = answered ? answer : 0;
		m_ctrl_flags[port] = (m_ctrl_flags[port] & STAT_RX_OVERFLOW) | STAT_RX_FULL | (answered ? 0 : STAT_RX_NULL);
	}
	ctrl_forward(0);
}

// With commSend, a word received goes to its MPE as soon as the MPE takes
// it, port 1's first
TIMER_CALLBACK_MEMBER(nuon_aries2_device::ctrl_forward)
{
	u32 const target = BIT(m_ctrl_shared, 16, 7);
	if (!BIT(m_ctrl_shared, 24) || target >= 4)
		return;
	for (int port = 0; port < 2; port++)
	{
		if (!(m_ctrl_flags[port] & STAT_RX_FULL))
			continue;
		if (m_ctrl_flags[port] & STAT_RX_NULL)
		{
			// no answer: nothing to send
			m_ctrl_flags[port] &= ~STAT_RX_FULL;
			continue;
		}
		u32 const packet[4] = { CTRL_FORWARD_FLAG | u32(port + 1), m_ctrl_rx[port], 0, 0 };
		if (!m_mpe[target]->comm_receive(COMM_MISC_IO, packet, 0, machine().time()))
		{
			m_ctrl_forward_timer->adjust(attotime::from_ticks(CTRL_FORWARD_RETRY, clock() / 2));
			return;
		}
		m_ctrl_flags[port] &= ~STAT_RX_FULL;
	}
}
