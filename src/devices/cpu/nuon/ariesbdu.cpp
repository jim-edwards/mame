// license:BSD-3-Clause
// copyright-holders:James Edwards
/*
    VM Labs NUON media processor, Aries 2: the macroblock decoding unit
    (BDU) and the VLD DMA that feeds it

    MPEG video is decoded by two MPEs and the BDU between them.  MPE 1
    takes the stream from the coded data interface and hands it to the BDU
    through its VLD DMA: two channels, A and B, each reading a run of bytes
    from MPE 1's memory.

      20501100  vdmactla: bit 24 active (cleared when the run is done),
                19-0 the bytes still to go (even)
      20501110  vdmactlb
      20501120  vdmaptra: the vector being read, in MPE 1's memory
      20501130  vdmaptrb

    A channel interrupts MPE 1 when it finishes (vdmadone, intsrc bit 12);
    vdmaready (bit 13) is held while a channel is idle.  The BDU reads the
    channels in the order they were started: a channel started while the
    other is running waits for it to finish.

    MPE 2 parses the stream above the macroblock with the BDU's bit
    shifter, then has the BDU decode each macroblock: the DC terms, the
    run/level codes, de-zigzag, inverse quantization and the IDCT, the
    result going to the motion compensation unit.  Its registers are MPE 2
    only:

      20501200  vldcmd, write: 1 get start code, 2 reset the DC
                predictors, 3 reset the bit shifter, 4 reset the BDU, 5
                decode a macroblock, 6 clear the error bits
      20501210  vldmode: bit 0 intra_vlc_format, 2 alternate scan, 6-3
                intra_dc_mult (2, 4 or 8, 1 in place of 0), 7 MPEG-1
      20501220  vldmblock: bits 6-0 quantiser_scale, 7 intra, 8 field DCT
      20501230  vlcbp: the coded block pattern, block 0 in bit 5
      20501240  vldbits: shift the bit shifter on by 0-28 bits
      20501250  vldctrl: bit 0 start code detection, 1 the bit shifter on
      20501260  reset iqValid
      20501300  vldstatus, read: bit 7 iqValid, 1 bad DC code, 0 bad
                AC code
      20501310  vlddata: the next 28 bits of the stream, in bits 27-0
      20501320  vldzeros: its leading zeros, 0-15
      20501330-50  debug views of the registers and state machines

    cf0 (coprCC[0]) in MPE 2's cc is set while vlddata holds 28 valid
    bits, and is clear while the BDU has the bit shifter: searching for a
    start code, or decoding a macroblock until it is done with the stream.
    The N501's decoder waits on cf0 for the next macroblock header rather
    than on the BDU's interrupts.  cf1 (coprCC[1]) is set when a start code
    has been found; vlddata then starts with the code's value (00 00 01 is
    gone).  The BDU interrupts MPE 2 when it has finished with the bit
    shifter for a macroblock (bdumbdone, intsrc bit 22) and on a bad code
    (bduerror, bit 21).

    The BDU's own Communication Bus ID is 73.  A packet's first long holds
    a command in bits 2-0: 1 and 2 fill the intra and non-intra weights
    from the four packets that follow (64 bytes, raster order), 4 fills
    the de-zigzag memory from the sixteen that follow (four 12-bit values
    a packet, one to a long, in zigzag order as the VLD writes them: the
    N501's decoder sends a quantiser matrix in the order of the stream), 5
    and 6 copy the de-zigzag memory into the intra and non-intra weights
    and set iqValid; 3 and 7 read the de-zigzag memory and the weights
    back.

    A macroblock takes the same time whatever it holds: 759 ticks from
    vldcmd 5 to bdumbdone and 150 more until its IDCT is in the MCU, on an
    N501 with blocks of 0 to 63 coefficients, one block coded or six,
    intra or not (nuon-probe's bdu tests).  The BDU's resets leave what
    VLD DMA has brought in the bit shifter, and do not stop a decode
    that is waiting for more data: the player's decoder finds its place
    with start codes.

    TODO:
    - vldcmd 1 (get start code) on an N501: nuon-probe's one try came
      while the BDU was stuck in a decode, so it showed nothing
    - reading the de-zigzag memory and the weights back (commands 3 and
      7), and where vldDc is
    - the debug registers' state machine fields
    - inverse quantization for MPEG-1, which no N501 software has been
      seen to use: quantiser_scale is taken to be doubled, as for MPEG-2
*/

#include "emu.h"
#include "aries.h"

#include <bit>
#include <cmath>
#include <numbers>

#define LOG_BDU  (1U << 1)
#define LOG_VDMA (1U << 2)

#define VERBOSE 0
#include "logmacro.h"

#define LOGBDU(...)  LOGMASKED(LOG_BDU, __VA_ARGS__)
#define LOGVDMA(...) LOGMASKED(LOG_VDMA, __VA_ARGS__)

namespace {

enum : u32
{
	VDMA_CTLA = 0x20501100,
	VDMA_CTLB = 0x20501110,
	VDMA_PTRA = 0x20501120,
	VDMA_PTRB = 0x20501130,

	BDU_CMD = 0x20501200,
	BDU_MODE = 0x20501210,
	BDU_MBLOCK = 0x20501220,
	BDU_CBP = 0x20501230,
	BDU_BITS = 0x20501240,
	BDU_CTRL = 0x20501250,
	BDU_RESET_IQ_VALID = 0x20501260,
	BDU_STATUS = 0x20501300,
	BDU_DATA = 0x20501310,
	BDU_ZEROS = 0x20501320,
	BDU_DEBUG1 = 0x20501330,
	BDU_DEBUG2 = 0x20501340,
	BDU_DEBUG3 = 0x20501350
};

// vdmactl
constexpr u32 VDMA_ACTIVE = 1U << 24, VDMA_COUNT = 0xfffff;

// vldcmd
enum : u32 { CMD_NOP, CMD_START_CODE, CMD_RESET_DC, CMD_RESET_SHIFTER, CMD_RESET_BDU, CMD_DECODE, CMD_CLEAR_ERRORS };

// vldmode, vldmblock, vldctrl and vldstatus bits
constexpr int MODE_INTRA_VLC = 0, MODE_ALT_SCAN = 2, MODE_DC_MULT = 3, MODE_MPEG1 = 7;
constexpr int MBLOCK_INTRA = 7, MBLOCK_FIELD_DCT = 8;
constexpr int CTRL_START_CODES = 0, CTRL_SHIFTER_ON = 1;
constexpr u32 STATUS_IQ_VALID = 1U << 7, STATUS_DC_ERROR = 1U << 1, STATUS_AC_ERROR = 1U << 0;

// intsrc bits
constexpr u32 INT_VDMA_DONE = 1U << 12, INT_VDMA_READY = 1U << 13;
constexpr u32 INT_BDU_ERROR = 1U << 21, INT_BDU_MB_DONE = 1U << 22, INT_MCU_DCT_DONE = 1U << 23;

// the bits vlddata shows
constexpr unsigned DATA_BITS = 28;

// ticks from vldcmd 5 until the BDU is done with a macroblock (bdumbdone)
// and until its IDCT is in the MCU (mcudctdone): the same whatever the
// macroblock holds, from no coefficients to 63 in every block, with one
// block coded or all six (measured on an N501)
constexpr u32 DECODE_TICKS = 759, IDCT_TICKS = 150;

// ISO/IEC 13818-2 scan orders: the raster position of each coefficient
u8 const SCAN[2][64] = {
	{ 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
	  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 },
	{ 0, 8, 16, 24, 1, 9, 2, 10, 17, 25, 32, 40, 48, 56, 57, 49, 41, 33, 26, 18, 3, 11, 4, 12, 19, 27, 34, 42, 50, 58, 35, 43,
	  51, 59, 20, 28, 5, 13, 6, 14, 21, 29, 36, 44, 52, 60, 37, 45, 53, 61, 22, 30, 7, 15, 23, 31, 38, 46, 54, 62, 39, 47, 55, 63 } };

// a variable length code: its bits (without the sign), length, run and
// level; run 64 marks end of block, run 65 the escape
struct vlc { u16 code; u8 length, run; u8 level; };
constexpr u8 VLC_EOB = 64, VLC_ESCAPE = 65;

// Table B.14, DCT coefficients table zero, past its first two entries:
// "1s" (run 0, level 1) is only the first code of a non-intra block,
// where "10" is not end of block
vlc const DCT_B14[] = {
	{ 0b10, 2, VLC_EOB, 0 }, { 0b11, 2, 0, 1 }, { 0b011, 3, 1, 1 }, { 0b0100, 4, 0, 2 }, { 0b0101, 4, 2, 1 },
	{ 0b00101, 5, 0, 3 }, { 0b00111, 5, 3, 1 }, { 0b00110, 5, 4, 1 }, { 0b000110, 6, 1, 2 }, { 0b000111, 6, 5, 1 },
	{ 0b000101, 6, 6, 1 }, { 0b000100, 6, 7, 1 }, { 0b0000110, 7, 0, 4 }, { 0b0000100, 7, 2, 2 }, { 0b0000111, 7, 8, 1 },
	{ 0b0000101, 7, 9, 1 }, { 0b000001, 6, VLC_ESCAPE, 0 },
	{ 0b00100110, 8, 0, 5 }, { 0b00100001, 8, 0, 6 }, { 0b00100101, 8, 1, 3 }, { 0b00100100, 8, 3, 2 },
	{ 0b00100111, 8, 10, 1 }, { 0b00100011, 8, 11, 1 }, { 0b00100010, 8, 12, 1 }, { 0b00100000, 8, 13, 1 },
	{ 0b0000001010, 10, 0, 7 }, { 0b0000001100, 10, 1, 4 }, { 0b0000001011, 10, 2, 3 }, { 0b0000001111, 10, 4, 2 },
	{ 0b0000001001, 10, 5, 2 }, { 0b0000001110, 10, 14, 1 }, { 0b0000001101, 10, 15, 1 }, { 0b0000001000, 10, 16, 1 },
	{ 0b000000011101, 12, 0, 8 }, { 0b000000011000, 12, 0, 9 }, { 0b000000010011, 12, 0, 10 }, { 0b000000010000, 12, 0, 11 },
	{ 0b000000011011, 12, 1, 5 }, { 0b000000010100, 12, 2, 4 }, { 0b000000011100, 12, 3, 3 }, { 0b000000010010, 12, 4, 3 },
	{ 0b000000011110, 12, 6, 2 }, { 0b000000010101, 12, 7, 2 }, { 0b000000010001, 12, 8, 2 }, { 0b000000011111, 12, 17, 1 },
	{ 0b000000011010, 12, 18, 1 }, { 0b000000011001, 12, 19, 1 }, { 0b000000010111, 12, 20, 1 }, { 0b000000010110, 12, 21, 1 },
	{ 0b0000000011010, 13, 0, 12 }, { 0b0000000011001, 13, 0, 13 }, { 0b0000000011000, 13, 0, 14 }, { 0b0000000010111, 13, 0, 15 },
};

// codes of 13 bits and more that the two tables share
vlc const DCT_LONG[] = {
	{ 0b0000000010110, 13, 1, 6 }, { 0b0000000010101, 13, 1, 7 }, { 0b0000000010100, 13, 2, 5 }, { 0b0000000010011, 13, 3, 4 },
	{ 0b0000000010010, 13, 5, 3 }, { 0b0000000010001, 13, 9, 2 }, { 0b0000000010000, 13, 10, 2 }, { 0b0000000011111, 13, 22, 1 },
	{ 0b0000000011110, 13, 23, 1 }, { 0b0000000011101, 13, 24, 1 }, { 0b0000000011100, 13, 25, 1 }, { 0b0000000011011, 13, 26, 1 },
	{ 0b00000000011111, 14, 0, 16 }, { 0b00000000011110, 14, 0, 17 }, { 0b00000000011101, 14, 0, 18 }, { 0b00000000011100, 14, 0, 19 },
	{ 0b00000000011011, 14, 0, 20 }, { 0b00000000011010, 14, 0, 21 }, { 0b00000000011001, 14, 0, 22 }, { 0b00000000011000, 14, 0, 23 },
	{ 0b00000000010111, 14, 0, 24 }, { 0b00000000010110, 14, 0, 25 }, { 0b00000000010101, 14, 0, 26 }, { 0b00000000010100, 14, 0, 27 },
	{ 0b00000000010011, 14, 0, 28 }, { 0b00000000010010, 14, 0, 29 }, { 0b00000000010001, 14, 0, 30 }, { 0b00000000010000, 14, 0, 31 },
	{ 0b000000000011000, 15, 0, 32 }, { 0b000000000010111, 15, 0, 33 }, { 0b000000000010110, 15, 0, 34 }, { 0b000000000010101, 15, 0, 35 },
	{ 0b000000000010100, 15, 0, 36 }, { 0b000000000010011, 15, 0, 37 }, { 0b000000000010010, 15, 0, 38 }, { 0b000000000010001, 15, 0, 39 },
	{ 0b000000000010000, 15, 0, 40 }, { 0b000000000011111, 15, 1, 8 }, { 0b000000000011110, 15, 1, 9 }, { 0b000000000011101, 15, 1, 10 },
	{ 0b000000000011100, 15, 1, 11 }, { 0b000000000011011, 15, 1, 12 }, { 0b000000000011010, 15, 1, 13 }, { 0b000000000011001, 15, 1, 14 },
	{ 0b0000000000010011, 16, 1, 15 }, { 0b0000000000010010, 16, 1, 16 }, { 0b0000000000010001, 16, 1, 17 }, { 0b0000000000010000, 16, 1, 18 },
	{ 0b0000000000010100, 16, 6, 3 }, { 0b0000000000011010, 16, 11, 2 }, { 0b0000000000011001, 16, 12, 2 }, { 0b0000000000011000, 16, 13, 2 },
	{ 0b0000000000010111, 16, 14, 2 }, { 0b0000000000010110, 16, 15, 2 }, { 0b0000000000010101, 16, 16, 2 }, { 0b0000000000011111, 16, 27, 1 },
	{ 0b0000000000011110, 16, 28, 1 }, { 0b0000000000011101, 16, 29, 1 }, { 0b0000000000011100, 16, 30, 1 }, { 0b0000000000011011, 16, 31, 1 },
};

// Table B.15, DCT coefficients table one (intra blocks with
// intra_vlc_format set), up to its 13-bit codes
vlc const DCT_B15[] = {
	{ 0b0110, 4, VLC_EOB, 0 }, { 0b10, 2, 0, 1 }, { 0b010, 3, 1, 1 }, { 0b110, 3, 0, 2 }, { 0b00101, 5, 2, 1 },
	{ 0b0111, 4, 0, 3 }, { 0b00111, 5, 3, 1 }, { 0b000110, 6, 4, 1 }, { 0b00110, 5, 1, 2 }, { 0b000111, 6, 5, 1 },
	{ 0b0000110, 7, 6, 1 }, { 0b0000100, 7, 7, 1 }, { 0b11100, 5, 0, 4 }, { 0b0000111, 7, 2, 2 }, { 0b0000101, 7, 8, 1 },
	{ 0b1111000, 7, 9, 1 }, { 0b000001, 6, VLC_ESCAPE, 0 }, { 0b11101, 5, 0, 5 }, { 0b000101, 6, 0, 6 }, { 0b1111001, 7, 1, 3 },
	{ 0b00100110, 8, 3, 2 }, { 0b1111010, 7, 10, 1 }, { 0b00100001, 8, 11, 1 }, { 0b00100101, 8, 12, 1 },
	{ 0b00100100, 8, 13, 1 }, { 0b000100, 6, 0, 7 }, { 0b00100111, 8, 1, 4 }, { 0b11111100, 8, 2, 3 },
	{ 0b11111101, 8, 4, 2 }, { 0b000000100, 9, 5, 2 }, { 0b000000101, 9, 14, 1 }, { 0b000000111, 9, 15, 1 },
	{ 0b0000001101, 10, 16, 1 }, { 0b1111011, 7, 0, 8 }, { 0b1111100, 7, 0, 9 }, { 0b00100011, 8, 0, 10 },
	{ 0b00100010, 8, 0, 11 }, { 0b00100000, 8, 1, 5 }, { 0b0000001100, 10, 2, 4 }, { 0b000000011100, 12, 3, 3 },
	{ 0b000000010010, 12, 4, 3 }, { 0b000000011110, 12, 6, 2 }, { 0b000000010101, 12, 7, 2 }, { 0b000000010001, 12, 8, 2 },
	{ 0b000000011111, 12, 17, 1 }, { 0b000000011010, 12, 18, 1 }, { 0b000000011001, 12, 19, 1 }, { 0b000000010111, 12, 20, 1 },
	{ 0b000000010110, 12, 21, 1 }, { 0b11111010, 8, 0, 12 }, { 0b11111011, 8, 0, 13 }, { 0b11111110, 8, 0, 14 },
	{ 0b11111111, 8, 0, 15 },
};

// Tables B.12 and B.13, dct_dc_size_luminance and _chrominance: the code
// for each size
struct dc_code { u16 code; u8 length; };
dc_code const DC_SIZE[2][12] = {
	{ { 0b100, 3 }, { 0b00, 2 }, { 0b01, 2 }, { 0b101, 3 }, { 0b110, 3 }, { 0b1110, 4 }, { 0b11110, 5 },
	  { 0b111110, 6 }, { 0b1111110, 7 }, { 0b11111110, 8 }, { 0b111111110, 9 }, { 0b111111111, 9 } },
	{ { 0b00, 2 }, { 0b01, 2 }, { 0b10, 2 }, { 0b110, 3 }, { 0b1110, 4 }, { 0b11110, 5 }, { 0b111110, 6 },
	  { 0b1111110, 7 }, { 0b11111110, 8 }, { 0b111111110, 9 }, { 0b1111111110, 10 }, { 0b1111111111, 10 } } };

// a table indexed by the next 16 bits of the stream: the code's length
// (0 for none), run and level
struct vlc_entry { u8 length = 0, run = 0, level = 0; };

class vlc_lookup
{
public:
	vlc_lookup(bool b15)
	{
		if (b15)
			for (auto const &v : DCT_B15)
				add(v);
		else
			for (auto const &v : DCT_B14)
				add(v);
		for (auto const &v : DCT_LONG)
			add(v);
	}
	vlc_entry const &operator[](u32 bits16) const { return m_table[bits16]; }

private:
	void add(vlc const &v)
	{
		u32 const first = u32(v.code) << (16 - v.length), count = 1U << (16 - v.length);
		for (u32 i = 0; i < count; i++)
			m_table[first + i] = vlc_entry{ v.length, v.run, v.level };
	}
	vlc_entry m_table[1 << 16];
};

vlc_lookup const &dct_table(bool b15)
{
	static vlc_lookup const tables[2] = { vlc_lookup(false), vlc_lookup(true) };
	return tables[b15 ? 1 : 0];
}

} // anonymous namespace

// the 8x8 IDCT, separable, in double precision, rounded and clipped to
// -256..255: well inside IEEE 1180, as VM Labs say theirs is
void nuon_aries2_device::bdu_idct(s16 *block) const
{
	double tmp[64];
	for (int v = 0; v < 8; v++)
		for (int x = 0; x < 8; x++)
		{
			double sum = 0;
			for (int u = 0; u < 8; u++)
				sum += m_idct_basis[x][u] * block[v * 8 + u];
			tmp[v * 8 + x] = sum;
		}
	for (int x = 0; x < 8; x++)
		for (int y = 0; y < 8; y++)
		{
			double sum = 0;
			for (int v = 0; v < 8; v++)
				sum += m_idct_basis[y][v] * tmp[v * 8 + x];
			block[y * 8 + x] = s16(std::clamp<int>(int(std::floor(sum + 0.5)), -256, 255));
		}
}

void nuon_aries2_device::bdu_start()
{
	for (int x = 0; x < 8; x++)
		for (int u = 0; u < 8; u++)
			m_idct_basis[x][u] = (u ? 0.5 : 0.5 / std::numbers::sqrt2) * std::cos((2 * x + 1) * u * std::numbers::pi / 16);

	m_bdu_timer = timer_alloc(FUNC(nuon_aries2_device::bdu_done), this);
	save_item(NAME(m_vdma_ctl));
	save_item(NAME(m_vdma_ptr));
	save_item(NAME(m_vdma_offset));
	save_item(NAME(m_vdma_channel));
	save_item(NAME(m_bs_buf));
	save_item(NAME(m_bs_pos));
	save_item(NAME(m_bs_end));
	save_item(NAME(m_bdu_mode));
	save_item(NAME(m_bdu_mblock));
	save_item(NAME(m_bdu_cbp));
	save_item(NAME(m_bdu_ctrl));
	save_item(NAME(m_bdu_status));
	save_item(NAME(m_bdu_cmd));
	save_item(NAME(m_bdu_bits));
	save_item(NAME(m_bdu_dc_pred));
	save_item(NAME(m_bdu_searching));
	save_item(NAME(m_bdu_start_found));
	save_item(NAME(m_bdu_decode_pending));
	save_item(NAME(m_bdu_weights));
	save_item(NAME(m_bdu_dzz));
	save_item(NAME(m_bdu_comm_cmd));
	save_item(NAME(m_bdu_comm_left));
	save_item(NAME(m_bdu_comm_index));
	save_item(NAME(m_bdu_busy));
}

void nuon_aries2_device::bdu_reset()
{
	for (int c = 0; c < 2; c++)
	{
		m_vdma_ctl[c] = m_vdma_ptr[c] = 0;
		m_vdma_offset[c] = 0;
	}
	m_vdma_channel = 0;
	m_bdu_mode = m_bdu_mblock = m_bdu_cbp = m_bdu_ctrl = m_bdu_status = 0;
	m_bdu_cmd = m_bdu_bits = 0;
	std::fill(std::begin(m_bdu_weights), std::end(m_bdu_weights), 16);
	std::fill(std::begin(m_bdu_dzz), std::end(m_bdu_dzz), 0);
	m_bdu_comm_cmd = m_bdu_comm_left = m_bdu_comm_index = 0;
	m_bdu_busy = false;
	m_bdu_timer->adjust(attotime::never);
	bdu_reset_shifter();
	bdu_reset_dc();
	vdma_ready();
}

void nuon_aries2_device::bdu_reset_shifter()
{
	m_bs_pos = m_bs_end = 0;
	m_bdu_searching = false;
	m_bdu_start_found = false;
	m_bdu_decode_pending = false;
	bdu_flags();
}

// 2^(7 + intra_dc_precision), in units of intra_dc_mult
void nuon_aries2_device::bdu_reset_dc()
{
	u32 const mult = BIT(m_bdu_mode, MODE_DC_MULT, 4);
	s32 const pred = 1024 / (mult ? mult : 1);
	for (auto &p : m_bdu_dc_pred)
		p = pred;
}

u32 nuon_aries2_device::unit_read(u8 mpe, u32 addr)
{
	if (mpe == 1)
	{
		switch (addr)
		{
		case VDMA_CTLA: return m_vdma_ctl[0];
		case VDMA_CTLB: return m_vdma_ctl[1];
		case VDMA_PTRA: return m_vdma_ptr[0];
		case VDMA_PTRB: return m_vdma_ptr[1];
		}
	}
	else if (mpe == 2)
	{
		switch (addr)
		{
		case BDU_STATUS:
			return m_bdu_status;
		case BDU_DATA:
			if (!machine().side_effects_disabled())
				bdu_fill(DATA_BITS);
			return bdu_peek(DATA_BITS);
		case BDU_ZEROS:
		{
			u32 const data = bdu_peek(DATA_BITS);
			return data ? std::min(u32(std::countl_zero(data)) - (32 - DATA_BITS), 15U) : 15;
		}
		case BDU_DEBUG1:
			return (BIT(m_bdu_mode, 0, 8) << 13) | (BIT(m_bdu_cbp, 0, 6) << 7) | (BIT(m_bdu_bits, 0, 5) << 2) | BIT(m_bdu_ctrl, 0, 2);
		case BDU_DEBUG2:
			return (BIT(m_bdu_cmd, 0, 3) << 9) | BIT(m_bdu_mblock, 0, 9);
		case BDU_DEBUG3:
			return std::min(bdu_available(), 63U) << 25;
		}
	}
	if (!machine().side_effects_disabled())
		LOGBDU("%s: MPE %d unit register %08x read, not emulated\n", machine().describe_context(), mpe, addr);
	return 0;
}

void nuon_aries2_device::unit_write(u8 mpe, u32 addr, u32 data)
{
	if (mpe == 1)
	{
		switch (addr)
		{
		case VDMA_CTLA:
		case VDMA_CTLB:
		{
			int const c = addr == VDMA_CTLB;
			LOGVDMA("%s: VLD DMA %c = %08x (pointer %08x)\n", machine().describe_context(), 'A' + c, data, m_vdma_ptr[c]);
			m_vdma_ctl[c] = data & (VDMA_ACTIVE | VDMA_COUNT);
			if (!BIT(m_vdma_ctl[c], 0, 20))
				m_vdma_ctl[c] &= ~VDMA_ACTIVE;
			// a channel started while the other is running waits its turn
			if ((m_vdma_ctl[c] & VDMA_ACTIVE) && (m_vdma_channel == c || !(m_vdma_ctl[m_vdma_channel] & VDMA_ACTIVE)))
				m_vdma_channel = c;
			vdma_ready();
			bdu_continue();
			return;
		}
		case VDMA_PTRA:
		case VDMA_PTRB:
		{
			int const c = addr == VDMA_PTRB;
			m_vdma_ptr[c] = data & 0x007ffff0;
			m_vdma_offset[c] = 0;
			return;
		}
		}
	}
	else if (mpe == 2)
	{
		switch (addr)
		{
		case BDU_CMD:
			bdu_command(data & 7);
			return;
		case BDU_MODE:
			m_bdu_mode = data & 0xff;
			return;
		case BDU_MBLOCK:
			m_bdu_mblock = data & 0x1ff;
			return;
		case BDU_CBP:
			m_bdu_cbp = data & 0x3f;
			return;
		case BDU_BITS:
			m_bdu_bits = data & 0x1f;
			bdu_fill(m_bdu_bits);
			m_bs_pos += std::min(m_bdu_bits, bdu_available());
			bdu_compact();
			bdu_fill(DATA_BITS);
			bdu_flags();
			return;
		case BDU_CTRL:
			m_bdu_ctrl = data & 3;
			bdu_continue();
			return;
		case BDU_RESET_IQ_VALID:
			m_bdu_status &= ~STATUS_IQ_VALID;
			return;
		}
	}
	LOGBDU("%s: MPE %d unit register %08x = %08x, not emulated\n", machine().describe_context(), mpe, addr, data);
}

void nuon_aries2_device::bdu_command(u32 cmd)
{
	LOGBDU("%s: BDU command %d\n", machine().describe_context(), cmd);
	m_bdu_cmd = cmd;
	switch (cmd)
	{
	case CMD_START_CODE:
		m_bdu_start_found = false;
		m_bdu_searching = true;
		bdu_continue();
		break;
	case CMD_RESET_DC:
		bdu_reset_dc();
		break;
	case CMD_RESET_SHIFTER:
		bdu_reset_shifter();
		break;
	case CMD_RESET_BDU:
		m_bdu_mode = m_bdu_mblock = m_bdu_cbp = m_bdu_ctrl = 0;
		m_bdu_status &= STATUS_IQ_VALID;
		m_bdu_timer->adjust(attotime::never);
		m_bdu_busy = false;
		bdu_reset_shifter();
		bdu_reset_dc();
		break;
	case CMD_DECODE:
		m_bdu_decode_pending = true;
		bdu_continue();
		break;
	case CMD_CLEAR_ERRORS:
		m_bdu_status &= ~(STATUS_DC_ERROR | STATUS_AC_ERROR);
		break;
	}
}

// vdmaready is held while either channel is idle
void nuon_aries2_device::vdma_ready()
{
	bool const ready = !(m_vdma_ctl[0] & VDMA_ACTIVE) || !(m_vdma_ctl[1] & VDMA_ACTIVE);
	m_mpe[1]->set_interrupt_level(INT_VDMA_READY, ready);
}

// the next 16 bits from the VLD DMA, or false if neither channel has any
bool nuon_aries2_device::vdma_read(u16 &data)
{
	if (!BIT(m_bdu_ctrl, CTRL_SHIFTER_ON))
		return false;
	int const c = m_vdma_channel;
	if (!(m_vdma_ctl[c] & VDMA_ACTIVE))
		return false;

	address_space &local = m_mpe[1]->space(AS_PROGRAM);
	data = local.read_word(0x20000000 | (m_vdma_ptr[c] + m_vdma_offset[c]));
	m_vdma_offset[c] += 2;
	if (m_vdma_offset[c] == 16)
	{
		m_vdma_ptr[c] = (m_vdma_ptr[c] + 16) & 0x007ffff0;
		m_vdma_offset[c] = 0;
	}
	u32 const count = BIT(m_vdma_ctl[c], 0, 20) - 2;
	m_vdma_ctl[c] = (m_vdma_ctl[c] & ~VDMA_COUNT) | (count & VDMA_COUNT);
	if (!count)
	{
		LOGVDMA("VLD DMA %c done\n", 'A' + c);
		m_vdma_ctl[c] &= ~VDMA_ACTIVE;
		if (m_vdma_ctl[c ^ 1] & VDMA_ACTIVE)
			m_vdma_channel = c ^ 1;
		m_mpe[1]->raise_interrupt(INT_VDMA_DONE);
		vdma_ready();
	}
	return true;
}

u32 nuon_aries2_device::bdu_available() const
{
	return m_bs_end * 8 - m_bs_pos;
}

// take in data until the bit shifter holds at least the bits given, or
// the VLD DMA has no more
bool nuon_aries2_device::bdu_fill(u32 bits)
{
	while (bdu_available() < bits)
	{
		if (m_bs_end + 2 > BS_SIZE)
		{
			bdu_compact(true);
			if (m_bs_end + 2 > BS_SIZE)
				return false;
		}
		u16 data;
		if (!vdma_read(data))
			return false;
		m_bs_buf[m_bs_end++] = data >> 8;
		m_bs_buf[m_bs_end++] = data & 0xff;
	}
	return true;
}

void nuon_aries2_device::bdu_compact(bool force)
{
	u32 const bytes = m_bs_pos >> 3;
	if (!bytes || (!force && bytes < BS_SIZE / 2))
		return;
	std::copy(&m_bs_buf[bytes], &m_bs_buf[m_bs_end], &m_bs_buf[0]);
	m_bs_end -= bytes;
	m_bs_pos -= bytes * 8;
}

// the next n bits (up to 32) at a position, zeros past the end
u32 nuon_aries2_device::bdu_peek_at(u32 pos, unsigned n) const
{
	u64 v = 0;
	u32 const byte = pos >> 3;
	for (u32 i = 0; i < 5; i++)
		v = (v << 8) | (byte + i < m_bs_end ? m_bs_buf[byte + i] : 0);
	return u32((v << (24 + (pos & 7))) >> (64 - n));
}

void nuon_aries2_device::bdu_flags()
{
	// vlddata is not valid while the BDU has the bit shifter
	bool const busy = m_bdu_busy || m_bdu_decode_pending || m_bdu_searching;
	m_mpe[2]->set_coprocessor_flags(!busy && bdu_available() >= DATA_BITS, m_bdu_start_found);
}

// carry on with a start code search or a macroblock that was waiting for
// data
void nuon_aries2_device::bdu_continue()
{
	if (m_bdu_searching)
	{
		// a start code is 23 or more zeros, then a one; vlddata then shows
		// the code's value
		for (;;)
		{
			if (!bdu_fill(32))
				break;
			u32 const next = bdu_peek(32);
			if ((next >> 8) == 1)
			{
				m_bs_pos += 24;
				m_bdu_searching = false;
				m_bdu_start_found = true;
				break;
			}
			// a code can start after the first one, or in a longer run of
			// zeros
			u32 const zeros = u32(std::countl_zero(next));
			m_bs_pos += zeros < 23 ? zeros + 1 : zeros - 23;
			bdu_compact();
		}
	}
	if (m_bdu_decode_pending && !m_bdu_searching)
		bdu_decode();
	bdu_fill(DATA_BITS);
	bdu_flags();
}

// the time on the clock of whichever MPE is running now
attotime nuon_aries2_device::bdu_now() const
{
	for (auto &mpe : m_mpe)
		if (mpe->executing())
			return mpe->local_time();
	return machine().time();
}

// One block's coefficients, in raster order, before inverse
// quantization: 0 when done, 1 when the data ran out, 2 on a bad DC
// code, 3 on a bad AC code
int nuon_aries2_device::bdu_decode_block(u32 &pos, int block, s32 *levels, u32 &codes)
{
	bool const intra = BIT(m_bdu_mblock, MBLOCK_INTRA);
	bool const mpeg1 = BIT(m_bdu_mode, MODE_MPEG1);
	u8 const *const scan = SCAN[BIT(m_bdu_mode, MODE_ALT_SCAN)];
	auto const need = [this, &pos] (u32 bits) { return bdu_fill(pos - m_bs_pos + bits); };

	std::fill(levels, levels + 64, 0);
	int i = 0;
	if (intra)
	{
		// the DC term: its size, then a difference from the predictor of
		// its component (block 4 is Cb, 5 Cr)
		int const c = block < 4 ? 0 : block - 3;
		if (!need(10))
			return 1;
		u32 const bits = bdu_peek_at(pos, 10);
		int size = -1;
		for (int s = 0; s < 12 && size < 0; s++)
		{
			dc_code const &d = DC_SIZE[c ? 1 : 0][s];
			if ((bits >> (10 - d.length)) == d.code)
			{
				size = s;
				pos += d.length;
			}
		}
		if (size < 0)
			return 2;
		codes++;
		if (size)
		{
			if (!need(size))
				return 1;
			u32 const v = bdu_peek_at(pos, size);
			pos += size;
			m_bdu_dc_pred[c] += BIT(v, size - 1) ? s32(v) : s32(v) - s32((1U << size) - 1);
		}
		levels[0] = m_bdu_dc_pred[c];
		i = 1;
	}

	vlc_lookup const &table = dct_table(intra && !mpeg1 && BIT(m_bdu_mode, MODE_INTRA_VLC));
	bool first = !intra;
	for (;;)
	{
		if (!need(16))
			return 1;
		u32 const bits = bdu_peek_at(pos, 16);
		u32 run, level;
		if (first && BIT(bits, 15))
		{
			// "1s", run 0 level 1, in place of end of block
			run = 0;
			level = 1;
			pos += 1;
		}
		else
		{
			vlc_entry const &e = table[bits];
			if (!e.length)
				return 3;
			run = e.run;
			level = e.level;
			pos += e.length;
		}
		first = false;
		codes++;
		if (run == VLC_EOB)
			break;

		s32 value;
		if (run == VLC_ESCAPE)
		{
			// a 6-bit run and the level: 12 bits signed, or for MPEG-1 8
			// bits, extended to 16 by 00 or 80
			if (!need(mpeg1 ? 22 : 18))
				return 1;
			run = bdu_peek_at(pos, 6);
			pos += 6;
			if (mpeg1)
			{
				s32 const first8 = s8(bdu_peek_at(pos, 8));
				pos += 8;
				if (first8 == 0)
					value = bdu_peek_at(pos, 8);
				else if (first8 == -128)
					value = s32(bdu_peek_at(pos, 8)) - 256;
				else
					value = first8;
				if (first8 == 0 || first8 == -128)
					pos += 8;
			}
			else
			{
				value = util::sext(bdu_peek_at(pos, 12), 12);
				pos += 12;
			}
			if (!value)
				return 3;
		}
		else
		{
			if (!need(1))
				return 1;
			value = bdu_peek_at(pos, 1) ? -s32(level) : s32(level);
			pos += 1;
		}
		i += run;
		if (i > 63)
			return 3;
		levels[scan[i++]] = value;
	}
	return 0;
}

// inverse quantization of a block, in place
void nuon_aries2_device::bdu_dequantize(s32 *f, bool intra) const
{
	bool const mpeg1 = BIT(m_bdu_mode, MODE_MPEG1);
	u32 const scale = BIT(m_bdu_mblock, 0, 7);
	u8 const *const weights = &m_bdu_weights[intra ? 64 : 0];
	s32 sum = 0;
	for (int i = 0; i < 64; i++)
	{
		s32 v;
		if (intra && i == 0)
		{
			u32 const mult = BIT(m_bdu_mode, MODE_DC_MULT, 4);
			v = f[0] * s32(mult ? mult : 1);
		}
		else if (f[i])
		{
			s32 const k = intra ? 0 : (f[i] > 0 ? 1 : -1);
			v = (2 * f[i] + k) * s32(weights[i]) * s32(scale) / 32;
			// MPEG-1 makes every coefficient odd
			if (mpeg1 && !(v & 1))
				v -= v > 0 ? 1 : -1;
		}
		else
			v = 0;
		v = std::clamp(v, -2048, 2047);
		f[i] = v;
		sum += v;
	}
	// MPEG-2 mismatch control: the sum made odd at the last coefficient
	if (!mpeg1 && !(sum & 1))
		f[63] += (f[63] & 1) ? -1 : 1;
}

// Decode the macroblock at the bit shifter for the MCU.  If the data runs
// out part way, the bit shifter goes back to its start to wait for more.
void nuon_aries2_device::bdu_decode()
{
	if (!BIT(m_bdu_ctrl, CTRL_SHIFTER_ON))
		return;

	u32 pos = m_bs_pos;
	s32 const dc_pred[3] = { m_bdu_dc_pred[0], m_bdu_dc_pred[1], m_bdu_dc_pred[2] };
	bool const intra = BIT(m_bdu_mblock, MBLOCK_INTRA);
	mcu_macroblock mb;
	mb.cbp = m_bdu_cbp;
	mb.field_dct = BIT(m_bdu_mblock, MBLOCK_FIELD_DCT);
	u32 codes = 0;
	int result = 0;
	for (int b = 0; b < 6 && !result; b++)
	{
		s32 levels[64];
		if (!BIT(m_bdu_cbp, 5 - b))
		{
			std::fill(std::begin(mb.block[b]), std::end(mb.block[b]), 0);
			continue;
		}
		result = bdu_decode_block(pos, b, levels, codes);
		if (result)
			break;
		bdu_dequantize(levels, intra);
		for (int i = 0; i < 64; i++)
			mb.block[b][i] = levels[i];
		bdu_idct(mb.block[b]);
	}

	if (result == 1)
	{
		std::copy(std::begin(dc_pred), std::end(dc_pred), std::begin(m_bdu_dc_pred));
		return;
	}
	m_bdu_decode_pending = false;
	m_bs_pos = pos;
	bdu_compact();
	attotime const now = bdu_now();
	if (result)
	{
		LOGBDU("BDU: bad %s code at bit %d\n", result == 2 ? "DC" : "AC", pos);
		m_bdu_status |= result == 2 ? STATUS_DC_ERROR : STATUS_AC_ERROR;
		m_mpe[2]->raise_interrupt(INT_BDU_ERROR);
		return;
	}

	u32 const ticks = DECODE_TICKS;
	m_bdu_busy = true;
	m_bdu_timer->adjust(now + m_mpe[2]->clocks_to_attotime(ticks) - machine().time());
	mcu_take(mb, now + m_mpe[2]->clocks_to_attotime(ticks + IDCT_TICKS));
}

TIMER_CALLBACK_MEMBER(nuon_aries2_device::bdu_done)
{
	m_bdu_busy = false;
	m_mpe[2]->raise_interrupt(INT_BDU_MB_DONE);
	bdu_fill(DATA_BITS);
	bdu_flags();
}

// A packet for the BDU: a command, or data for the one before
bool nuon_aries2_device::bdu_comm(u8 from, const u32 *packet, u8 info)
{
	if (m_bdu_comm_left)
	{
		for (int i = 0; i < 4; i++)
		{
			if (m_bdu_comm_cmd == 4)
			{
				// four values a packet, one a long, as the VLD writes them:
				// in zigzag order
				u32 const k = m_bdu_comm_index++;
				if (k < 64)
					m_bdu_dzz[SCAN[0][k]] = BIT(packet[i], 0, 12);
			}
			else
			{
				for (int byte = 0; byte < 4; byte++)
				{
					u32 const k = m_bdu_comm_index++;
					if (k < 64)
						m_bdu_weights[(m_bdu_comm_cmd == 1 ? 64 : 0) + k] = BIT(packet[i], 24 - 8 * byte, 8);
				}
			}
		}
		m_bdu_comm_left--;
		return true;
	}

	u32 const cmd = BIT(packet[0], 0, 3);
	LOGBDU("%s: BDU command packet %d from %02x\n", machine().describe_context(), cmd, from);
	m_bdu_comm_cmd = cmd;
	m_bdu_comm_index = 0;
	switch (cmd)
	{
	case 1:
	case 2:
		m_bdu_comm_left = 4;
		break;
	case 4:
		m_bdu_comm_left = 16;
		break;
	case 5:
	case 6:
		// the de-zigzag memory's values as weights
		for (int i = 0; i < 64; i++)
			m_bdu_weights[(cmd == 5 ? 64 : 0) + i] = m_bdu_dzz[i] & 0xff;
		m_bdu_status |= STATUS_IQ_VALID;
		break;
	default:
		LOGBDU("BDU command %d not emulated\n", cmd);
		break;
	}
	return true;
}
