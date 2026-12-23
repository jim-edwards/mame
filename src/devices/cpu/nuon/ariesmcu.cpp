// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the motion compensation unit
    (MCU)

    The MCU holds the IDCT output of two macroblocks from the BDU (see
    ariesbdu.cpp), and builds each one into a decoded frame in Main Bus
    SDRAM under the control of motion predictor DMA commands (Main Bus DMA
    type 2): reads fetch a prediction from a reference frame, writes add
    the IDCT output to the prediction and store the result.  Its RAM, 192
    locations, is also reached by DMA controller commands (Communication
    Bus unit 71), and the low byte of each location is a semaphore.

    A motion predictor command is one vector: flags, the SDRAM address of
    the map, and X and Y, in half pixels.  In the flags, bits 23-16 are the
    map's width in macroblocks, 13 says read (fetch a prediction) rather
    than write, and the mode bits are:

      11     pixel mode instead of MCU mode
      10     passed to the MCU: the macroblock's last command
      9      manual length
      8-7    passed to the MCU (no effect on a write, on an N501)
      6      4:3 scaling on a write
      5      passed to the MCU: average with the prediction held (the
             second half of a bidirectional prediction)
      4-3    0 Y, 1 Cr, 3 Cb (2 Cr and Cb, pixel mode only)
      2-0    0-1 16x16 frame, 2-3 16x16 field, 4-7 16x8 field; for
             16x8, bit 0 of 6 and 7 picks the macroblock's odd lines

    The N501's decoder sends a macroblock's commands as one batch (bit 30
    on all but the last).  Frames are kept as a map of Y, a byte a pixel,
    and a map of Cr and Cb at half the resolution each way, a macroblock
    at a time (see mpeg_luma_offset), as an N501 writes them.  For a field
    transfer, bit 7 of the address picks the bottom field, and Y counts
    half lines of the frame.  Chroma commands give X and Y in chroma
    pixels.

    Measured on an N501 with IDCT values loaded through 3c (nuon-probe's
    MCU test programs), a write's map matches MAME's byte for byte in
    every shape, for maps 2 to 45 macroblocks wide.  Shapes 4 and 5 write
    the macroblock's first eight Y pixels on every line of every
    component.  A 4:3 scaled write stores only the first 12 lines, and
    the MCU hands the next component's write the locations it did not
    take: its RAM is read out a location (four pixels) at a time, 96 to a
    macroblock.  Pixel mode, from an intra macroblock, writes nothing to
    the map.

    The N501's decoder (on MPE 2) sends a macroblock's prediction reads as
    a batch when the MCU says its IDCT is done, the last read marked,
    then the writes as a batch when the MCU says the macroblock is built;
    an intra macroblock has writes only, and the decoder waits for the
    DMA to finish.  A frame macroblock predicted by fields is written as
    two 16x8 halves, its even lines to the top field and its odd lines to
    the bottom one.

    MCU commands in a DMA controller packet (bits 31-25):

      3c     write two IDCT values into the next places of block 13-11
             (bits 24-16 and 8-0); bit 14 starts the places over, 10
             starts a macroblock, 15 field DCT.  Every command names its
             block: an N501 puts the values in the block each says.
      3d/3e  write the high then the low 16 bits of a location (address
             in bits 23-16)
      78/79  test and set / clear a location's semaphore bits (mask in
             bits 7-0), answering with them as they were
      7a/7b  the same for the semaphore register; bit 8 also turns the
             RAM's test mode on (7a) or off (7b)
      7f     read a location

    The MCU interrupts every MPE when each macroblock's IDCT is in its RAM
    (mcudctdone, intsrc bit 23), and after a macroblock's last command
    (mcumbdone, bit 24).

    TODO:
    - pixel mode and 4:3 scaling, which the N501's player has not been
      seen to use (scaling's 12 lines and its effect on the next write)
    - the IDCT values in the MCU's RAM as RAM, and its test mode: an
      N501 writes a location read back by 3d/3e as it is
    - prediction reads after 3c: on an N501 they did not build the
      prediction that reads after the BDU's output do in MAME; and when
      mcumbdone comes (after the last read, on an N501, not after the
      last write; not after a read at a horizontal half pixel)
    - the MCU's timing: a write's DMA takes about as long as MAME's
*/

#include "emu.h"
#include "aries.h"

#define LOG_MCU (1U << 1)

#define VERBOSE 0
#include "logmacro.h"

#define LOGMCU(...) LOGMASKED(LOG_MCU, __VA_ARGS__)

namespace {

constexpr u32 DMA_READ = 1U << 13;

// motion predictor mode bits
constexpr int MP_PIXEL = 11, MP_LAST = 10, MP_SCALE = 6, MP_AVERAGE = 5, MP_COMPONENT = 3, MP_SHAPE = 0;

constexpr u32 INT_MCU_DCT_DONE = 1U << 23, INT_MCU_MB_DONE = 1U << 24;

} // anonymous namespace

void nuon_aries2_device::mcu_start()
{
	m_mcu_dct_timer = timer_alloc(FUNC(nuon_aries2_device::mcu_dct_done), this);
	save_item(NAME(m_mcu_block));
	save_item(NAME(m_mcu_cbp));
	save_item(NAME(m_mcu_field_dct));
	save_item(NAME(m_mcu_count));
	save_item(NAME(m_mcu_head));
	save_item(NAME(m_mcu_pred));
	save_item(NAME(m_mcu_predicted));
	save_item(NAME(m_mcu_residual));
	save_item(NAME(m_mcu_have_residual));
	save_item(NAME(m_mcu_ram));
	save_item(NAME(m_mcu_semaphore_reg));
	save_item(NAME(m_mcu_high));
	save_item(NAME(m_mcu_dct_block));
	save_item(NAME(m_mcu_dct_index));
	save_item(NAME(m_mcu_dct_due));
	save_item(NAME(m_mcu_dct_waiting));
}

// a soft reset (from the debug controller) is taken to leave the RAM alone
void nuon_aries2_device::mcu_reset(bool power_on)
{
	m_mcu_count = m_mcu_head = 0;
	m_mcu_have_residual = false;
	std::fill(&m_mcu_predicted[0][0], &m_mcu_predicted[0][0] + 3 * 16, 0);
	if (power_on)
		std::fill(std::begin(m_mcu_ram), std::end(m_mcu_ram), 0);
	m_mcu_semaphore_reg = 0;
	m_mcu_high = 0;
	m_mcu_dct_block = 0;
	m_mcu_dct_index = 0;
	m_mcu_dct_timer->adjust(attotime::never);
	m_mcu_dct_waiting = 0;
}

// a macroblock's IDCT output from the BDU, in the MCU's RAM at the time
// given
void nuon_aries2_device::mcu_take(const mcu_macroblock &mb, const attotime &when)
{
	if (mcu_held())
	{
		LOGMCU("MCU: a macroblock arrives while the MCU is held in reset\n");
		return;
	}
	if (m_mcu_count == 2)
	{
		LOGMCU("MCU: a macroblock arrives with two waiting; the oldest is lost\n");
		m_mcu_head ^= 1;
		m_mcu_count--;
	}
	int const slot = (m_mcu_head + m_mcu_count) & 1;
	for (int b = 0; b < 6; b++)
		std::copy(std::begin(mb.block[b]), std::end(mb.block[b]), &m_mcu_block[slot][b][0]);
	m_mcu_cbp[slot] = mb.cbp;
	m_mcu_field_dct[slot] = mb.field_dct;
	m_mcu_count++;

	// each macroblock's IDCT is done in turn, and each says so
	attotime due = std::max(when, machine().time());
	if (m_mcu_dct_waiting)
		due = std::max(due, m_mcu_dct_due[m_mcu_dct_waiting - 1]);
	if (m_mcu_dct_waiting == 2)
	{
		m_mcu_dct_due[0] = m_mcu_dct_due[1];
		m_mcu_dct_waiting--;
	}
	m_mcu_dct_due[m_mcu_dct_waiting++] = due;
	if (m_mcu_dct_waiting == 1)
		m_mcu_dct_timer->adjust(due - machine().time());
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::mcu_dct_done)
{
	for (auto &mpe : m_mpe)
		mpe->raise_interrupt(INT_MCU_DCT_DONE);
	if (m_mcu_dct_waiting && !--m_mcu_dct_waiting)
		return;
	m_mcu_dct_due[0] = m_mcu_dct_due[1];
	m_mcu_dct_timer->adjust(std::max(m_mcu_dct_due[0], machine().time()) - machine().time());
}

// the oldest macroblock's IDCT output, in macroblock lines: Y 16x16, Cr
// and Cb 8x8
void nuon_aries2_device::mcu_load_residual()
{
	for (auto &c : m_mcu_residual)
		for (auto &line : c)
			std::fill(std::begin(line), std::end(line), 0);
	m_mcu_have_residual = true;
	if (!m_mcu_count)
	{
		LOGMCU("MCU: a write-back with no macroblock decoded\n");
		return;
	}
	int const slot = m_mcu_head;
	m_mcu_head ^= 1;
	m_mcu_count--;
	for (int b = 0; b < 4; b++)
		for (int r = 0; r < 8; r++)
		{
			// with field DCT, blocks 0 and 1 hold the top field's lines
			int const line = m_mcu_field_dct[slot] ? r * 2 + (b >> 1) : (b >> 1) * 8 + r;
			for (int i = 0; i < 8; i++)
				m_mcu_residual[0][line][(b & 1) * 8 + i] = m_mcu_block[slot][b][r * 8 + i];
		}
	for (int r = 0; r < 8; r++)
		for (int i = 0; i < 8; i++)
		{
			m_mcu_residual[2][r][i] = m_mcu_block[slot][4][r * 8 + i]; // Cb
			m_mcu_residual[1][r][i] = m_mcu_block[slot][5][r * 8 + i]; // Cr
		}
}

// Where pixel (x, y) of an MPEG frame is, from the start of its map: a
// macroblock's Y (256 bytes) and chroma (128) at a time, macroblock after
// macroblock across and then down, and within each the pixels in an order
// of their own (measured on an N501, bit by bit, for maps 2, 3, 4, 5 and
// 45 macroblocks wide).  Luma, for pixel (x, y) of its macroblock, the byte
// address bits are x0, x1^x2, y0^y1^y2 (and x4: odd macroblock columns),
// y1, x2, y2, x3, y3; chroma, Cr and Cb each a byte, x0, x1^x2, y1^y2 (and
// 1 for Cr), y1, x2, y2, y0.
u32 nuon_aries2_device::mpeg_luma_offset(u32 width_mb, u32 x, u32 y)
{
	u32 const mb = (y >> 4) * width_mb + (x >> 4);
	return mb * 256 + (BIT(x, 0) | (BIT(x, 1) ^ BIT(x, 2)) << 1 | (BIT(y, 0) ^ BIT(y, 1) ^ BIT(y, 2) ^ BIT(x, 4)) << 2
			| BIT(y, 1) << 3 | BIT(x, 2) << 4 | BIT(y, 2) << 5 | BIT(x, 3) << 6 | BIT(y, 3) << 7);
}

u32 nuon_aries2_device::mpeg_chroma_offset(u32 width_mb, u32 x, u32 y, bool cr)
{
	u32 const mb = (y >> 3) * width_mb + (x >> 3);
	return mb * 128 + (BIT(x, 0) | (BIT(x, 1) ^ BIT(x, 2)) << 1 | (BIT(y, 1) ^ BIT(y, 2) ^ cr) << 2
			| BIT(y, 1) << 3 | BIT(x, 2) << 4 | BIT(y, 2) << 5 | BIT(y, 0) << 6);
}

// A motion predictor command: returns how many longs it moved
u32 nuon_aries2_device::mcu_motion(u8 mpe, const u32 *cmd)
{
	u32 const flags = cmd[0];
	LOGMCU("MPE %d: motion predictor %08x %08x %08x %08x\n", mpe, cmd[0], cmd[1], cmd[2], cmd[3]);
	if (BIT(flags, MP_PIXEL) || BIT(flags, MP_SCALE))
	{
		LOGMCU("MPE %d: motion predictor pixel mode or scaling not emulated\n", mpe);
		return 0;
	}

	address_space &sdram = space(AS_MAIN_BUS);
	u32 const rc = BIT(flags, MP_COMPONENT, 2);
	int const comp = rc == 0 ? 0 : rc == 3 ? 2 : 1;
	int const size = comp ? 8 : 16;
	u32 const width_mb = BIT(flags, 16, 8);
	u32 const shape = BIT(flags, MP_SHAPE, 3);
	bool const field = shape >= 2;
	// bit 7 of the address picks the bottom field
	u32 const map = cmd[1] & 0x7fffff7eU;
	bool const bottom = field && BIT(cmd[1], 7);
	// rows of the macroblock: all of them, or one field's
	int const rows = shape >= 4 ? size / 2 : size;
	int const first_row = shape >= 6 ? BIT(shape, 0) : 0;
	int const row_step = shape >= 4 ? 2 : 1;
	u32 const x = BIT(cmd[2], 0, 11), y = BIT(cmd[3], 0, 11);
	u32 const sx = x >> 1, sy = field ? y >> 2 : y >> 1;
	// a pixel of the map, by its place in the transfer's lines (of its
	// field, for a field transfer)
	auto const at = [&] (u32 px, u32 line)
	{
		u32 const frame_line = field ? line * 2 + bottom : line;
		return map + (comp ? mpeg_chroma_offset(width_mb, px, frame_line, comp == 1) : mpeg_luma_offset(width_mb, px, frame_line));
	};

	if (flags & DMA_READ)
	{
		bool const hx = BIT(x, 0), hy = field ? BIT(y, 1) : BIT(y, 0);
		bool const average = BIT(flags, MP_AVERAGE);
		for (int i = 0; i < rows; i++)
		{
			int const row = first_row + i * row_step;
			bool const avg = average && m_mcu_predicted[comp][row];
			for (int c = 0; c < size; c++)
			{
				u32 p = sdram.read_byte(at(sx + c, sy + i));
				if (hx && hy)
					p = (p + sdram.read_byte(at(sx + c + 1, sy + i)) + sdram.read_byte(at(sx + c, sy + i + 1))
							+ sdram.read_byte(at(sx + c + 1, sy + i + 1)) + 2) >> 2;
				else if (hx)
					p = (p + sdram.read_byte(at(sx + c + 1, sy + i)) + 1) >> 1;
				else if (hy)
					p = (p + sdram.read_byte(at(sx + c, sy + i + 1)) + 1) >> 1;
				u8 &pred = m_mcu_pred[comp][row][c];
				pred = avg ? (pred + p + 1) >> 1 : p;
			}
			m_mcu_predicted[comp][row] = 1;
		}
	}
	else
	{
		if (!m_mcu_have_residual)
			mcu_load_residual();
		for (int i = 0; i < rows; i++)
		{
			int const row = first_row + i * row_step;
			bool const predicted = m_mcu_predicted[comp][row];
			for (int c = 0; c < size; c++)
			{
				// shapes 4 and 5 write the macroblock's first eight luma
				// pixels on every line, in every component
				int const v = shape == 4 || shape == 5 ? m_mcu_residual[0][0][c & 7]
						: m_mcu_residual[comp][row][c] + (predicted ? m_mcu_pred[comp][row][c] : 0);
				sdram.write_byte(at(sx + c, sy + i), std::clamp(v, 0, 255));
			}
		}
		if (BIT(flags, MP_LAST))
		{
			std::fill(&m_mcu_predicted[0][0], &m_mcu_predicted[0][0] + 3 * 16, 0);
			m_mcu_have_residual = false;
		}
	}
	// the last command of a macroblock: the decoder's driver writes the
	// macroblock back when its last prediction is in
	if (BIT(flags, MP_LAST))
		for (auto &m : m_mpe)
			m->raise_interrupt(INT_MCU_MB_DONE);
	return rows * size * (comp ? 2 : 1) / 4;
}

// An MCU command in a packet to the DMA controller; true if it answers
bool nuon_aries2_device::mcu_command(u32 command, u32 &result)
{
	u32 const addr = BIT(command, 16, 8);
	u8 const mask = BIT(command, 0, 8);
	switch (BIT(command, 25, 7))
	{
	case 0x3c:
	{
		// two IDCT values in raster order, into the next macroblock slot
		if (BIT(command, 10))
		{
			if (m_mcu_count == 2)
			{
				m_mcu_head ^= 1;
				m_mcu_count--;
			}
			int const slot = (m_mcu_head + m_mcu_count) & 1;
			for (auto &b : m_mcu_block[slot])
				std::fill(std::begin(b), std::end(b), 0);
			m_mcu_cbp[slot] = 0;
			m_mcu_field_dct[slot] = BIT(command, 15);
		}
		// every command names its block; bit 14 starts the places over
		m_mcu_dct_block = BIT(command, 11, 3);
		if (BIT(command, 14))
			m_mcu_dct_index = 0;
		int const slot = (m_mcu_head + m_mcu_count) & 1;
		if (m_mcu_dct_block < 6 && m_mcu_dct_index < 64)
		{
			m_mcu_block[slot][m_mcu_dct_block][m_mcu_dct_index++] = util::sext(BIT(command, 16, 9), 9);
			m_mcu_block[slot][m_mcu_dct_block][m_mcu_dct_index++] = util::sext(BIT(command, 0, 9), 9);
			if (m_mcu_dct_index == 64)
			{
				m_mcu_cbp[slot] |= 0x20 >> m_mcu_dct_block;
				if (m_mcu_dct_block == 5)
					m_mcu_count++;
				for (auto &m : m_mpe)
					m->raise_interrupt(INT_MCU_DCT_DONE);
			}
		}
		return false;
	}
	case 0x3d:
		m_mcu_high = BIT(command, 0, 16);
		return false;
	case 0x3e:
		m_mcu_ram[addr] = (m_mcu_high << 16) | BIT(command, 0, 16);
		return false;
	case 0x78:
		result = m_mcu_ram[addr] & mask;
		m_mcu_ram[addr] |= mask;
		return true;
	case 0x79:
		result = m_mcu_ram[addr] & mask;
		m_mcu_ram[addr] &= ~u32(mask);
		return true;
	case 0x7a:
		result = m_mcu_semaphore_reg & mask;
		m_mcu_semaphore_reg |= mask;
		return true;
	case 0x7b:
		result = m_mcu_semaphore_reg & mask;
		m_mcu_semaphore_reg &= ~mask;
		return true;
	case 0x7f:
		result = m_mcu_ram[addr];
		return true;
	default:
		LOGMCU("%s: MCU command %08x not emulated\n", machine().describe_context(), command);
		result = 0;
		return BIT(command, 31);
	}
}
