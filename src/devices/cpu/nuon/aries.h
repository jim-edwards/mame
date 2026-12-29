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

	// the audio inputs (ariesaudio.cpp): a pair of samples on channel 1
	// or 2, as the board's serial source sends them
	void audio_input(int channel, s16 left, s16 right);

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
	static void map_planes(u8 type, u32 &group, u32 &plane);
	static u32 pixel_offset(u32 xsize, u32 x, u32 y, int bits, bool cluster, u32 group, u32 plane, bool &low_nibble);
	attotime dma_request(u8 mpe, bool other_bus, u32 command, bool &read);
	u32 dma_linear(u8 mpe, bool other_bus, const u32 *cmd);
	u32 dma_pixel(u8 mpe, const u32 *cmd, u32 command, u32 &size, bool &with_z);
	u32 dma_bytes(u8 mpe, bool other_bus, const u32 *cmd);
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
	void debug_write(u32 reg, u32 data);

	// the video output unit (ariesvideo.cpp)
	u32 video_out_read(u8 from, u32 reg);
	bool display_fetching(u8 mpe, const attotime &since);
	u32 display_hold(u8 mpe, bool soon);
	bool display_window(u64 tick, u32 &h);
	bool display_wide();
	int display_taps();
	bool display_band_line(u64 tick);
	u32 display_hold_at(u64 tick);
	u32 sdram_fill(u8 mpe, bool system);
	u32 display_dma_hold(const attotime &start, const attotime &since, u32 bus, u32 longs, bool read);
	void video_out_write(u32 reg, u32 data);
	void video_out_write_mode2(u32 packed);
	bool dmac_command(u32 command, u32 &result);
	static u32 ycrcb_to_rgb(u32 ycrcb);
	struct video_channel;
	video_channel video_setup(bool overlay, int field);
	u32 video_pixel(const video_channel &c, u32 mx, u32 my, bool overlay);
	TIMER_CALLBACK_MEMBER(video_beam);
	void start_video_beam();
	void field_fetch();
	TIMER_CALLBACK_MEMBER(sub_field_end);
	void start_sub_field();
	void sub_decode(int field);
	void main_line_write(u32 data);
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
	bool audio_input_send(int channel);
	TIMER_CALLBACK_MEMBER(audio_input_retry);
	u32 &audio(u32 reg) { return m_io[2][reg & (IO_REGS - 1)]; }
	u32 audio(u32 reg) const { return m_io[2][reg & (IO_REGS - 1)]; }

	// MPE 1's VLD DMA and the macroblock decoding unit (ariesbdu.cpp), and
	// the motion compensation unit (ariesmcu.cpp)
	static constexpr unsigned BS_SIZE = 4096;  // the bit shifter's data, in bytes
	struct mcu_macroblock { s16 block[6][64]; u8 cbp; bool field_dct; };
	u32 unit_read(u8 mpe, u32 addr);
	void unit_write(u8 mpe, u32 addr, u32 data);
	void bdu_start();
	void bdu_reset();
	void bdu_reset_shifter();
	void bdu_reset_dc();
	void bdu_command(u32 cmd);
	bool bdu_comm(u8 from, const u32 *packet, u8 info);
	void vdma_ready();
	bool vdma_read(u16 &data);
	u32 bdu_available() const;
	bool bdu_fill(u32 bits);
	void bdu_compact(bool force = false);
	u32 bdu_peek_at(u32 pos, unsigned n) const;
	u32 bdu_peek(unsigned n) const { return bdu_peek_at(m_bs_pos, n); }
	void bdu_flags();
	void bdu_continue();
	attotime bdu_now() const;
	int bdu_decode_block(u32 &pos, int block, s32 *levels, u32 &codes);
	void bdu_dequantize(s32 *f, bool intra) const;
	void bdu_idct(s16 *block) const;
	void bdu_decode();
	TIMER_CALLBACK_MEMBER(bdu_done);
	void mcu_start();
	void mcu_reset(bool power_on);
	bool mcu_held() const;
	void mcu_take(const mcu_macroblock &mb, const attotime &when);
	void mcu_load_residual();
	u32 mcu_motion(u8 mpe, const u32 *cmd);
	static u32 mpeg_luma_offset(u32 width_mb, u32 x, u32 y);
	static u32 mpeg_chroma_offset(u32 width_mb, u32 x, u32 y, bool cr);
	bool mcu_command(u32 command, u32 &result);
	TIMER_CALLBACK_MEMBER(mcu_dct_done);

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

	// the last transfers with Main Bus SDRAM and with System Bus SDRAM
	// (from the Other Bus): who asked, on which bus, when they have the
	// SDRAM and how long each part of one keeps it; and when the last
	// cache fill from each is done with it
	static constexpr unsigned SDRAM_USES = 4;
	attotime m_sdram_start[2 * SDRAM_USES], m_sdram_done[2 * SDRAM_USES];
	u32 m_sdram_part[2 * SDRAM_USES];
	u8 m_sdram_mpe[2 * SDRAM_USES];
	bool m_sdram_other_bus[2 * SDRAM_USES];
	attotime m_sdram_fill_end[2];

	u32 m_io[IO_UNITS][IO_REGS];
	u32 m_io_packed[IO_UNITS][64];   // four-at-a-time writes, by number
	emu_timer *m_system_timer[3];
	emu_timer *m_video_beam;
	emu_timer *m_sub_field_timer;
	bitmap_ind32 m_sub_picture; // the last field of each kind the
	                            // sub-picture unit showed, as VDG pixels
	u16 m_main_line[2][320];    // the map line software gave each line
	attotime m_main_line_time[2][320]; // of each field, and when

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
	u32 m_field_start[2][2][2];    // the main and overlay channels' registers a and c as each field started
	u64 m_field_fetched;           // when they were last brought up to date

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

	u32 m_vdma_ctl[2], m_vdma_ptr[2];  // vdmactla/b, vdmaptra/b
	u8 m_vdma_offset[2];           // the byte of the vector next
	u8 m_vdma_channel;             // the channel being read
	u8 m_bs_buf[BS_SIZE];          // the stream the bit shifter holds
	u32 m_bs_pos;                  // its next bit
	u32 m_bs_end;                  // the bytes in it
	u32 m_bdu_mode, m_bdu_mblock, m_bdu_cbp, m_bdu_ctrl, m_bdu_status, m_bdu_cmd, m_bdu_bits;
	s32 m_bdu_dc_pred[3];          // Y, Cb, Cr
	bool m_bdu_searching;          // for a start code
	bool m_bdu_start_found;        // coprCC[1]
	bool m_bdu_decode_pending;     // a macroblock waiting for data
	u8 m_bdu_weights[128];         // non-intra, then intra, raster order
	u16 m_bdu_dzz[64];             // the de-zigzag memory
	u32 m_bdu_comm_cmd, m_bdu_comm_left, m_bdu_comm_index;
	bool m_bdu_busy;               // decoding a macroblock
	emu_timer *m_bdu_timer;
	double m_idct_basis[8][8];     // C(u)/2 cos((2x + 1)u pi/16)

	s16 m_mcu_block[2][6][64];     // IDCT output of two macroblocks
	u8 m_mcu_cbp[2];
	bool m_mcu_field_dct[2];
	u8 m_mcu_count, m_mcu_head;    // macroblocks held; the oldest
	u8 m_mcu_pred[3][16][16];      // the prediction: Y, Cr, Cb by line
	u8 m_mcu_predicted[3][16];     // lines with a prediction
	s16 m_mcu_residual[3][16][16]; // the macroblock being written
	bool m_mcu_have_residual;
	u32 m_mcu_ram[256];
	u8 m_mcu_semaphore_reg;
	u32 m_mcu_high;                // the high half of a location to write
	u8 m_mcu_dct_block, m_mcu_dct_index;
	emu_timer *m_mcu_dct_timer;
	attotime m_mcu_dct_due[2];     // when each macroblock's IDCT is done
	u8 m_mcu_dct_waiting;

	sound_stream *m_audio_stream;
	emu_timer *m_audio_timer;
	u32 m_audio_pointer;           // the next fetch, from the base
	bool m_audio_wrap_next;        // the next boundary is the end, not half way
	u32 m_audio_clock;
	emu_timer *m_ain_timer;
	u32 m_ain_data[2];             // each input's last pair of samples
	bool m_ain_waiting[2];         // and whether it is still to go
};

DECLARE_DEVICE_TYPE(NUON_ARIES2, nuon_aries2_device)

#endif // MAME_CPU_NUON_ARIES_H
