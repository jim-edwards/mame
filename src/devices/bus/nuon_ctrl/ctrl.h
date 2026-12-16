// license:BSD-3-Clause
// copyright-holders:James Edwards
/**********************************************************************

    VM Labs NUON controller port

    A four-pin port (power, ground, clock from the NUON, bidirectional
    data) carrying the Polyface protocol: the NUON clocks out 34-bit
    words (a start bit, a command or data flag, 32 bits) and a device may
    answer with 34 bits of its own.  Several devices can share a port.

**********************************************************************/

#ifndef MAME_BUS_NUON_CTRL_CTRL_H
#define MAME_BUS_NUON_CTRL_CTRL_H

#pragma once


class device_nuon_control_port_interface;

class nuon_control_port_device : public device_t, public device_single_card_slot_interface<device_nuon_control_port_interface>
{
public:
	template <typename T>
	nuon_control_port_device(machine_config const &mconfig, char const *tag, device_t *owner, T &&opts, char const *dflt)
		: nuon_control_port_device(mconfig, tag, owner, 0)
	{
		set_options(std::forward<T>(opts), dflt, false);
	}

	nuon_control_port_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0);
	virtual ~nuon_control_port_device();

	// a word clocked out to the port; true and the answer if a device answers
	bool exchange(bool command, u32 data, u32 &answer);

	// 34 bits of ones, which reset every device on the port
	void reset_devices();

protected:
	virtual void device_start() override ATTR_COLD;

	device_nuon_control_port_interface *m_device;
};


class device_nuon_control_port_interface : public device_interface
{
public:
	virtual ~device_nuon_control_port_interface();

	virtual bool exchange(bool command, u32 data, u32 &answer) { return false; }
	virtual void reset_device() { }

protected:
	device_nuon_control_port_interface(machine_config const &mconfig, device_t &device);
};


DECLARE_DEVICE_TYPE(NUON_CONTROL_PORT, nuon_control_port_device)

void nuon_control_port_devices(device_slot_interface &device);

#endif // MAME_BUS_NUON_CTRL_CTRL_H
