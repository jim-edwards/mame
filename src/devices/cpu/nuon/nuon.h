// license:BSD-3-Clause
// copyright-holders:Ryan Holtz, James Edwards
/*
    VM Labs NUON Media Processing Element (MPE)

    One of the four processors in a NUON chip (see aries.h).  An MPE
    executes only from its own local memory; it reaches the rest of the
    system by DMA over the Main Bus and the Other Bus, and talks to the
    other units over the Communication Bus.

    - Changelist -
      10 Mar. 2018
      - Initial skeleton version.
*/

#ifndef MAME_CPU_NUON_NUON_H
#define MAME_CPU_NUON_NUON_H

#pragma once

class nuon_mpe_device : public cpu_device
{
public:
	nuon_mpe_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	// configuration: the MPE's number, local memory sizes in bytes (0 for
	// none), and the regions holding the data and instruction ROMs for an
	// MPE that has them
	void set_number(u8 number) { m_number = number; }
	void set_memory(u32 dtram, u32 iram, u32 tags) { m_dtram_size = dtram; m_iram_size = iram; m_tag_size = tags; }
	template <typename T> void set_data_rom(T &&tag, u32 bytes) { m_dtrom.set_tag(std::forward<T>(tag)); m_dtrom_size = bytes; }
	template <typename T> void set_instruction_rom(T &&tag, u32 bytes) { m_irom.set_tag(std::forward<T>(tag)); m_irom_size = bytes; }

	// the Communication Bus: the MPE sends a packet to a target ID with
	// this; it returns whether the target took it
	using comm_send_delegate = device_delegate<bool (u8 from, u8 target, const u32 *packet, u8 info)>;
	template <typename... T> void set_comm_send(T &&... args) { m_comm_send.set(std::forward<T>(args)...); }

	// a packet arriving for this MPE, there at the given time; false when
	// its receive buffer is full or disabled
	bool comm_receive(u8 from, const u32 *packet, u8 info, const attotime &arrival);

	// DMA: writing a command pointer hands the command at that local
	// address to this, which says when it will have finished and whether
	// it (the last of a batch) was a read
	using dma_request_delegate = device_delegate<attotime (u8 mpe, bool other_bus, u32 command, bool &read)>;
	template <typename... T> void set_dma_request(T &&... args) { m_dma_request.set(std::forward<T>(args)...); }

	// a unit outside the MPE (the timers, the video time base) raising one
	// of its interrupt sources (intsrc bits)
	void raise_interrupt(u32 bits) { m_ctl[CTL_INTSRC] |= bits; }

	// a source that is a level: its intsrc bits stay set while it is held
	void set_interrupt_level(u32 bits, bool state);

	// the coprocessor condition flags (cf0 and cf1 in cc), which a unit
	// outside the MPE drives
	void set_coprocessor_flags(bool cf0, bool cf1);

	// the registers of units outside the MPE that it reaches at
	// 20501000-20501fff (MPE 1's VLD DMA, MPE 2's BDU): an address in that
	// block, read or written
	using unit_read_delegate = device_delegate<u32 (u8 mpe, u32 addr)>;
	using unit_write_delegate = device_delegate<void (u8 mpe, u32 addr, u32 data)>;
	template <typename... T> void set_unit_read(T &&... args) { m_unit_read.set(std::forward<T>(args)...); }
	template <typename... T> void set_unit_write(T &&... args) { m_unit_write.set(std::forward<T>(args)...); }

	// whether DMA finds memory at a local address (on an N501 it writes
	// nothing from the holes in the local windows)
	bool dma_fits(u32 addr) const;

	// the buses, for cache fills and write-backs: a long at a system address
	using bus_read_delegate = device_delegate<u32 (u32 addr)>;
	using bus_write_delegate = device_delegate<void (u32 addr, u32 data)>;
	template <typename... T> void set_bus_read(T &&... args) { m_bus_read.set(std::forward<T>(args)...); }
	template <typename... T> void set_bus_write(T &&... args) { m_bus_write.set(std::forward<T>(args)...); }

	// whether the display has fetched from Main Bus SDRAM between a time
	// and the MPE's time
	using display_fetching_delegate = device_delegate<bool (u8 mpe, const attotime &since)>;
	template <typename... T> void set_display_fetching(T &&... args) { m_display_fetching.set(std::forward<T>(args)...); }

	// the ticks a Main Bus line fill starting at the MPE's time waits for
	// the display's fetches
	using display_hold_delegate = device_delegate<u32 (u8 mpe, bool soon)>;
	template <typename... T> void set_display_hold(T &&... args) { m_display_hold.set(std::forward<T>(args)...); }

	// the ticks a line fill from Main Bus SDRAM (or System Bus SDRAM, with
	// system) starting at the MPE's time waits for a DMA transfer that has
	// the SDRAM
	using sdram_fill_delegate = device_delegate<u32 (u8 mpe, bool system)>;
	template <typename... T> void set_sdram_fill(T &&... args) { m_sdram_fill.set(std::forward<T>(args)...); }

	// a fill elsewhere has put this MPE's transfers on a bus that finish
	// after a time back by so long
	void dma_delay(int bus, const attotime &after, const attotime &delay);

protected:
	// device_t implementation
	virtual void device_resolve_objects() override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_pre_save() override ATTR_COLD;
	virtual void device_post_load() override ATTR_COLD;

	// device_execute_interface implementation
	virtual uint32_t execute_min_cycles() const noexcept override { return 1; }
	virtual uint32_t execute_max_cycles() const noexcept override { return 3; }
	virtual void execute_run() override;

	// device_memory_interface implementation
	virtual space_config_vector memory_space_config() const override;

	// device_disasm_interface implementation
	virtual std::unique_ptr<util::disasm_interface> create_disassembler() override;

private:
	// control register slots, one every 16 bytes from 20500000
	enum : u16
	{
		CTL_MPECTL = 0x00, CTL_EXCEPSRC, CTL_EXCEPCLR, CTL_EXCEPHALTEN, CTL_CC, CTL_PCFETCH, CTL_PCROUTE, CTL_PCEXEC,
		CTL_RZ, CTL_RZI1, CTL_RZI2, CTL_INTVEC1, CTL_INTVEC2, CTL_INTSRC, CTL_INTCLR, CTL_INTCTL,
		CTL_INTEN1, CTL_INTEN1SET, CTL_INTEN1CLR, CTL_INTEN2SEL,
		CTL_RC0 = 0x1e, CTL_RC1,
		CTL_RX = 0x20, CTL_RY, CTL_XYRANGE, CTL_XYBASE, CTL_XYCTL, CTL_RU, CTL_RV, CTL_UVRANGE,
		CTL_UVBASE, CTL_UVCTL, CTL_LINPIXCTL, CTL_CLUTBASE, CTL_SVSHIFT, CTL_ACSHIFT, CTL_SP, CTL_DABREAK,
		CTL_R0 = 0x30,
		CTL_ODMACTL = 0x50, CTL_ODMACPTR,
		CTL_MDMACTL = 0x60, CTL_MDMACPTR,
		CTL_COMMINFO = 0x7e, CTL_COMMCTL, CTL_COMMXMIT, CTL_COMMRECV, // xmit and recv are four longs each
		CTL_CONFIG = 0xff, // configa, configb, dcachectl and icachectl share the last slot
		CTL_COUNT = 0x100
	};

	// intsrc bits for the MPE's own sources, and intctl's masks (as read)
	enum : u32
	{
		INT_EXCEPTION = 1U << 0,
		INT_COMMRECV = 1U << 4,
		INT_COMMXMIT = 1U << 5,
		INT_MDMADONE = 1U << 6,
		INT_MDMAREADY = 1U << 7,
		INT_ODMADONE = 1U << 8,
		INT_ODMAREADY = 1U << 9,
		INT_MDMAOTF = 1U << 17,
		INT_MDMAFINISH = 1U << 19,
		IMASK_HW1 = 1U << 1,
		IMASK_SW1 = 1U << 3,
		IMASK_HW2 = 1U << 5,
		IMASK_SW2 = 1U << 7
	};

	// excepsrc bits
	enum : u32
	{
		EXCEP_HALT = 1U << 0,
		EXCEP_BREAKPOINT = 1U << 2,
		EXCEP_RFMEMPORT = 1U << 4,
		EXCEP_RFMULPORT = 1U << 5,
		EXCEP_DBUS_ADDRESS = 1U << 7
	};

	// condition code bits
	enum : u32
	{
		CC_Z = 1U << 0, CC_C = 1U << 1, CC_V = 1U << 2, CC_N = 1U << 3, CC_MV = 1U << 4,
		CC_C0Z = 1U << 5, CC_C1Z = 1U << 6, CC_MODGE = 1U << 7, CC_MODMI = 1U << 8,
		CC_CF0 = 1U << 9, CC_CF1 = 1U << 10
	};

	// one unit's part of an instruction, as decoded
	struct unit_op
	{
		u16 kind = 0;   // operation; 0 when the unit has nothing to do
		u8 mode = 0;    // operand form, per unit
		u8 a = 0, b = 0, c = 0, d = 0; // register fields
		u32 imm = 0;    // immediate or address
		s32 imm2 = 0;   // second immediate (a shift count)
	};

	// one instruction: what every unit does in one tick
	struct instruction
	{
		u32 length = 0; // bytes
		unit_op alu, mem, mul, rcu, ecu;
		bool dec_rc0 = false, dec_rc1 = false;
		bool breakpoint = false;
		bool unknown = false;
	};

	// operations, by unit
	enum : u16
	{
		OP_NONE = 0,

		ECU_HALT = 0x100, ECU_BRA, ECU_JMP, ECU_JSR, ECU_RTS, ECU_RTI1, ECU_RTI2,

		MEM_MV_S = 0x200, MEM_MV_V, MEM_LD_B, MEM_LD_W, MEM_LD_S, MEM_LD_SV, MEM_LD_V, MEM_LD_P, MEM_LD_PZ,
		MEM_ST_S, MEM_ST_SV, MEM_ST_V, MEM_ST_P, MEM_ST_PZ, MEM_PUSH, MEM_POP, MEM_MIRROR,

		ALU_ADD = 0x300, ALU_SUB, ALU_CMP, ALU_AND, ALU_FTST, ALU_OR, ALU_EOR, ALU_ADDWC, ALU_SUBWC, ALU_CMPWC,
		ALU_COPY, ALU_NEG, ALU_ABS, ALU_ASL, ALU_ASR, ALU_LSR, ALU_BTST, ALU_AS, ALU_LS, ALU_ROT,
		ALU_BITS, ALU_BUTT, ALU_SAT, ALU_MSB, ALU_ADD_SV, ALU_SUB_SV, ALU_ADD_P, ALU_SUB_P,

		MUL_MUL = 0x400, MUL_MUL_SV, MUL_MUL_P, MUL_DOTP, MUL_ADDM, MUL_SUBM, MUL_BUTTM,

		RCU_ADDR = 0x500, RCU_MVR, RCU_MODULO, RCU_RANGE
	};

	// operand forms (unit_op::mode)
	// MEM: how the address is formed, and MEM_IMM for an immediate source
	static constexpr u8 ADDR_ABS = 0, ADDR_REG = 1, ADDR_XY = 2, ADDR_UV = 3, MEM_IMM = 1 << 4;
	// ECU: a taken jump skips its two delay slots; the target is register b
	static constexpr u8 ECU_NOP_FORM = 1 << 0, ECU_REG = 1 << 1;
	// ALU: the result is B op A, into c.  A is register a or the immediate,
	// shifted by imm2 or by register d (rotated with ALUF_ROT); B is
	// register b or, with ALUF_B_IMM, the immediate
	static constexpr u8 ALUF_A_IMM = 1 << 0, ALUF_B_IMM = 1 << 1, ALUF_SH_IMM = 1 << 2, ALUF_SH_REG = 1 << 3,
			ALUF_ROT = 1 << 4, ALUF_NO_DEST = 1 << 5;
	// MUL and RCU operands
	static constexpr u8 OPND_IMM = 1 << 0, OPND_SH_IMM = 1 << 1, OPND_SH_REG = 1 << 2;

	// register file write ports
	enum : u8 { PORT_ALU = 0, PORT_MEM, PORT_MUL, PORT_RCU };

	// a result on its way to a register: r0-r31, then REG_CTL + control slot
	struct pending_write
	{
		u16 reg;
		u8 port;
		u8 due;      // instructions to go before it lands, after this one
		u32 serial;  // the instruction that made it
		u32 value;
		u32 mask;
		u32 excep;   // exception raised when it lands (a load that faulted)
	};

	static constexpr u16 REG_CTL = 32;
	static constexpr u32 COMM_PACKET_TICKS = 5;
	// ticks the DMA controller takes to accept a command (pending meanwhile)
	static constexpr u32 DMA_TAKE_TICKS = 8;
	static constexpr u32 COMM_REFUSED_TICKS = 3;

	void local_map(address_map &map) ATTR_COLD;

	u32 ctlreg_r(offs_t offset);
	void ctlreg_w(offs_t offset, u32 data, u32 mem_mask = ~0);
	u32 unit_r(offs_t offset);
	void unit_w(offs_t offset, u32 data, u32 mem_mask = ~0);
	u32 ctl_read(u16 slot);
	void ctl_write(u16 slot, u32 data);

	// run control
	void reset_mpe();
	bool take_interrupt();
	void comm_transmit();
	void raise_exception(u32 bits);

	// decoding (nuondecode.cpp)
	static constexpr u32 MAX_INSN_BYTES = 64; // eight packets, each up to 8 bytes with a prefix
	const instruction &fetch_instruction(offs_t pc, instruction &scratch);
	bool icache_follows(u32 pc, u32 local, u32 length, u32 line_end, u32 block);
	u32 decoded_slot(u32 addr) const;
	void decoded_invalidate(u32 addr);
	u16 fetch16(offs_t pc);
	u32 decode(offs_t pc, instruction &insn);
	void decode_packet16(u16 w, bool prefixed, u32 prefix, instruction &insn);
	void decode_packet32(u16 w1, u16 w2, bool prefixed, u32 prefix, instruction &insn);

	// execution
	void step();
	bool condition(u8 code) const;
	void queue_write(u16 reg, u32 value, u8 port, int late, u32 mask = ~0U);
	void commit_writes(bool drain = false);

	void execute_ecu(const unit_op &op, offs_t pc, u32 length);
	void execute_mem(const unit_op &op);
	void execute_alu(const unit_op &op);
	void execute_mul(const unit_op &op);
	void execute_rcu(const unit_op &op);
	void execute_dec(bool rc0, bool rc1);
	void unsupported(const unit_op &op);

	// the data cache (nuoncache.cpp)
	struct cache_shape { u32 ways, way_size, block, sets; };
	bool cache_shape_of(u32 ctl, cache_shape &shape) const;
	int dcache_find(u32 line, const cache_shape &c, u32 set);
	void dcache_search_cost(int way, const cache_shape &c);
	// a tag, or 0 past the end of the tag RAM (a cache shape bigger than it)
	u32 tag_at(u32 const *tags, u32 index) const { return index < m_tag_size / 4 ? tags[index] : 0; }
	bool icache_present() const;
	u32 icache_locate(u32 addr);
	u32 dcache_fill(u32 addr, const cache_shape &c);
	void dcache_finish_store();
	u32 dcache_load(u32 addr, int bytes);
	void dcache_store(u32 addr, u32 data, int bytes);

	// local memory, as loads and stores see it
	bool load_fits(u32 addr) const;
	u32 bilinear_address(bool uv, u8 &type, bool &chnorm, bool &low_nibble);
	void load_pixel(u32 addr, bool low_nibble, u8 type, bool chnorm, bool z, u8 v);
	void store_pixel(u32 addr, u8 type, bool chnorm, bool z, u8 v);
	u32 load(u32 addr, int bytes);
	void store(u32 addr, u32 data, int bytes);

	address_space_config m_program_config;
	optional_memory_region m_dtrom;
	optional_memory_region m_irom;
	memory_access<32, 2, 0, ENDIANNESS_BIG>::specific m_program;

	u8 m_number;
	u32 m_dtrom_size;
	u32 m_irom_size;
	u32 m_dtram_size;
	u32 m_iram_size;
	u32 m_tag_size;

	// registers
	u32 m_pc;           // the next instruction to execute (pcexec)
	u32 m_r[32];
	u32 m_ctl[CTL_COUNT];
	u32 m_config[4];    // configa, configb, dcachectl, icachectl
	bool m_go;
	bool m_single_step;
	bool m_was_reset;
	u32 m_int_level;    // intsrc bits held by level sources

	unit_read_delegate m_unit_read;
	unit_write_delegate m_unit_write;

	// a taken branch waiting for its delay slots to pass
	u32 m_branch_target;
	u8 m_branch_slots;
	bool m_ecu_taken;   // set when this instruction's ECU operation was taken

	// Communication Bus interface
	comm_send_delegate m_comm_send;

	// DMA, per bus (0 Main, 1 Other): commands accepted and not done, and
	// when each finishes, oldest first; until when the last one written is
	// still being taken
	static constexpr unsigned DMA_QUEUE = 16;
	static constexpr u8 DONE_COUNT_MAX = 0x1d;
	dma_request_delegate m_dma_request;
	u8 m_dma_active[2];
	u8 m_dma_head[2];
	attotime m_dma_due[2][DMA_QUEUE];
	attotime m_dma_taking[2];
	bool dma_pending(int bus, const attotime &now) const;

	// the Main Bus done counters: writes and reads finished, counted while
	// enabled or not; and whether each queued Main Bus command reads
	u8 m_done_count[2];
	bool m_done_enabled;
	bool m_dma_read[DMA_QUEUE];
	void done_count(int which, bool up);
	void done_level();

	// the buses and the data cache's store miss waiting to land
	bus_read_delegate m_bus_read;
	bus_write_delegate m_bus_write;
	display_fetching_delegate m_display_fetching;
	display_hold_delegate m_display_hold;
	sdram_fill_delegate m_sdram_fill;
	u32 m_stall;          // ticks the current instruction waits, on top of its own
	bool m_dc_store_pending;
	u64 m_dc_store_due;    // the cycle by which the line is in, if nothing touches the cache first
	u32 m_dc_store_addr, m_dc_store_data;
	u8 m_dc_store_bytes;
	u32 m_dc_open_row;     // the Main Bus SDRAM row the cache's last access left open
	attotime m_dc_row_opened;
	attotime m_dc_fill_end;    // when the last Main Bus line fill ended
	u32 m_comm_tx[4], m_comm_rx[4];
	u32 m_commctl;       // the read/write bits: receive disable, retry, lock, target
	u8 m_comm_tx_info, m_comm_rx_info, m_comm_rx_source;
	bool m_comm_rx_full, m_comm_tx_full, m_comm_tx_failed;
	bool m_comm_rx_seen, m_comm_tx_sending, m_comm_tx_refused;
	attotime m_comm_rx_at, m_comm_tx_until;   // when a packet arrives; when the one sent has gone
	bool comm_rx_visible();
	void dma_check();
	void dma_ready(const attotime &now);

	// instructions decoded once, by halfword: the instruction ROM, then the
	// instruction RAM; a length of 0 means not decoded yet
	std::unique_ptr<instruction []> m_decoded;
	instruction m_scratch;
	memory_passthrough_handler m_iram_tap;

	// the tag RAMs, for lookups
	u32 const *m_dtags;
	u32 const *m_itags;

	std::vector<pending_write> m_writes;
	static constexpr unsigned SAVED_WRITES = 32; // as many as a state keeps
	pending_write m_saved_writes[SAVED_WRITES];
	u8 m_saved_write_count;
	u32 m_serial;
	u32 m_unknown_pc;   // the last unknown instruction logged

	int m_icount;
};

DECLARE_DEVICE_TYPE(NUON_MPE, nuon_mpe_device)

#endif // MAME_CPU_NUON_NUON_H
