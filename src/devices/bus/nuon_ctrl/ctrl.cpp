// license:BSD-3-Clause
// copyright-holders:James Edwards
/**********************************************************************

    VM Labs NUON controller port

**********************************************************************/

#include "emu.h"
#include "ctrl.h"

#include "gamepad.h"


DEFINE_DEVICE_TYPE(NUON_CONTROL_PORT, nuon_control_port_device, "nuon_control_port", "NUON controller port")


device_nuon_control_port_interface::device_nuon_control_port_interface(machine_config const &mconfig, device_t &device)
	: device_interface(device, "nuonctrl")
{
}

device_nuon_control_port_interface::~device_nuon_control_port_interface()
{
}


nuon_control_port_device::nuon_control_port_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock)
	: device_t(mconfig, NUON_CONTROL_PORT, tag, owner, clock)
	, device_single_card_slot_interface<device_nuon_control_port_interface>(mconfig, *this)
	, m_device(nullptr)
{
}

nuon_control_port_device::~nuon_control_port_device()
{
}

void nuon_control_port_device::device_start()
{
	m_device = get_card_device();
}

bool nuon_control_port_device::exchange(bool command, u32 data, u32 &answer)
{
	return m_device && m_device->exchange(command, data, answer);
}

void nuon_control_port_device::reset_devices()
{
	if (m_device)
		m_device->reset_device();
}


void nuon_control_port_devices(device_slot_interface &device)
{
	device.option_add("gamepad", NUON_GAMEPAD);
	device.option_add("logitech", NUON_LOGITECH_GAMEPAD);
}
