// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2 (Motorola MMP-L3C)

    Four MPEs (see nuon.h) plus the units they share: two system buses,
    the Communication Bus, video, audio, DMA and miscellaneous IO.
*/

#ifndef MAME_CPU_NUON_ARIES_H
#define MAME_CPU_NUON_ARIES_H

#pragma once

#include "nuon.h"

class screen_device;

class nuon_aries2_device : public device_t, public device_memory_interface, public device_sound_interface
{
public:
	// the two buses the MPEs reach by DMA
	enum
	{
		AS_MAIN_BUS = 0,  // media SDRAM and the MPEs
		AS_OTHER_BUS      // system bus memory, boot flash, IO and the MPEs
	};

	nuon_aries2_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	nuon_mpe_device &mpe(int n) { return *m_mpe[n]; }

	// the picture the video output unit sends (ariesvideo.cpp)
	u32 screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	// the two controller ports (ariesctrl.cpp): a word clocked out to a
	// port, a command or data, and whether a device answered and with
	// what; and 34 bits of ones, which reset the port's devices
	using ctrl_exchange_delegate = device_delegate<bool (int port, bool command, u32 data, u32 &answer)>;
	using ctrl_reset_delegate = device_delegate<void (int port)>;
	template <typename... T> void set_ctrl_exchange(T &&... args) { m_ctrl_exchange.set(std::forward<T>(args)...); }
	template <typename... T> void set_ctrl_reset(T &&... args) { m_ctrl_reset.set(std::forward<T>(args)...); }

	// the coded data interface (ariescdi.cpp): whether it can take 16 more
	// bytes (CVREQ), and bytes from the drive, the first of them the top
	// of a sector (CVTOP) when top is set
	bool cdi_request() const;
	void cdi_write(const u8 *data, unsigned count, bool top);

	// the serial peripheral bus (ariesspb.cpp): SCL (GPIO 2) and SDA
	// (GPIO 3), open drain, and SDA as the bus holds it
	auto spb_scl() { return m_spb_scl.bind(); }
	auto spb_sda() { return m_spb_sda.bind(); }
	auto spb_sda_in() { return m_spb_sda_in.bind(); }

	// general purpose IO pins 0-15, as software drives them
	template <unsigned N> auto gpio_out() { return m_gpio_out[N].bind(); }

	// the audio output (ariesaudio.cpp): the audio master clock (X_aclk),
	// in Hz; outputs 0 and 1 are the main left and right channels
	void set_audio_clock(u32 clock);

protected:
	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	// device_memory_interface implementation
	virtual space_config_vector memory_space_config() const override;

	// device_sound_interface implementation
	virtual void sound_stream_update(sound_stream &stream) override;

private:
	void main_bus_map(address_map &map) ATTR_COLD;
	void other_bus_map(address_map &map) ATTR_COLD;

	u32 mpe_r(offs_t offset, u32 mem_mask);
	void mpe_w(offs_t offset, u32 data, u32 mem_mask);
	u32 other_io_r(offs_t offset);
	void other_io_w(offs_t offset, u32 data, u32 mem_mask);

	// the buses as the MPEs' caches reach them
	u32 bus_read(u32 addr);
	void bus_write(u32 addr, u32 data);

	// DMA (ariesdma.cpp)
	static u32 pixel_offset(u32 xsize, u32 x, u32 y, int bits, bool cluster, bool z_tiles, bool &low_nibble);
	attotime dma_request(u8 mpe, bool other_bus, u32 command);
	u32 dma_linear(u8 mpe, bool other_bus, const u32 *cmd);
	u32 dma_pixel(u8 mpe, const u32 *cmd);
	u32 dma_internal(u8 mpe, u32 flags, u32 addr) const;
	bool dma_fits(u32 addr) const;

	// the Communication Bus and the IO units on it, which hold their
	// registers (longs, by register address / 4)
	static constexpr unsigned IO_UNITS = 11, IO_REGS = 0x400;
	bool comm_send(u8 from, u8 target, const u32 *packet, u8 info);
	bool comm_answer(u8 from, u8 unit, u32 first, u32 second, u8 info = 0);
	u32 io_read(u8 from, u8 unit, u32 reg);
	void io_write(u8 unit, u32 reg, u32 data);
	u32 misc_io_read(u32 reg);
	void misc_io_write(u32 reg, u32 data);

	// the video output unit (ariesvideo.cpp)
	u32 video_out_read(u8 from, u32 reg);
	void video_out_write(u32 reg, u32 data);
	void video_out_write_mode2(u32 packed);
	bool dmac_command(u32 command, u32 &result);
	static u32 ycrcb_to_rgb(u32 ycrcb);
	struct video_channel;
	video_channel video_setup(bool overlay);
	u32 video_pixel(const video_channel &c, u32 mx, u32 my, bool overlay);
	TIMER_CALLBACK_MEMBER(video_beam);
	void start_video_beam();
	u32 video_hlen();
	u32 video_vlen();
	u32 &vdg(u32 reg) { return m_io[0][reg & (IO_REGS - 1)]; }

	// the controller interface, in the miscellaneous IO unit
	u32 ctrl_read(u32 reg);
	void ctrl_write(u32 reg, u32 data);
	TIMER_CALLBACK_MEMBER(ctrl_done);
	TIMER_CALLBACK_MEMBER(ctrl_forward);

	// the coded data interface (74)
	static constexpr unsigned CDI_FIFO = 64; // a guess: its size is not known
	static constexpr u16 SECTOR_NONE = 0xffff;
	void cdi_start();
	void cdi_reset();
	void cdi_clear();
	void cdi_byte(u8 data, bool top);
	void cdi_queue(u8 data, bool top);
	bool cdi_command(u8 from, const u32 *packet, u8 info);
	TIMER_CALLBACK_MEMBER(cdi_send);

	// the serial peripheral bus (75)
	void spb_start();
	void spb_reset();
	bool spb_command(u8 from, const u32 *packet, u8 info);
	void spb_transfer();
	TIMER_CALLBACK_MEMBER(spb_done);
	u32 spb_bytes_left();
	void spb_start_condition();
	void spb_stop_condition();
	bool spb_send(u8 data);
	u8 spb_receive(bool ack);

	// the audio output unit (67)
	void audio_start();
	void audio_reset();
	u32 audio_read(u32 reg);
	void audio_write(u32 reg, u32 data);
	u32 audio_rate();
	void audio_set_rate();
	unsigned audio_frame(unsigned &value) const;
	u32 audio_buffer_size() const;
	bool audio_running();
	void audio_schedule();
	TIMER_CALLBACK_MEMBER(audio_boundary);
	u32 &audio(u32 reg) { return m_io[2][reg & (IO_REGS - 1)]; }
	u32 audio(u32 reg) const { return m_io[2][reg & (IO_REGS - 1)]; }

	// general purpose IO pins 0-15 (gpioCtrl0-1, gpioAt0-1)
	void gpio_write(int group, u32 data, bool atomic);
	u32 gpio_read(int group);

	// the miscellaneous IO unit (69) and its system timers
	u32 &misc(u32 reg) { return m_io[4][reg & (IO_REGS - 1)]; }
	TIMER_CALLBACK_MEMBER(system_timer);
	void start_system_timer(int n);
	u32 system_timer_count(int n);
	attotime system_timer_period(int n);

	address_space_config m_main_bus_config;
	address_space_config m_other_bus_config;

	required_device_array<nuon_mpe_device, 4> m_mpe;

	// when the Main Bus, and each MPE's Other Bus transfers, are free again
	attotime m_main_bus_free, m_other_bus_free[4];

	u32 m_io[IO_UNITS][IO_REGS];
	u32 m_io_packed[IO_UNITS][64];   // four-at-a-time writes, by number
	emu_timer *m_system_timer[3];
	emu_timer *m_video_beam;

	ctrl_exchange_delegate m_ctrl_exchange;
	ctrl_reset_delegate m_ctrl_reset;
	emu_timer *m_ctrl_timer;
	emu_timer *m_ctrl_forward_timer;
	u32 m_ctrl_tx[2];        // the word to send on each port
	bool m_ctrl_tx_command[2];
	bool m_ctrl_tx_pending[2];
	u32 m_ctrl_rx[2];        // the word received
	u32 m_ctrl_flags[2];     // rxFull, rxNull, rxOverflow
	u32 m_ctrl_shared;       // commSend, commID, preScale
	bool m_ctrl_busy;

	// the DMA controller's registers: its own, and the video channels'
	// (0 main, 1 overlay, 2 sub-picture, 3 sub-picture highlight)
	u32 m_dmac[64];
	u32 m_dmac_channel[4][16];
	u8 m_dmac_semaphore[256];
	u8 m_dmac_semaphore_reg;

	emu_timer *m_cdi_timer;
	u32 m_cdi_config;
	u32 m_cdi_reg[10];
	u8 m_cdi_fifo[CDI_FIFO];
	bool m_cdi_fifo_top[CDI_FIFO]; // the first byte of a sector
	u16 m_cdi_fifo_head;
	u16 m_cdi_fifo_count;
	u16 m_cdi_sector_pos;          // the byte of the sector coming in
	u32 m_cdi_id;                  // the sector's ID, as it comes in
	bool m_cdi_passing;            // whether the sector goes on to the MPE

	devcb_write_line m_spb_scl;
	devcb_write_line m_spb_sda;
	devcb_read_line m_spb_sda_in;
	emu_timer *m_spb_timer;
	u32 m_spb_command[4];          // the master command, with the bytes received
	u32 m_spb_status;              // spbMasterStatus, less the byte count
	u32 m_spb_slave_tx;
	u32 m_spb_slave_status;
	u8 m_spb_bytes;                // the bytes of the command under way
	attotime m_spb_bit_time;

	devcb_write_line::array<16> m_gpio_out;

	sound_stream *m_audio_stream;
	emu_timer *m_audio_timer;
	u32 m_audio_pointer;           // the next fetch, from the base
	bool m_audio_wrap_next;        // the next boundary is the end, not half way
	u32 m_audio_clock;
};

DECLARE_DEVICE_TYPE(NUON_ARIES2, nuon_aries2_device)

#endif // MAME_CPU_NUON_ARIES_H
