// license:BSD-3-Clause
// copyright-holders:James Edwards
/**********************************************************************

    NUON controllers: Polyface gamepads

    Each command is one 32-bit word: the device's ID in bits 31-27 (0 for
    every device), an immediate write flag in bit 26 and a read flag in
    bit 25, the command in bits 24-17, a byte count in bits 15-9, a data
    byte in bits 8-1 (bit 8 also marks a transfer of more bytes) and
    parity in bit 0.  The NUON's BIOS finds devices with commands to all
    of them: whether any is there without an ID (alive), its magic number
    and properties (probe), then gives it an ID (brand).  It then asks
    every device which has something to report (request) and talks to
    each by its ID: its configuration, its switches, a state handshake,
    and its analog channels (choose one, then read it once the device
    reports the conversion done).  Most answers are one or two data bytes
    in the upper bits followed by their CRC-16 (polynomial 8005).

    The BIOS works out the device's properties (the CTRLR_ bits programs
    see) from three bytes: the answer to an analog read of channel 0 and
    those to the configuration and high switch commands.  It then reads
    the switches, the analog channels 2-5 in turn and the quadrature
    counters for every device, whatever it has.  Stick 1 is stored as its
    reading less 80, with Y turned over (80 less the reading, so up is
    positive), stick 2 as it is read, and the two quadrature bytes (X,
    then Y) as they come.  Tempest 3000 moves its claw by the change in
    the X count from one of its frames to the next.

    Two devices: a gamepad with two sticks and a spinner, as the Polyface
    adapters built for the N501 give them (the BIOS takes the properties
    as 103f), and the Logitech gamepad for NUON: one analog stick and all
    the buttons, 1f as an N501 reports a real one (its three bytes here
    are ones the BIOS takes as 1f, not read from a real pad).  On an N501
    a Logitech pad rests at about -6, +5 and reaches about 90 to 100 from
    the middle.

    TODO:
    - several devices on one port, addressed by their IDs
    - other controller types (mice, wheels, throttles), and the real
      controllers' own answers to the probe

**********************************************************************/

#include "emu.h"
#include "gamepad.h"

#include <bit>


namespace {

// commands, by bits 24-17
enum : u8
{
	CMD_STATE = 0x99,
	CMD_ADD_REQUEST = 0x27,
	CMD_CONFIG = 0x25,
	CMD_SWITCH_LOW = 0x30,
	CMD_SWITCH_HIGH = 0x31,
	CMD_QUAD_X = 0x32,
	CMD_CHANNEL = 0x34,
	CMD_ANALOG = 0x35,
	CMD_ALIVE = 0x80,
	CMD_REQUEST = 0x84,
	CMD_ERROR = 0x88,
	CMD_MAGIC = 0x90,
	CMD_PROBE = 0x94,
	CMD_RESET = 0xb1,
	CMD_BRAND = 0xb4
};

// analog channels
enum : u8 { CHANNEL_NONE = 0, CHANNEL_MODE = 1, CHANNEL_X1 = 2, CHANNEL_Y1 = 3, CHANNEL_X2 = 4, CHANNEL_Y2 = 5 };

// the probe answer: a default configuration, version 11, type 3
constexpr u32 PROBE = (1U << 31) | (11U << 24) | (3U << 16);

constexpr u32 MAGIC = 0x4a554445;

class nuon_gamepad_device_base : public device_t, public device_nuon_control_port_interface
{
public:
	virtual bool exchange(bool command, u32 data, u32 &answer) override;
	virtual void reset_device() override;

protected:
	// mode, config and high switches: the three bytes the BIOS takes the
	// device's properties from
	nuon_gamepad_device_base(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock, u8 mode, u8 config, u8 switches);

	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	static u32 with_crc(u32 value, int bytes);
	u8 analog(u8 channel) const;

	required_ioport m_buttons;
	optional_ioport_array<4> m_sticks;
	optional_ioport m_spinner;

	u8 const m_mode, m_config, m_switches;

	bool m_branded;
	u8 m_id;
	u8 m_channel;
	bool m_atod_done;
	u16 m_state;
};

class nuon_gamepad_device : public nuon_gamepad_device_base
{
public:
	nuon_gamepad_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
};

class nuon_logitech_device : public nuon_gamepad_device_base
{
public:
	nuon_logitech_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
};

static INPUT_PORTS_START( nuon_buttons )
	PORT_START("BUTTONS")
	PORT_BIT( 0x0001, IP_ACTIVE_HIGH, IPT_BUTTON6 ) PORT_NAME("%p C Right")
	PORT_BIT( 0x0002, IP_ACTIVE_HIGH, IPT_BUTTON5 ) PORT_NAME("%p C Up")
	PORT_BIT( 0x0004, IP_ACTIVE_HIGH, IPT_BUTTON7 ) PORT_NAME("%p C Left")
	PORT_BIT( 0x0008, IP_ACTIVE_HIGH, IPT_BUTTON2 ) PORT_NAME("%p B")
	PORT_BIT( 0x0010, IP_ACTIVE_HIGH, IPT_BUTTON4 ) PORT_NAME("%p R")
	PORT_BIT( 0x0020, IP_ACTIVE_HIGH, IPT_BUTTON3 ) PORT_NAME("%p L")
	PORT_BIT( 0x0100, IP_ACTIVE_HIGH, IPT_JOYSTICK_RIGHT ) PORT_8WAY
	PORT_BIT( 0x0200, IP_ACTIVE_HIGH, IPT_JOYSTICK_UP ) PORT_8WAY
	PORT_BIT( 0x0400, IP_ACTIVE_HIGH, IPT_JOYSTICK_LEFT ) PORT_8WAY
	PORT_BIT( 0x0800, IP_ACTIVE_HIGH, IPT_JOYSTICK_DOWN ) PORT_8WAY
	PORT_BIT( 0x1000, IP_ACTIVE_HIGH, IPT_SELECT ) PORT_NAME("%p NUON")
	PORT_BIT( 0x2000, IP_ACTIVE_HIGH, IPT_START )
	PORT_BIT( 0x4000, IP_ACTIVE_HIGH, IPT_BUTTON1 ) PORT_NAME("%p A")
	PORT_BIT( 0x8000, IP_ACTIVE_HIGH, IPT_BUTTON8 ) PORT_NAME("%p C Down")

	// stick 1: the BIOS takes a low Y reading as up, and keeps 80 less it,
	// so 0 would turn into full down
	PORT_START("STICK0")
	PORT_BIT( 0xff, 0x80, IPT_AD_STICK_X ) PORT_SENSITIVITY(50) PORT_KEYDELTA(16)
	PORT_START("STICK1")
	PORT_BIT( 0xff, 0x80, IPT_AD_STICK_Y ) PORT_MINMAX(0x01, 0xff) PORT_SENSITIVITY(50) PORT_KEYDELTA(16)
INPUT_PORTS_END

static INPUT_PORTS_START( nuon_gamepad )
	PORT_INCLUDE( nuon_buttons )

	PORT_START("STICK2")
	PORT_BIT( 0xff, 0x80, IPT_AD_STICK_Z ) PORT_NAME("%p Stick 2 X") PORT_SENSITIVITY(50) PORT_KEYDELTA(16)
	PORT_START("STICK3")
	PORT_BIT( 0xff, 0x80, IPT_PADDLE_V ) PORT_NAME("%p Stick 2 Y") PORT_SENSITIVITY(50) PORT_KEYDELTA(16)

	PORT_START("SPINNER")
	PORT_BIT( 0xff, 0x00, IPT_DIAL ) PORT_SENSITIVITY(50) PORT_KEYDELTA(8)
INPUT_PORTS_END

static INPUT_PORTS_START( nuon_logitech )
	PORT_INCLUDE( nuon_buttons )
INPUT_PORTS_END

nuon_gamepad_device_base::nuon_gamepad_device_base(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock, u8 mode, u8 config, u8 switches)
	: device_t(mconfig, type, tag, owner, clock)
	, device_nuon_control_port_interface(mconfig, *this)
	, m_buttons(*this, "BUTTONS")
	, m_sticks(*this, "STICK%u", 0U)
	, m_spinner(*this, "SPINNER")
	, m_mode(mode)
	, m_config(config)
	, m_switches(switches)
{
}

nuon_gamepad_device::nuon_gamepad_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: nuon_gamepad_device_base(mconfig, NUON_GAMEPAD, tag, owner, clock, 0x9d, 0xc0, 0xc0)
{
}

ioport_constructor nuon_gamepad_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(nuon_gamepad);
}

nuon_logitech_device::nuon_logitech_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: nuon_gamepad_device_base(mconfig, NUON_LOGITECH_GAMEPAD, tag, owner, clock, 0xb9, 0x80, 0x80)
{
}

ioport_constructor nuon_logitech_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(nuon_logitech);
}

void nuon_gamepad_device_base::device_start()
{
	save_item(NAME(m_branded));
	save_item(NAME(m_id));
	save_item(NAME(m_channel));
	save_item(NAME(m_atod_done));
	save_item(NAME(m_state));
}

void nuon_gamepad_device_base::device_reset()
{
	reset_device();
}

void nuon_gamepad_device_base::reset_device()
{
	m_branded = false;
	m_id = 0;
	m_channel = 0;
	m_atod_done = false;
	m_state = 0;
}

// the value's bytes at the top, then their CRC-16
u32 nuon_gamepad_device_base::with_crc(u32 value, int bytes)
{
	u16 crc = 0;
	u32 word = 0;
	for (int i = 0; i < bytes; i++)
	{
		u8 const byte = value >> ((bytes - 1 - i) * 8);
		word |= u32(byte) << ((3 - i) * 8);
		crc ^= u16(byte) << 8;
		for (int b = 0; b < 8; b++)
			crc = (crc & 0x8000) ? (crc << 1) ^ 0x8005 : crc << 1;
	}
	return word | (u32(crc) << ((2 - bytes) * 8));
}

// a channel's reading: the middle of the range for a control the device
// does not have
u8 nuon_gamepad_device_base::analog(u8 channel) const
{
	unsigned const stick = channel - CHANNEL_X1;
	return (stick < m_sticks.size() && m_sticks[stick]) ? m_sticks[stick]->read() : 0x80;
}

bool nuon_gamepad_device_base::exchange(bool command, u32 data, u32 &answer)
{
	u8 const to = BIT(data, 27, 5);
	bool const read = BIT(data, 25);
	u8 const cmd = BIT(data, 17, 8);
	u8 const count = BIT(data, 9, 7);
	u8 const arg = BIT(data, 1, 7);

	if (!to)
	{
		// to every device: finding them and giving them IDs
		switch (cmd)
		{
		case CMD_RESET:
			if (!count && !arg)
				reset_device();
			return false;
		case CMD_ALIVE:
			// a bit for each device with an ID, bit 0 for one without
			answer = m_branded ? 1U << m_id : 1;
			return true;
		case CMD_ERROR:
			if (count != 4 || arg != 0x40)
				return false;
			answer = 0;
			return true;
		case CMD_REQUEST:
			// a bit for each device with something to report
			if (count != 4 || arg != 0x40)
				return false;
			answer = (m_branded && m_atod_done) ? 1U << m_id : 0;
			return true;
		case CMD_MAGIC:
			if (m_branded)
				return false;
			answer = MAGIC;
			return true;
		case CMD_PROBE:
			if (m_branded)
				return false;
			answer = PROBE | (std::popcount(PROBE) & 1); // even parity
			return true;
		case CMD_BRAND:
			if (m_branded || count)
				return false;
			m_id = arg & 0x1f;
			m_branded = true;
			return false;
		}
		return false;
	}
	if (!m_branded || to != m_id)
		return false;

	switch (cmd)
	{
	case CMD_STATE:
		if (count != 1)
			return false;
		if (!read)
		{
			m_state = (m_state << 8) | arg;
			return false;
		}
		answer = (m_state == 0x4151) ? 0xd102e600 : 0xc0028000;
		return true;
	case CMD_CHANNEL:
		// the conversion is done at once, and reported
		if (count != 1)
			return false;
		m_channel = arg;
		m_atod_done = true;
		return false;
	case CMD_ANALOG:
		// the device's mode, or a reading
		if (count != 1 || arg)
			return false;
		answer = with_crc(m_channel <= CHANNEL_MODE ? m_mode : analog(m_channel), 1);
		return true;
	case CMD_ADD_REQUEST:
		if (!read)
			return false;
		answer = with_crc(m_channel == CHANNEL_MODE ? 0xf4 : 0xf6, 1);
		m_atod_done = false;
		return true;
	case CMD_CONFIG:
	case CMD_SWITCH_HIGH:
		if (count != 1 || arg)
			return false;
		answer = with_crc(cmd == CMD_CONFIG ? m_config : m_switches, 1);
		return true;
	case CMD_SWITCH_LOW:
		if (count != 2 || arg)
			return false;
		answer = with_crc(0x0080 | m_buttons->read(), 2);
		return true;
	case CMD_QUAD_X:
		// the quadrature counts, X and Y
		if (count != 2 || arg)
			return false;
		answer = with_crc(m_spinner ? m_spinner->read() << 8 : 0, 2);
		return true;
	}
	return false;
}

} // anonymous namespace


DEFINE_DEVICE_TYPE_PRIVATE(NUON_GAMEPAD, device_nuon_control_port_interface, nuon_gamepad_device, "nuon_gamepad", "NUON gamepad (two sticks and a spinner)")
DEFINE_DEVICE_TYPE_PRIVATE(NUON_LOGITECH_GAMEPAD, device_nuon_control_port_interface, nuon_logitech_device, "nuon_logitech", "Logitech Gamepad for NUON")
