// license:BSD-3-Clause
// copyright-holders:James Edwards

/*************************************************************************
NUON Enhanced DVD Player / Samsung DVD-N501
Hardware info by Guru

Brief Overview (summarized from info found on the internet)
--------------
NUON was a co-processor (i.e. Integrated Circuit) that was released around 2000 by VM Labs, Inc. It was initially announced in 1999 as 'Project X'.
It was added to a very limited number of DVD players so they could play special DVD discs with interactive content (usually games).
These players have features like most other DVD players and can also play VCD, CD Audio discs and MP3 audio.
There is a built-in graphical interface with a 'Light Show' known as the "Virtual Light Machine 2" written by Jeff Minter of Llamasoft fame which
shows graphical effects when CDs and MP3s are played. This is very similar to the VLM on the Atari Jaguar.
The NUON players have the ability to smooth fast forward and fast rewind and zoom/pan DVD Video discs.
The technology was abandoned after a few years due to poor sales because it was competing (and losing) against the Sony Playstation 2
and other much more powerful and well supported video game consoles that had a lot more game titles available.
Additionally VM Labs went bankrupt in 2002 so there was zero support for it after that point.

Externally the units look like any other DVD player but have a NUON logo on the front.
There were several models of NUON DVD players manufactured with Samsung being the most common with the most models released....
Motorola Blackbird (only for developers)
Motorola Streamaster 5000 (set top box)
Raite Optoelectronics RDP-741
RCA (Thomson multimedia) DRC300N
RCA (Thomson multimedia) DRC480N
Samsung - DVD-N2000 (Extiva)
          DVD-N501  Service manual available with technical info, block diagrams and schematics. Search 'dvdn501.pdf service manual'.
          DVD-N504  Asia/Europe only
          DVD-N505  Asia/Europe only
          DVD-N591  Korea only
Toshiba - SD2300
There were also two models announced but not released: Samsung DVD-N705, Oritron DVD900.

Some of the players came bundled with a game controller and a few 3rd-party controllers were produced....
Warrior Digital Gamepad HPI-2000 - Bundled with Samsung DVD-N2000. Digital only with 10 buttons and a D-pad.
Stealth Controller (HPI)         - Resembles the N64 controller and has digital buttons/D-pad and an analog stick.
Logitech Gamepad for NUON        - Digital buttons/D-pad and an analog stick.
Samsung NUON controller          - Digital only with 10 buttons and a D-pad.


NUON-Specific Discs
-------------------

Games Released                        NUON-Enhanced Movies Released
--------------                        -----------------------------
Tempest 3000 (dumped)                 The Adventures of Buckaroo Banzai Across the 8th Dimension
Freefall 3050 A.D. (dumped)           Bedazzled (2000 remake)
Merlin Racing (dumped)                Dr. Dolittle 2
Space Invaders X.L. (dumped)          Planet of the Apes (2001 remake)
Iron Soldier 3 (dumped)
Ballistic (dumped)                    Samplers/Demos Released
The Next Tetris (dumped)              -----------------------
Crayon Shin-chan 3 (dumped)           Interactive Sampler (three different versions)
                                      Nuon Games + Demos (collection from Nuon-Dome)
                                      Nuon-Dome PhillyClassic 5 Demo Disc (give-away collection)
                                      Motorola BlackBird Demonstration Pack

There were also a number of homebrew titles made available.
It was noted that only the Samsung and RCA units can run homebrew software and the Samsung DVD-N501 is the most compatible unit
although news on May 29th 2022 states that the authentication keys were discovered so that's no longer a limitation and now all other
Nuon models should be able to run homebrew titles.
More NUON information can be found at https://www.nuon-dome.com


Assembled Unit Layout (for Samsung DVD-N501)
---------------------

Rear Plate: Samsung Digital Video Disc Player DVD-N501 XAA 2001.05
Front Identification: Samsung NUON Enhanced DVD Player / DVD-N501

                               (ANALOG   )   (DIGITAL  )
  |-------- VIDEO OUT--------| (AUDIO OUT)   (AUDIO OUT)
  Y Pr Pb    SVIDEO   COMPOSITE  L     R      COAX  OPTICAL
|-||-||-||-----||-------||-------||----||------||---||-----------------------|
| |                                                  |                       |
| |                                                  |  |------------------| |
| |                      |------------------------|  |  |                  | |
| |                      |                        |  |  |                  | |
| |   DVD EXTIVA JACK    |                        |  |  |                  | |
| | AH41-00322A REV:01   |                        |  |  |                  | |
| |                      |                        |  |  |                  | |
| |    (connectors       |     DVD DRIVE UNIT     |  |  |    DVD EXTIVA    | |
| |   and power supply)  |       ASSEMBLY         |  |  |     MAIN B/D     | |
| |                      |       (ABOVE)          |  |  |                  | |
| |                      |                        |  |  |                  | |
| |                      |                        |  |  |                  | |
| |                      |                        |  |  |                  | |
| |                      |                        |  |  |                  | |
| |                      |                        |  |  |                  | |
| |----------------------|------------------------|--|  |                  | |
| |---------------|      |                        |     |                  | |
| |PWR+LED+JOY BD |      |------------------------|     |------------------| |
| |---------------|          |---TRAY FACE-----|                             |
|--||-----||-||--------------|-----------------|-||---||---||---||----||--||-|
 POWER    JOYSTICK            VF DISPLAY       OPEN   FIT  PLAY STOP BACK FWD
 BUTTON   CONNECTORS              (BELOW)      CLOSE       PAUSE


PCB Info
--------

Power Board:
DVD EXTIVA JACK AH41-00322A REV:01

The JACK PCB contains these main parts....
All of the external jacks
Switch-Mode Power Supply
Vacuum-Fluorescent Display
NEC uPD78F0233 Micro-controller with 24kB internal flash ROM and 912 bytes internal RAM; 768b + 32b + 112b VFD RAM. Clock input 5.000MHz.
  - Labelled on PCB as FIC1
  - Stock NEC part pre-programmed at the factory as a VFD driver.
  - Processes the infrared signal from the remote.
  - Processes the front panel button presses.
    Note this IC very common and used in many models of DVD players.
5.000MHz Oscillator for the uPD78F0233
ROHM BA4560 Dual Operational Amplifier
ASAHI KASEI AK4382A 24-bit 2-channel DAC
Mitsumi MM1540A Video Output Driver which provides S-Video, Y Pb Pr Component Video and Composite Video. Labelled on PCB as VIC1


Main Board:
CODE NO : AH41-00324A REV. 00
DVD EXTIVA MAIN B/D 2001.03.27
TVE1-1E/0030CY (sticker)
|-------------------------------------------------------------|
|  |------|    MIC2          20MHz             33.8688MHz     |
|  | NIC7 |                |------|                        SW7|
|  |      |                | MIC1 |           |--------| SIC2 |
|  |------|         NIC2   |      |           |        |      |
|                          |------|           | SIC1   |   SW6|
|        |--------|                           |        |      |
|  NIC12 |  NIC1  |                           |--------|   SW5|
|        |        | NIC13                                     |
|        |--------|                                        SW4|
|                                                   |-----|   |
|       108MHz  |----|                     |-----|  |SIC3 |   |
|          NIC5 |VIC1|                     |RIC1 |  |-----|SW3|
|  NIC11        |----|CN9                  |-----|   DCN2     |
|           CN8        PCN1               DCN1        DCN3 SW2|
|-------------------------------------------------------------|
Notes:
      All parts have xICy location on the PCB.
      y is the IC# and x is for the IC function group.
      M for Main processor related parts
      N for NUON related parts
      S for Digital Servo/DSP related parts
      R for Laser pick-up / RF related parts
      V for Video related parts
      F for front panel related parts (see JACK PCB above)

      MIC1 - Toshiba TMP91C219F TLCS-900/L1-Series 16-bit Micro-controller. Clock input 20.000MHz
             Has internal 2kB RAM, no main ROM and 2kB boot ROM. A vanilla boot program may have been provided by default in all chips
             produced but it is unknown if the internal boot ROM has been programmed or is used/not used.
             On the PCB the BOOT pin is tied HIGH so the chip is set to run in Multi-Chip Mode. The datasheet states....
             "Multi-Chip Mode: After a reset, the device starts executing the external memory program."
             When BOOT is tied low the datasheet states....
             "Multi-Boot Mode: This mode is used to rewrite the external flash memory by serial transfer (UART) or ATAPI transfer.
             After a reset, internal boot program starts up, executing an on-board rewrite program."
             This suggests the boot ROM is only used for re-writing the flash ROM and possibly only used for factory programming or
             not used at all when using a common external EPROM.
             Since BOOT is hardwired high the boot ROM (if programmed) is not used when the DVD player operates normally and is therefore
             not required for emulation purposes.
             The Memory Map changes slightly depending on how the BOOT pin is set but basically they are identical except for the boot
             ROM memory location.

                                Multi-Chip Mode           Multi-Boot Mode
                                ---------------           ---------------
             000000h-000fffh    Internal I/O (4kB)        Same
             001000h-0017ffh    Internal RAM (2kB)        Same
             001800h-01f7ffh    External Memory           Same
             01f800h-01ffffh    Boot ROM (2kB)            External Memory
             020000h-fff7ffh    External Memory           Same
             fff800h-fffeffh    External Memory           Boot ROM (2kB)
             ffff00h-ffffffh    Vector Table (256 bytes)  Same

      MIC2 - AMIC A290021T 256kBx8-bit DIP32 Flash ROM (compatible with 29F020/28F020/27C020 etc). Dumped as DVD-N501_XAA_VER1.2.MIC2
      NIC1 - "NUON (M) XCMMP-L3CZP 0K93E ZKAA0102 TAIWAN" in BGA272 package. (M)=Motorola logo
             This is the NUON graphics co-processor. The specific revision in the Samsung DVD-N501 is ARIES 2.1 according to the schematics.
             Clock input 108.000MHz on pin 114 X-PLL_CLKI. The chip is noted on the internet as running internally at 54MHz [108/2]
             It was stated that a tiny boot-loader inside the chip loads part of the TSOP48 flash ROM into RAM then jumps to it.
NIC2/NIC12 - Samsung K4S641632D-TC80 1Mx16-bit x4 Banks (64Mbit) SDRAM
     NIC11 - Atmel AT49BV1614 2MBx8-bit (16Mbit) TSOP48 Flash ROM. Dumped as DVD-N501_XAA_VER1.2.NIC11
     NIC13 - Burr-Brown PLL1700E Multi-Clock Generator Phase Lock Loop (PLL). Master clock input 27.000MHz [108/4] is generated
             by NIC1 on pin 237 X_VCLK. Pin 2 is tied LOW so the chip is operated in 3-wire software mode.
      NIC5 - Samsung KS24C021 256byte x8-bit (2Kbit) Serial EEPROM. Dumped as DVD-N501_XAA_VER1.2.NIC5
             Data appears to be country/region, language and other audio/video settings. The default parental lock code 9999 is present at byte 0x44h.
      NIC7 - Samsung KS999F. Unknown purpose but appears to be a PLCC44 CPLD. Also marked 'ORBIT 61744 0117 U46373.3'
             The block diagram shows this chip as 'Sally' which is likely the code name of the same chip used on the Samsung DVD-N2000 Main PCB.
      VIC1 - Philips SAA7128H Digital Video Encoder. This chip is very common and used in many models of DVD players.
      RIC1 - Samsung S5L1462A01-Q0 KA1462X-Series RF Signal Processor. This receives the optical signal from the laser pick-up
             and produces the data-generating RF signal, the servo error signal for stable servo control and the monitor signal.
             This chip is very common and used in many models of DVD players.
      SIC1 - Samsung S5L1454A01-Q0 KA1454X-Series Digital Video Disc Player/Decoder, Digital Servo Controller and Digital Signal Processor (DSP)
             Clock input 33.8688MHz on pin 95. The datasheet block diagram states there is internal ROM and SRAM.
             The SRAM stores the digital servo internal data. The amount of internal RAM and ROM is unknown.
             This chip is very common and used in many models of DVD players.
      SIC2 - EliteMT M11B416256A-35J 256kB x16-bit (4Mbit) 72MHz EDO Page Mode DRAM
      SIC3 - Fairchild KA3017 Spindle + 4-Channel Motor Driver for tracking actuator, focus actuator, sled servo motor, tray motor
             and 3-phase BLDC spindle motor.
       CN8 - 35-pin connector joining to the JACK PCB (Digital Audio and Video Output Signals)
       CN9 - 7-pin connector joining to front panel joystick PCB
      DCN1 - 35-pin connector joining to DVD drive (Data from DVD & Motor/Servo Control Signals)
      DCN2 - 5-pin connector joining to DVD drive (Tray Motor)
      DCN3 - 3-pin connector for outputs from the front panel buttons joining to CN2 on the JACK PCB. These connect to the uPD78F0233 MCU.
      PCN1 - 10-pin power input connector joining to the JACK PCB
       SW2 - Push button for DVD tray Open/Close
       SW3 - Push button for Play/Pause                                \
       SW4 - Push button labeled 'FIT'. Stretches video to fill screen | SW# taken from schematic as all buttons
       SW5 - Push button for Stop                                      | on the PCB are labelled only 'SW3'
       SW6 - Push button for skipping chapters/tracks backward         |
       SW7 - Push button for skipping chapters/tracks forward          /

Note the same basic Samsung DVD chipset was used in many DVD players. For example Hitachi DV-P415U, which appears to be a near identical
unit with identical chips and near identical VFD (minus 'MP3') compared to the Samsung DVD-N501 but without the NUON features.


NUON Memory Map
---------------

The NUON reaches memory over two buses (see cpu/nuon/aries.cpp for the chip's own map). From VM Labs' NUON architecture
manual (revision 26), the N501 service manual's schematics (AH68-00885A, May 2001) and the N501 firmware.

Main Bus
  40000000-407fffff  NIC12 SDRAM, 8MB, 16-bit   On the NUON's SDRAM pins (X_SD_*). Its second chip select is unused.

Other Bus (System Bus)
  80000000-807fffff  NIC2 SDRAM, 8MB, 16-bit    On the System Bus pins (SYS_D0-15, SYS_A2-17, SYSRAS, SYSCAS).
                                                The BIOS is copied to 80785000 and runs there.
  90000000-90ffffff  NIC7 (KS999F "Sally")      On general purpose chip select 0. Registers at SYS_A2-A6 and SYS_A23,
                                                data on SYS_D16-23. See below.
  a0000000-a0ffffff  nothing                    Chip select 1 only goes to a test point.
  f0000000-f0ffffff  NIC11 flash, 2MB           On the NUON's ROM bus, an 8-bit multiplexed bus: three 74VHC574
                                                (NIC8-10) latch A0-A20 off the data lines, so the flash repeats
                                                every 2MB. It is in byte mode and its WE is connected, so the NUON
                                                can program it. Layout of the firmware update release:
                     f0000000  MPE boot code; SDRAM and clock setup at f0000800
                     f0004200  BIOS loader: copies the BIOS jump table to 80000000 and BIOS 1.3.52 to 80785000
                     f0030000  NUONROM-DISK directory, with hal (Samsung HAL), pe (VM Labs Presentation Engine),
                               target (Samsung's player application) and ui.dat (menus)

Other NUON connections
  - GPIO 2 and 3 (the Serial Peripheral Bus, an I2C master) drive SCL and SDA to the KS24C021 EEPROM (address A0,
    write enabled) and the SAA7128H video encoder.
  - The coded data interface takes the disc's data from the S5L1454 (SIC1): CVDATA0-7, CVCLK (STROBE), CVREQ
    (REQUEST) and CVENAB (DACK). A DVD's sectors come from the S5L1454's buffer. For a CD the HAL puts the
    interface in I2S mode and the S5L1454's CD output comes straight off the disc: frames of samples, or data
    sectors still scrambled, a 16-bit word's high byte first. The player's program on MPE 1 puts the bytes back in
    order, finds each sector's sync, descrambles it and takes the sectors it asked for.
  - The S5L1454's CD output reaches the NUON on its second audio input (GPIO 4-6), an I2S input. For a data CD the
    HAL has the input pass what comes in to the coded data interface (ain2Special 7C); for an audio CD it has the
    input send the samples to MPE 1 (ain2Special 0), which passes them on to the audio output and the screen's
    visualizer. MAME sends the data to the coded data interface itself.
  - The controller ports (CP_CLK, CP_DOUT1/2, CP_DIN1/2) go through a 74HC244 (JIC2), enabled by CP_ENA_B.
  - The audio interface drives SDAT0-2, SBCLK, SWCLK and SPDIF to the AK4382A and the digital outputs. The PLL1700
    (NIC13) makes the audio master clock, and the HAL sets its sample rate over GPIO 12-14 (MD, MC, ML).
  - GPIO 0 and 1 come from Sally's GP_IO0/1.

Sally (NIC7)
  Bridges the NUON's System Bus to two clocked serial links with request lines:
  - TXD0, RXD0, SCLK0, SRQ0, RRQ0 to the TMP91C219F's serial channel 0. RRQ0 is its INT1; it drives SRQ0 on P71.
  - TXD, RXD, SCLK, SRQ, RRQ to the uPD780232 front controller (FIC1) on the jack board: its serial interface 1
    (P25-P27), with SRQ on P24/BUSY and RRQ on INTP1.
  It also carries some of the disc interface's control lines (TOS, SEL_CDI, DTER, CA_REQ, CAS_DATA). Its registers,
  as the HAL and the MIC2 program use them, are described at sally_r below.

  The host takes one-byte commands from the NUON, with 0 to 4 bytes of data: 00-0C, with 1 data byte for 04, 4
  for 05 and 3 for 09-0C, and the requests 40 (status, 5 bytes back), 41 (pick a TOC entry), 42 (the TOC entry,
  5 bytes back) and 43 (10 bytes back). The HAL asks for the status once a second.

Host CPU (TMP91C219F) memory map
  Its external bus is 8 bits wide with 20 address lines, A0-A19. The MIC2 program sets up these chip selects:
  000000-000fff  internal I/O
  001000-0017ff  internal RAM
  400000-7fffff  CS3: the S5L1454 (SIC1) host port. A0 picks the index (even) or data (odd) register; the program
                 uses 500000-500001. 1+N waits from DSPWAIT.
  f80000-ffffff  CS2: MIC2 flash, 256KB, read only (its PGM pin is tied high)
  P83-P85 talk to the KA1462 RF amplifier (RFDATA, STB, RFCLK); AN0-AN3 (PA1-PA4) read SENSE, SLOCK, MIRR and RFO.
  P10-P13 are the deck's CLOSE and OPEN switches, FR (an output) and LIMITSW. P53 and P54 drive the tray motor
  open and closed. PZ2 resets the S5L1454. P90 (INT5) and P94 (TB0's capture input) share a line that pulses
  during the focus search. PA0, behind a 100 ohm resistor, must read high before each servo command.
  The DSP's interrupt (DSPIRQ) most likely reaches INT0, which the program sets up on a falling edge.

Reset
  The front controller drives MRST (P35), which resets the TMP91C219F and Sally and goes to the NUON's reset logic.

The front controller
  The uPD78F0233 (FIC1) reads the front panel buttons and the remote's receiver, drives the display, and talks to
  the NUON through Sally. Its program is not dumped. What it sends, as the HAL takes it: a command byte and a data
  byte; commands 0-2 carry remote codes, which the HAL turns into the player's key numbers with a table. The front
  panel's buttons send the same codes as the remote's keys (skip back 11, skip forward 12, read on an N501), and
  Screen Fit, which only the panel has, sends 3F. MAME sends the keys that way (the REMOTE inputs), each as command
  0, again after half a second and then every 108ms while held.

Not known yet
  - The rest of the front controller's messages: the commands the HAL sends it (00, 03-06, 08, 09, 0D at start-up),
    which drive the display, and its own commands 1-4; the front panel's Play and Stop codes (taken to be the
    remote's), and 3B, which it sends at power-on and as a disc loads.
  - What most of the S5L1454's servo commands do. Its data processor's registers follow Samsung's datasheet; see
    sic1_data_r.


Emulation status of the other chips
-----------------------------------

  KS24C021 (NIC5)   I2C_24C02, loaded with the dumped contents, on the NUON's serial peripheral bus. It holds the
                    player's settings (menu language, country and so on).
  SAA7128H (VIC1)   Not emulated. It turns the NUON's CCIR 656 output into analogue video and is set up over I2C.
                    The screen uses CCIR 601 NTSC timing (13.5MHz, 858 x 525, 720 x 480 visible), as the XAA unit is NTSC.
  AK4382A           Not emulated. A stereo I2S DAC fed by the NUON's audio interface, hence the stereo speakers. The front
                    controller sets it up over its 3-wire interface (CS1, CCLK, CDTI) and drives its mute and reset.
  PLL1700E (NIC13)  Its mode register, as far as the sample rate: the NUON's audio clock is its 256fs output. It
                    makes the audio clocks from the 27MHz the NUON outputs on X_VCLK.
  MM1540A           Analogue video output driver; nothing to emulate.
  TMP91C219F        TMP91C219, running the MIC2 program. Sally passes its messages.
  uPD78F0233        The schematic calls it a uPD780232. Stood in for by the uPD78053; its internal flash is not dumped.
  KS999F (NIC7)     Partly: the host link; messages to the front controller complete, and the remote's keys
                    come back from it. See sally_r.
  S5L1454A (SIC1)   Partly: a model of what its servo reports back, enough for the MIC2 program's start-up
                    and calibration, with the tray, the sled and the RF amplifier's trims, track and layer
                    jumps; and of its data processor's buffer, filled from a DVD image (CHD) of one layer or
                    two (taken to be on opposite track paths, the layer break at half the image), and the
                    sectors it sends the NUON; for a CD image, each frame's subcode Q and the CD output.
  S5L1462A (RIC1)   Only its serial registers are kept, for the model above.

*************************************************************************/


#include "emu.h"

#include "bus/nuon_ctrl/ctrl.h"
#include "cpu/nuon/aries.h"
#include "cpu/tlcs900/tmp91c219.h"
#include "cpu/upd78k/upd78k0.h"
#include "imagedev/cdromimg.h"
#include "imagedev/snapquik.h"
#include "machine/i2cmem.h"

#include "screen.h"
#include "softlist_dev.h"
#include "speaker.h"

#include "multibyte.h"

#include <bit>
#include <cmath>
#include <numbers>

#define LOG_SEEK (1U << 1) // track jumps
#define LOG_DATA (1U << 2) // buffering and transfers to the NUON

#define VERBOSE (0)
#include "logmacro.h"

#define LOGSEEK(...) LOGMASKED(LOG_SEEK, __VA_ARGS__)
#define LOGDATA(...) LOGMASKED(LOG_DATA, __VA_ARGS__)


namespace {

class n5xx_state : public driver_device
{
public:
	n5xx_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_maincpu(*this, "maincpu"),
		m_nuon(*this, "nuon"),
		m_ctrl(*this, "ctrl%u", 1U),
		m_disc(*this, "disc"),
		m_eeprom(*this, "ks24c021"),
		m_remote(*this, "REMOTE%u", 0U)
	{ }

	void n501(machine_config &config);

private:
	required_device<tmp91c219_device> m_maincpu;
	required_device<nuon_aries2_device> m_nuon;
	required_device_array<nuon_control_port_device, 2> m_ctrl;
	required_device<cdrom_image_device> m_disc;
	required_device<i2c_24c02_device> m_eeprom;

	uint32_t screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);

	// the PLL1700's three-wire interface, on the NUON's GPIO pins
	void pll_md_w(int state) { m_pll_md = state; }
	void pll_mc_w(int state);
	void pll_ml_w(int state);
	void pll_set_rate();
	uint8_t m_pll_md = 0, m_pll_mc = 0, m_pll_ml = 0;
	uint16_t m_pll_shift = 0;
	uint16_t m_pll_mode = 0;

	// where a quickloaded program goes in Main Bus SDRAM, and the loader
	static constexpr u32 QUICKLOAD_BASE = 0x40400000, QUICKLOAD_LOADER = QUICKLOAD_BASE - 0x100;
	DECLARE_QUICKLOAD_LOAD_MEMBER(quickload_cb);

	bool ctrl_exchange(int port, bool command, u32 data, u32 &answer) { return m_ctrl[port]->exchange(command, data, answer); }
	void ctrl_reset(int port) { m_ctrl[port]->reset_devices(); }
	TIMER_CALLBACK_MEMBER(quickload_start);
	emu_timer *m_quickload_timer = nullptr;

	uint8_t sic1_r(offs_t offset);
	void sic1_w(offs_t offset, uint8_t data);
	void sic1_servo_command(uint8_t command, uint16_t data);
	uint16_t sic1_servo_read(uint16_t address);
	uint8_t sic1_data_r(uint8_t reg);
	void sic1_data_w(uint8_t reg, uint8_t data);
	void track_jump(int tracks);
	TIMER_CALLBACK_MEMBER(sector_tick);
	emu_timer *m_sector_timer = nullptr;

	// the S5L1454's data processor and its buffer
	void dsp_reset();
	void update_dsp_irq();
	uint16_t unit_r(uint8_t reg) const { return (m_sic1_reg[reg] & 0x03) << 8 | m_sic1_reg[reg + 1]; }
	void unit_w(uint8_t reg, uint16_t unit) { m_sic1_reg[reg] = unit >> 8; m_sic1_reg[reg + 1] = unit & 0xff; }
	void id_w(uint8_t reg, uint32_t id) { put_u32be(&m_sic1_reg[reg], id); }
	uint32_t sector_id(uint32_t psn) const;
	void read_sector(uint32_t psn, uint8_t *data);
	uint32_t layer0_sectors() const;
	void cd_frame();
	void cd_raw_sector(uint32_t lba, uint8_t *sector);
	void cd_data_sector(uint32_t lba, uint8_t *sector);
	void cd_subcode_q();
	bool two_layers() const { return layer0_sectors() < m_disc->get_dvd_sector_count(); }
	void buffer_sector();
	uint16_t waiting() const;
	static uint16_t sector_iec(uint32_t id);
	static uint32_t sector_edc(uint8_t const *header, uint8_t const *data);
	TIMER_CALLBACK_MEMBER(transfer_tick);
	emu_timer *m_transfer_timer = nullptr;
	TIMER_CALLBACK_MEMBER(cd_output_tick);
	emu_timer *m_cd_output_timer = nullptr;
	TIMER_CALLBACK_MEMBER(cd_audio_tick);
	emu_timer *m_cd_audio_timer = nullptr;

	// the deck: tray and sled
	uint8_t host_port1_r();
	void host_port5_w(uint8_t data);
	void host_portz_w(uint8_t data);
	void host_port8_w(uint8_t data);
	void rf_write(uint8_t reg, uint8_t data);
	uint16_t rfo_r();
	void sled_move(int steps);
	bool spindle_on() const { return m_sic1_command[0x38] >= 0x0100; }
	uint8_t host_porta_r();
	TIMER_CALLBACK_MEMBER(spindle_fg);
	emu_timer *m_fg_timer = nullptr;
	bool focus_locked() const { return (m_sic1_command[0x02] & 0x6000) != 0; }
	TIMER_CALLBACK_MEMBER(deck_tick);
	emu_timer *m_deck_timer = nullptr;

	// NIC7 "Sally"
	uint32_t sally_r(offs_t offset, uint32_t mem_mask);
	void sally_w(offs_t offset, uint32_t data, uint32_t mem_mask);
	void sally_send();
	uint8_t sally_host_r();
	void sally_host_w(uint8_t data);
	void sally_host_port7_w(uint8_t data);
	TIMER_CALLBACK_MEMBER(sally_panel_done);
	emu_timer *m_sally_panel_timer = nullptr;

	// the remote, as the front controller passes its keys on
	TIMER_CALLBACK_MEMBER(remote_poll);
	void panel_deliver();
	emu_timer *m_remote_timer = nullptr;
	required_ioport_array<2> m_remote;
	int32_t m_remote_key = -1;  // the key held, by its code
	uint8_t m_remote_repeat = 0; // polls until it is sent again
	uint8_t m_panel_queue[8]{}; // codes waiting for the HAL to take them
	uint8_t m_panel_count = 0;

	void main_map(address_map &map) ATTR_COLD;
	void nuon_main_map(address_map &map) ATTR_COLD;
	void nuon_other_map(address_map &map) ATTR_COLD;

	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	uint8_t m_sic1_index = 0;
	uint8_t m_sic1_byte = 0;         // which byte of a long register is next
	uint32_t m_sic1_long = 0;
	uint16_t m_sic1_command[0x60]{}; // the servo commands' last data
	uint16_t m_sic1_address = 0;
	std::unique_ptr<uint16_t[]> m_sic1_ram;
	uint8_t m_sic1_reg[0xa0]{};
	uint8_t m_dsp_irq[2]{};  // 4a, 4b
	uint32_t m_psn = 0x2d000; // the sector under the pickup
	uint8_t m_layer = 0;      // the layer in focus
	// a CD: the frame under the pickup (00:00:00 is 0, the lead-in before
	// it), its subcode Q, and which entry of the lead-in's table of
	// contents comes next
	int32_t m_cd_frame = -11000;
	uint8_t m_cd_q[10]{};
	uint8_t m_cd_toc_entry = 0;
	uint16_t m_cd_sample = 0;
	// a CD's output to the NUON (over I2S): whole sectors, 2352 bytes,
	// 16 bytes at a time, far quicker than they come off the disc
	static constexpr unsigned CD_SECTOR = 2352, CD_QUEUE = 8;
	static constexpr attotime CD_OUTPUT_PERIOD = attotime::from_usec(20);
	uint8_t m_cd_out[CD_QUEUE][CD_SECTOR]{};
	uint8_t m_cd_out_head = 0, m_cd_out_count = 0;
	uint16_t m_cd_out_pos = 0;
	// and the same frame to the NUON's audio input 2 as it comes off the
	// disc, a pair of 16-bit samples at 44.1kHz (silence when muted)
	static constexpr unsigned CD_SAMPLES = CD_SECTOR / 4;
	uint8_t m_cd_audio[CD_SECTOR]{};

	// A sector unit number is a bank (bits 8-9), an ECC block (bits 4-7, 0-12)
	// and a sector in it (bits 0-3).  The player has one bank, 4Mbit of DRAM,
	// so a unit number is also the sector's place in the buffer.
	static constexpr uint32_t DRAM_SIZE = 0x80000;
	static constexpr uint16_t UNIT_NONE = 0x3ff;
	static uint16_t next_unit(uint16_t unit) { return (unit & 0x0f) != 0x0f ? unit + 1 : ((unit & 0xf0) == 0xc0 ? 0 : (unit & 0xf0) + 0x10); }
	static bool unit_valid(uint16_t unit) { return unit < 0xd0; }
	std::unique_ptr<uint8_t[]> m_dram;
	uint32_t m_dram_waddr = 0; // the host's write (20-23) and read (70-73) pointers
	uint32_t m_dram_raddr = 0;
	uint16_t m_unit_w = UNIT_NONE; // where the next sector off the disc goes
	bool m_buffering = false;
	uint16_t m_unit_t = 0x1ff;  // the next sector to go to the NUON
	uint16_t m_unit_next = UNIT_NONE; // the first sector neither sent nor passed over
	uint16_t m_to_send = 0;     // sectors left to send (3a/3b)
	uint8_t m_sending[12 + 0x800 + 4]; // the sector going out
	uint16_t m_sending_size = 0;
	uint16_t m_sent = 0;        // how much of it has gone

	// the remote's keys are looked at every 12ms; a key held is sent again
	// after half a second, then every 108ms as an NEC-format remote repeats
	// (the player takes each one as a press; how the front controller
	// spaces them is a guess)
	static constexpr attotime REMOTE_POLL = attotime::from_msec(12);
	static constexpr uint8_t REMOTE_DELAY = 42, REMOTE_REPEAT = 9;
	static constexpr int TRAY_TRAVEL = 100; // ticks of 10ms
	static constexpr int SLED_TRAVEL = 300;
	// FG periods in the middle of the windows the program wants at the inner
	// tracks: timer B0 counts 6.4us ticks, 0x104-0x16e for a DVD, 0x2b5-0x3a5 for a CD
	static constexpr attotime FG_PERIOD_DVD = attotime::from_usec(2000);
	static constexpr attotime FG_PERIOD_CD = attotime::from_usec(5120);
	attotime fg_period() const { return BIT(m_sic1_command[0x08], 10) ? FG_PERIOD_CD : FG_PERIOD_DVD; }
	int32_t m_tray = 0;  // 0 closed, TRAY_TRAVEL open
	uint8_t m_tray_motor = 0;
	int32_t m_sled = 50; // 0 at the inner limit
	bool m_sled_limit = false;
	uint8_t m_host_port8 = 0;
	uint16_t m_rf_shift = 0;
	uint8_t m_rf_bits = 0;
	uint8_t m_rf_reg[16]{};
	attotime m_focus_sweep = attotime::never; // when the last focus sweep (servo command 01) started

	uint8_t m_sally_out[14]{};  // the bytes the NUON writes
	uint8_t m_sally_in[14]{};   // the bytes it reads back
	uint8_t m_sally_status = 0;
	uint8_t m_sally_send = 0;   // the message to the host, and how much has gone
	uint8_t m_sally_sent = 0;
	uint8_t m_sally_answer = 5; // the answer expected from it, and how much has come
	uint8_t m_sally_answered = 0;
	uint8_t m_host_port7 = 0;
};

void n5xx_state::machine_start()
{
	m_quickload_timer = timer_alloc(FUNC(n5xx_state::quickload_start), this);
	m_sally_panel_timer = timer_alloc(FUNC(n5xx_state::sally_panel_done), this);
	m_remote_timer = timer_alloc(FUNC(n5xx_state::remote_poll), this);
	m_remote_timer->adjust(REMOTE_POLL, 0, REMOTE_POLL);
	save_item(NAME(m_remote_key));
	save_item(NAME(m_remote_repeat));
	save_item(NAME(m_panel_queue));
	save_item(NAME(m_panel_count));
	m_sic1_ram = std::make_unique<uint16_t[]>(0x10000);
	m_deck_timer = timer_alloc(FUNC(n5xx_state::deck_tick), this);
	m_deck_timer->adjust(attotime::from_msec(10), 0, attotime::from_msec(10));
	m_fg_timer = timer_alloc(FUNC(n5xx_state::spindle_fg), this);
	m_sector_timer = timer_alloc(FUNC(n5xx_state::sector_tick), this);
	m_sector_timer->adjust(attotime::from_hz(676), 0, attotime::from_hz(676));
	save_item(NAME(m_sic1_reg));
	save_item(NAME(m_dsp_irq));
	save_item(NAME(m_psn));
	save_item(NAME(m_layer));
	save_item(NAME(m_cd_frame));
	save_item(NAME(m_cd_q));
	save_item(NAME(m_cd_toc_entry));
	save_item(NAME(m_cd_sample));
	save_item(NAME(m_cd_out));
	save_item(NAME(m_cd_out_head));
	save_item(NAME(m_cd_out_count));
	save_item(NAME(m_cd_out_pos));
	save_item(NAME(m_cd_audio));
	save_item(NAME(m_pll_md));
	save_item(NAME(m_pll_mc));
	save_item(NAME(m_pll_ml));
	save_item(NAME(m_pll_shift));
	save_item(NAME(m_pll_mode));
	m_dram = std::make_unique<uint8_t[]>(DRAM_SIZE);
	save_pointer(NAME(m_dram), DRAM_SIZE);
	save_item(NAME(m_dram_waddr));
	save_item(NAME(m_dram_raddr));
	save_item(NAME(m_unit_w));
	save_item(NAME(m_buffering));
	save_item(NAME(m_unit_t));
	save_item(NAME(m_unit_next));
	save_item(NAME(m_to_send));
	save_item(NAME(m_sending));
	save_item(NAME(m_sending_size));
	save_item(NAME(m_sent));
	m_transfer_timer = timer_alloc(FUNC(n5xx_state::transfer_tick), this);
	m_cd_output_timer = timer_alloc(FUNC(n5xx_state::cd_output_tick), this);
	m_cd_audio_timer = timer_alloc(FUNC(n5xx_state::cd_audio_tick), this);
	dsp_reset();
	m_fg_timer->adjust(fg_period() / 2, 0);
	save_item(NAME(m_tray));
	save_item(NAME(m_tray_motor));
	save_item(NAME(m_sled));
	save_item(NAME(m_sled_limit));
	save_item(NAME(m_host_port8));
	save_item(NAME(m_rf_shift));
	save_item(NAME(m_rf_bits));
	save_item(NAME(m_rf_reg));
	save_item(NAME(m_focus_sweep));
	save_item(NAME(m_sic1_index));
	save_item(NAME(m_sic1_byte));
	save_item(NAME(m_sic1_long));
	save_item(NAME(m_sic1_command));
	save_item(NAME(m_sic1_address));
	save_pointer(NAME(m_sic1_ram), 0x10000);
	save_item(NAME(m_sally_out));
	save_item(NAME(m_sally_in));
	save_item(NAME(m_sally_status));
	save_item(NAME(m_sally_send));
	save_item(NAME(m_sally_sent));
	save_item(NAME(m_sally_answer));
	save_item(NAME(m_sally_answered));
	save_item(NAME(m_host_port7));
}

uint32_t n5xx_state::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	return m_nuon->screen_update(screen, bitmap, cliprect);
}

// A NUON program (COFF) loaded as a NUON disc's would be, without the disc:
// once the player is up, MPE 3 is pointed at a few instructions that do
// what the BIOS's _LoadGame does after reading the file from the disc
// (_BiosResume, which unloads the player, then _CacheConfigX), then hand
// the file to _MemLoadCoff to load and start on MPE 3.  The file goes in
// Main Bus SDRAM from QUICKLOAD_BASE, the instructions just below it.
QUICKLOAD_LOAD_MEMBER(n5xx_state::quickload_cb)
{
	static constexpr u32 QUICKLOAD_MAX = 0x400000;
	static const u16 loader[] = {
		0x8900, 0x8090, 0x95c0, 0xbe20, // st_s #$20101000,sp
		0x8c03, 0xb000, 0xdfe0,         // mv_s #$80760000,r31
		0x8d8a, 0x8000, 0xdc01,         // mv_s #$b1500001,r0
		0x8c00, 0x0019, 0xdc98,         // mv_s #$80000338,r4 (_BiosResume)
		0x9224, 0xbf00,                 // jsr (r4),nop
		0x9401, 0xb610,                 // mv_s #513,r0
		0x9422, 0xb601,                 // mv_s #34,r1
		0x8c00, 0x0018, 0xdc88,         // mv_s #$80000308,r4 (_CacheConfigX)
		0x9224, 0xbf00,                 // jsr (r4),nop
		0xdc03,                         // mv_s #3,r0 (on MPE 3)
		0x8a02, 0x0000, 0xdc20,         // mv_s #$40400000,r1 (the file, at QUICKLOAD_BASE)
		0xdc41,                         // mv_s #1,r2 (run it)
		0xdc60,                         // mv_s #0,r3
		0x8c00, 0x000b, 0xdc90,         // mv_s #$80000170,r4 (_MemLoadCoff)
		0x9224, 0xbf00,                 // jsr (r4),nop
		0x9220, 0xb800 };               // bra .,nop

	u64 const length = image.length();
	if (length < 20 || length > QUICKLOAD_MAX)
		return std::make_pair(image_error::INVALIDLENGTH, "The program is too short or longer than 4 MB");
	std::vector<u8> file(length);
	if (image.fread(file.data(), length) != length)
		return std::make_pair(image_error::UNSPECIFIED, "Could not read the program");
	if (file[0] != 0x01 || file[1] != 0x20)
		return std::make_pair(image_error::INVALIDIMAGE, "Not a NUON COFF program");

	address_space &sdram = m_nuon->space(nuon_aries2_device::AS_MAIN_BUS);
	for (u32 i = 0; i < length; i++)
		sdram.write_byte(QUICKLOAD_BASE + i, file[i]);
	for (u32 i = 0; i < std::size(loader); i++)
		sdram.write_word(QUICKLOAD_LOADER + i * 2, loader[i]);

	// the player runs threads on MPE 3, switched by its interrupt handlers;
	// the loader takes over its own thread, the next time that runs
	m_quickload_timer->adjust(attotime::zero, 0, attotime::from_usec(10));
	return std::make_pair(std::error_condition(), std::string());
}

TIMER_CALLBACK_MEMBER(n5xx_state::quickload_start)
{
	// the player's program is at 80010000, and no interrupt is being handled
	address_space &mpe3 = m_nuon->mpe(3).space(AS_PROGRAM);
	u32 const pc = mpe3.read_dword(0x20500070);
	if (pc < 0x80010000 || pc >= 0x80400000 || (mpe3.read_dword(0x205000f0) & 0x22))
		return;
	m_quickload_timer->adjust(attotime::never);
	mpe3.write_dword(0x20500000, 1);                // mpectl: go clear
	mpe3.write_dword(0x20500070, QUICKLOAD_LOADER); // pcexec
	mpe3.write_dword(0x20500000, 2);                // mpectl: go
}

// The S5L1454's host port, as the MIC2 program uses it.  It writes an index
// at even addresses, then reads or writes that register's bytes at odd ones.
// Registers 00-9f are bytes.  a0-ff are longs, sent high byte first: the
// servo commands 00-5f, whose 16-bit data is the long's top half (20-5f are
// filter coefficients).  Command 1e sets an address in the servo's memory
// (bit 12 the bank, bit 8 the page, bits 0-7 the word), 1f writes there and
// steps the address on, and d9 reads it back (high byte first).
uint8_t n5xx_state::sic1_r(offs_t offset)
{
	if (!BIT(offset, 0))
		return m_sic1_index;

	uint8_t data = 0;
	if (m_sic1_index == 0xd9)
	{
		data = BIT(sic1_servo_read(m_sic1_address), m_sic1_byte ? 0 : 8, 8);
		if (!machine().side_effects_disabled())
			m_sic1_byte ^= 1;
	}
	else if (m_sic1_index < 0xa0)
	{
		data = sic1_data_r(m_sic1_index);
		if (!machine().side_effects_disabled())
			LOG("%s: SIC1 register %02x read %02x\n", machine().describe_context(), m_sic1_index, data);
	}
	return data;
}

void n5xx_state::sic1_w(offs_t offset, uint8_t data)
{
	if (!BIT(offset, 0))
	{
		m_sic1_index = data;
		m_sic1_byte = 0;
	}
	else if (m_sic1_index >= 0xa0)
	{
		m_sic1_long = (m_sic1_long << 8) | data;
		if (++m_sic1_byte == 4)
		{
			m_sic1_byte = 0;
			sic1_servo_command(m_sic1_index - 0xa0, m_sic1_long >> 16);
		}
	}
	else
	{
		LOG("%s: SIC1 register %02x = %02x\n", machine().describe_context(), m_sic1_index, data);
		sic1_data_w(m_sic1_index, data);
	}
}

// The data processor's byte registers (00-9f).  It pulls DSPIRQ (INT0) low
// while any of the interrupt status bits in 4a and 4b is set and enabled in 0a
// and 0b; reading 4a or 4b clears it.  For a DVD:
//   4a bit 7  a sector ID has been read: 4c is its status (bit 7 an error),
//             60-63 the ID (60 bit 0 the layer, 61-63 the sector number)
//      bit 6  the sector just descrambled is a DSI (navigation) pack: 86/87
//             is its unit, 9c-9f its ID
//      bit 3  an ECC block is corrected: 82/83 is its first unit, 94-97 its ID
//   4b bit 6  a block copy (12 bit 0) is done
// Sectors go to the DRAM from the unit in 30/31 while 12 bit 7 is set, each
// block is corrected (12 bit 5) and descrambled once its 16 sectors are in,
// and 80/81, 82/83 and 88/89 say how far each step has got (3ff for none).
// The host reads and writes the DRAM through 70-73 and 20-23: three address
// bytes, then the data, which steps the address on.  Data sector unit n is at
// n * 0x800, and its ID, IEC, CPR_MAI and EDC (16 bytes) at 7e000 + n * 0x20.
uint8_t n5xx_state::sic1_data_r(uint8_t reg)
{
	switch (reg)
	{
	case 0x4a:
	case 0x4b:
	{
		uint8_t const data = m_dsp_irq[reg - 0x4a];
		if (!machine().side_effects_disabled() && BIT(m_sic1_reg[0x0c], 0))
		{
			m_dsp_irq[reg - 0x4a] = 0;
			update_dsp_irq();
		}
		return data;
	}
	case 0x4c: return 0x00; // bit 0: a bad subcode Q frame
	case 0x50: case 0x51: case 0x52: case 0x53: case 0x54:
	case 0x55: case 0x56: case 0x57: case 0x58: case 0x59:
		// a CD's subcode Q: control and ADR, track, index (or point), the
		// time in the track, zero, the absolute time (or the point's)
		if (m_disc->exists() && m_disc->is_cd())
			return m_cd_q[reg - 0x50];
		break;
	case 0x60: case 0x61: case 0x62: case 0x63:
		return BIT(sector_id(m_psn), 8 * (0x63 - reg), 8);
	case 0x70: return BIT(m_dram_raddr, 16, 5);
	case 0x71: return BIT(m_dram_raddr, 8, 8);
	case 0x72: return BIT(m_dram_raddr, 0, 8);
	case 0x73:
	{
		uint8_t const data = m_dram[m_dram_raddr & (DRAM_SIZE - 1)];
		if (!machine().side_effects_disabled())
			m_dram_raddr = (m_dram_raddr + 1) & 0x1fffff;
		return data;
	}
	case 0x8a: return waiting() >> 8;
	case 0x8b: return waiting() & 0xff;
	case 0x20: return BIT(m_dram_waddr, 16, 5);
	case 0x21: return BIT(m_dram_waddr, 8, 8);
	case 0x22: return BIT(m_dram_waddr, 0, 8);
	}
	return m_sic1_reg[reg];
}

void n5xx_state::sic1_data_w(uint8_t reg, uint8_t data)
{
	m_sic1_reg[reg] = data;
	switch (reg)
	{
	case 0x0a:
	case 0x0b:
		update_dsp_irq();
		break;

	case 0x0d:
		// bit 7 low resets the decoder
		if (!BIT(data, 7))
		{
			dsp_reset();
			m_sic1_reg[0x0d] |= 0x80;
		}
		break;

	case 0x11:
		// bit 6 cancels a transfer
		if (BIT(data, 6))
		{
			m_transfer_timer->adjust(attotime::never);
			m_sent = 0;
		}
		break;

	case 0x12:
		if (!BIT(data, 7))
			m_buffering = false;
		// bit 6 starts a transfer, which goes on after it is cleared
		if (BIT(data, 6) && m_transfer_timer->expire().is_never())
		{
			m_unit_t = m_unit_next = unit_r(0x34);
			m_to_send = get_u16be(&m_sic1_reg[0x3a]);
			m_sent = 0;
			LOGDATA("%.3f: transfer of %d sectors from unit %03x\n", machine().time().as_double(), m_to_send, m_unit_t);
			// 16 bytes a tick
			attotime const period = attotime::from_nsec(BIT(m_sic1_reg[0x19], 2) ? 16 * 240 : 16 * 480);
			m_transfer_timer->adjust(period, 0, period);
		}
		if (BIT(data, 0))
		{
			// copy a sector from the unit in 3d/3e to the one in 40/41
			uint16_t const from = unit_r(0x3d), to = unit_r(0x40);
			if (unit_valid(from) && unit_valid(to))
				std::copy_n(&m_dram[from * 0x800], 0x800, &m_dram[to * 0x800]);
			m_sic1_reg[0x12] &= ~0x01;
			m_dsp_irq[1] |= 0x40;
			update_dsp_irq();
		}
		break;

	case 0x20: m_dram_waddr = (m_dram_waddr & 0x0ffff) | (data & 0x1f) << 16; break;
	case 0x21: m_dram_waddr = (m_dram_waddr & 0x1f00ff) | data << 8; break;
	case 0x22: m_dram_waddr = (m_dram_waddr & 0x1fff00) | data; break;
	case 0x23:
		m_dram[m_dram_waddr & (DRAM_SIZE - 1)] = data;
		m_dram_waddr = (m_dram_waddr + 1) & 0x1fffff;
		break;

	// setting where a step starts resets how far it has got
	case 0x30:
	case 0x31:
		m_unit_w = unit_r(0x30);
		m_buffering = false;
		unit_w(0x80, UNIT_NONE);
		break;

	case 0x32:
	case 0x33:
		unit_w(0x82, UNIT_NONE);
		break;

	case 0x42:
	case 0x43:
		unit_w(0x88, UNIT_NONE);
		m_unit_next = unit_r(0x42);
		break;

	case 0x70: m_dram_raddr = (m_dram_raddr & 0x0ffff) | (data & 0x1f) << 16; break;
	case 0x71: m_dram_raddr = (m_dram_raddr & 0x1f00ff) | data << 8; break;
	case 0x72: m_dram_raddr = (m_dram_raddr & 0x1fff00) | data; break;
	}
}

void n5xx_state::dsp_reset()
{
	m_dsp_irq[0] = m_dsp_irq[1] = 0;
	m_buffering = false;
	m_unit_w = UNIT_NONE;
	m_unit_t = 0x1ff;
	m_unit_next = UNIT_NONE;
	m_sent = 0;
	m_transfer_timer->adjust(attotime::never);
	unit_w(0x80, UNIT_NONE);
	unit_w(0x82, UNIT_NONE);
	unit_w(0x84, 0x1ff);
	unit_w(0x86, 0);
	unit_w(0x88, UNIT_NONE);
	m_sic1_reg[0x0c] |= 0x01;
	update_dsp_irq();
}

void n5xx_state::update_dsp_irq()
{
	bool const irq = (m_dsp_irq[0] & m_sic1_reg[0x0a]) || (m_dsp_irq[1] & m_sic1_reg[0x0b]);
	m_maincpu->set_input_line(TLCS900_INT0, irq ? CLEAR_LINE : ASSERT_LINE);
}

// A sector's ID: bits 2-3 of the top byte say which zone it is in (lead-in,
// data or lead-out), bit 0 the layer
uint32_t n5xx_state::sector_id(uint32_t psn) const
{
	uint32_t const sectors = m_disc->get_dvd_sector_count();
	if (m_layer)
	{
		// layer 1 of an opposite track path disc: the complement of layer
		// 0's numbers at the same radius, its data from the outside in
		uint32_t const start = ~(0x30000 + layer0_sectors() - 1) & 0xffffff;
		uint32_t const end = start + (sectors - layer0_sectors());
		uint32_t const zone = (psn < start) ? 2 : (psn < end) ? 0 : 2;
		return zone << 26 | 1 << 24 | (psn & 0xffffff);
	}
	uint32_t const end = 0x30000 + (two_layers() ? layer0_sectors() : sectors);
	uint32_t const zone = (psn < 0x30000) ? 1 : (psn < end) ? 0 : 2;
	return zone << 26 | (psn & 0xffffff);
}

// The sectors on layer 0: all of them on a single-layer disc; on a disc too
// big for one layer (an image holds no layer break), half, in whole ECC
// blocks
uint32_t n5xx_state::layer0_sectors() const
{
	constexpr uint32_t ONE_LAYER = 0x26054f - 0x30000 + 1;
	uint32_t const sectors = m_disc->get_dvd_sector_count();
	return sectors <= ONE_LAYER ? sectors : ((sectors + 1) / 2 + 15) & ~15U;
}

// A disc image holds the data zone, from sector 30000 (on two layers, layer
// 0's and then layer 1's).  The lead-in's control data zone (2f200-2fdff)
// repeats a 16 sector block, whose first sector, the physical format
// information, says how big the disc is: this makes up a DVD-ROM's, of one
// layer or of two on opposite track paths.
void n5xx_state::read_sector(uint32_t psn, uint8_t *data)
{
	std::fill_n(data, 0x800, 0);
	uint32_t const sectors = m_disc->get_dvd_sector_count();
	uint32_t const l0 = layer0_sectors();
	if (m_layer)
	{
		uint32_t const start = ~(0x30000 + l0 - 1) & 0xffffff;
		if (psn >= start && psn - start < sectors - l0)
			m_disc->read_data(l0 + (psn - start), data, 0);
	}
	else if (psn >= 0x30000 && psn - 0x30000 < l0)
		m_disc->read_data(psn - 0x30000, data, 0);
	else if (psn >= 0x2f200 && psn < 0x2fe00 && (psn & 0x0f) == 0 && sectors)
	{
		data[0] = 0x01; // DVD-ROM, version 1
		data[1] = 0x02; // 120mm, up to 10.08Mbps
		data[2] = two_layers() ? 0x31 : 0x01; // one layer or two (opposite track paths), embossed
		data[3] = 0x00; // 0.267um a bit, 0.74um a track
		put_u32be(&data[4], 0x30000); // the data zone
		if (two_layers())
		{
			// its end on layer 1, and layer 0's end
			put_u32be(&data[8], (~(0x30000 + l0 - 1) & 0xffffff) + (sectors - l0) - 1);
			put_u32be(&data[12], 0x30000 + l0 - 1);
		}
		else
			put_u32be(&data[8], 0x30000 + sectors - 1);
	}
}

// The sector under the pickup goes to the buffer: writing starts at the
// sector whose place in its ECC block matches the unit's in its block
void n5xx_state::buffer_sector()
{
	if (!unit_valid(m_unit_w))
		return;
	if (!m_buffering)
	{
		if ((m_psn & 0x0f) != (m_unit_w & 0x0f))
			return;
		m_buffering = true;
		LOGDATA("%.3f: buffering from sector %x into unit %03x\n", machine().time().as_double(), m_psn, m_unit_w);
	}

	uint16_t const unit = m_unit_w;
	uint32_t const id = sector_id(m_psn);
	read_sector(m_psn, &m_dram[unit * 0x800]);
	uint8_t *const header = &m_dram[0x7e000 + unit * 0x20];
	std::fill_n(header, 0x20, 0);
	put_u32be(&header[0], id);
	put_u16be(&header[4], sector_iec(id));
	put_u32be(&header[0x10], sector_edc(header, &m_dram[unit * 0x800]));
	unit_w(0x80, unit);
	m_unit_w = next_unit(unit);

	// a whole block is in: correct it and descramble its sectors
	if ((unit & 0x0f) == 0x0f && BIT(m_sic1_reg[0x12], 5))
	{
		uint16_t const first = unit & ~0x0f;
		unit_w(0x82, first);
		id_w(0x94, id - 0x0f);
		m_dsp_irq[0] |= 0x08;
		for (int i = 0; i < 16; i++)
		{
			uint16_t const u = first + i;
			uint8_t const *const d = &m_dram[u * 0x800];
			unit_w(0x88, u);
			// a navigation pack: a system header, then the PCI packet (private
			// stream 2, sub-stream 00)
			if (get_u32be(&d[0x0e]) == 0x000001bb && get_u32be(&d[0x26]) == 0x000001bf && d[0x2c] == 0x00)
			{
				unit_w(0x86, u);
				id_w(0x9c, id - 0x0f + i);
				m_dsp_irq[0] |= 0x40;
			}
		}
	}
}

// A DVD's track spirals out from radius 24mm, where the data zone starts at
// sector 30000, 0.74um a turn; a sector is 5.15mm of track.  A jump moves the
// pickup by whole turns, and lands where the spiral is at the new radius.
void n5xx_state::track_jump(int tracks)
{
	if (m_disc->exists() && m_disc->is_cd())
	{
		// a CD's program area starts at radius 25mm, 1.6um a turn; a frame
		// is about 17.3mm of track (1.3m/s)
		constexpr double R0 = 25.0, PITCH = 1.6e-3, FRAME = 17.33;
		double const r = std::sqrt(std::max(R0 * R0 + double(m_cd_frame) * PITCH * FRAME / std::numbers::pi, 1.0));
		double const to = std::clamp(r + tracks * PITCH, 22.0, 58.0);
		m_cd_frame = int32_t(std::floor((to * to - R0 * R0) * std::numbers::pi / (PITCH * FRAME)));
		LOGSEEK("%.3f: track jump %d to CD frame %d\n", machine().time().as_double(), tracks, m_cd_frame);
		return;
	}
	constexpr double R0 = 24.0, PITCH = 0.74e-3, SECTOR = 5.1455;
	// on layer 1 the radius goes with the complement of the sector number
	uint32_t const here = m_layer ? ~m_psn & 0xffffff : m_psn;
	double const r = std::sqrt(std::max(R0 * R0 + (double(here) - 0x30000) * PITCH * SECTOR / std::numbers::pi, 1.0));
	double const to = std::max(r + tracks * PITCH, 1.0);
	int64_t const psn = 0x30000 + int64_t(std::floor((to * to - R0 * R0) * std::numbers::pi / (PITCH * SECTOR)));
	uint32_t const there = uint32_t(std::clamp<int64_t>(psn, 0x20000, 0x26054f));
	m_psn = m_layer ? ~there & 0xffffff : there;
	LOGSEEK("%.3f: track jump %d to sector %x\n", machine().time().as_double(), tracks, m_psn);
}

// A CD frame passes the pickup: its subcode Q is ready (register 4b bit 7)
void n5xx_state::cd_frame()
{
	m_cd_frame++;
	cd_subcode_q();
	m_dsp_irq[1] |= 0x80;
	update_dsp_irq();

	// unmuted (register 1b bit 2), the frame's sector goes out whole
	uint32_t const lba = m_cd_frame - 150;
	std::fill_n(m_cd_audio, CD_SECTOR, 0);
	if (BIT(m_sic1_reg[0x1b], 2) || m_cd_frame < 150 || lba >= m_disc->get_track_start(0xaa))
		return;
	if (m_cd_out_count == CD_QUEUE)
	{
		// the NUON fell behind: the oldest goes
		m_cd_out_head = (m_cd_out_head + 1) % CD_QUEUE;
		m_cd_out_count--;
		m_cd_out_pos = 0;
	}
	uint8_t *const sector = m_cd_out[(m_cd_out_head + m_cd_out_count) % CD_QUEUE];
	cd_raw_sector(lba, sector);
	m_cd_out_count++;
	if (m_cd_output_timer->expire().is_never())
		m_cd_output_timer->adjust(CD_OUTPUT_PERIOD, 0, CD_OUTPUT_PERIOD);
	std::copy_n(sector, CD_SECTOR, m_cd_audio);
}

// A sector as it is on the disc: an audio track's samples, or a data
// sector whole: the sync, the header (the absolute time in BCD, the mode),
// and the data, which a mode 1 sector the image keeps only the data of
// gets its EDC and ECC for; and all but the sync scrambled, as the drive's
// CD-ROM decoder would undo but the N501's player does itself (MPE 1
// descrambles what comes over I2S)
void n5xx_state::cd_raw_sector(uint32_t lba, uint8_t *sector)
{
	if (m_disc->get_track_type(m_disc->get_track(lba)) == cdrom_file::CD_TRACK_AUDIO)
	{
		// an image keeps the samples big-endian; on the disc a sample's
		// low byte comes first
		if (!m_disc->read_data(lba, sector, cdrom_file::CD_TRACK_RAW_DONTCARE))
			std::fill_n(sector, CD_SECTOR, 0);
		for (unsigned i = 0; i < CD_SECTOR; i += 2)
			std::swap(sector[i], sector[i + 1]);
		return;
	}
	cd_data_sector(lba, sector);
	// the scrambler: x^15 + x + 1, from 1, least significant bit first
	uint16_t lfsr = 1;
	for (unsigned i = 12; i < CD_SECTOR; i++)
	{
		uint8_t mask = 0;
		for (int b = 0; b < 8; b++)
		{
			mask |= (lfsr & 1) << b;
			lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 1)) & 1) << 14);
		}
		sector[i] ^= mask;
	}
}

void n5xx_state::cd_data_sector(uint32_t lba, uint8_t *sector)
{
	static uint8_t const sync[12] = { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00 };
	auto const &track = m_disc->get_toc().tracks[m_disc->get_track(lba)];
	std::fill_n(sector, CD_SECTOR, 0);
	if (track.datasize == CD_SECTOR)
	{
		m_disc->read_data(lba, sector, cdrom_file::CD_TRACK_RAW_DONTCARE);
		return;
	}
	std::copy(std::begin(sync), std::end(sync), sector);
	put_u24be(&sector[12], cdrom_file::lba_to_msf(lba + 150));
	bool const mode1 = track.trktype == cdrom_file::CD_TRACK_MODE1;
	sector[15] = mode1 ? 1 : 2;
	if (track.datasize > CD_SECTOR - 16)
		return;
	m_disc->read_data(lba, &sector[16], cdrom_file::CD_TRACK_RAW_DONTCARE);
	if (mode1)
	{
		// the EDC: a CRC of everything before it, least significant bit first
		uint32_t edc = 0;
		for (int i = 0; i < 0x810; i++)
		{
			edc ^= sector[i];
			for (int b = 0; b < 8; b++)
				edc = (edc >> 1) ^ ((edc & 1) ? 0xd8018001 : 0);
		}
		put_u32le(&sector[0x810], edc);
		cdrom_file::ecc_generate(sector);
	}
}

// The CD output, 16 bytes at a time as the coded data interface has room;
// each sector's first byte is the top of the sector
TIMER_CALLBACK_MEMBER(n5xx_state::cd_output_tick)
{
	if (!m_cd_out_count)
	{
		m_cd_output_timer->adjust(attotime::never);
		return;
	}
	if (!m_nuon->cdi_request())
		return;
	uint8_t const *const sector = m_cd_out[m_cd_out_head];
	// I2S sends a 16-bit word's high byte first, the disc's second byte
	uint8_t data[16];
	for (unsigned i = 0; i < 16; i++)
		data[i] = sector[m_cd_out_pos + (i ^ 1)];
	m_nuon->cdi_write(data, 16, !m_cd_out_pos);
	m_cd_out_pos += 16;
	if (m_cd_out_pos == CD_SECTOR)
	{
		m_cd_out_pos = 0;
		m_cd_out_head = (m_cd_out_head + 1) % CD_QUEUE;
		m_cd_out_count--;
	}
}

// The CD's output clock, a pair of samples at 44.1kHz: each sample's low
// byte first, the left channel first.  A frame takes 588 of them, 75 a
// second at 1x.
TIMER_CALLBACK_MEMBER(n5xx_state::cd_audio_tick)
{
	if (++m_cd_sample == CD_SAMPLES)
	{
		m_cd_sample = 0;
		if (spindle_on() && focus_locked())
			cd_frame();
		else
			std::fill_n(m_cd_audio, CD_SECTOR, 0);
	}
	uint8_t const *const pair = &m_cd_audio[m_cd_sample * 4];
	m_nuon->audio_input(2, get_s16le(&pair[0]), get_s16le(&pair[2]));
}

// Subcode Q, mode 1, for the frame under the pickup: in the lead-in the
// table of contents (each track's start, then A0 the first track, A1 the
// last and A2 the lead-out's start), each entry three times in turn; in the
// program area and the lead-out the track, index and times
void n5xx_state::cd_subcode_q()
{
	auto const bcd = [] (uint32_t v) { return uint8_t((v / 10) << 4 | (v % 10)); };
	auto const msf = [&bcd] (uint8_t *q, uint32_t frames) { q[0] = bcd(frames / 4500); q[1] = bcd(frames / 75 % 60); q[2] = bcd(frames % 75); };
	int const tracks = m_disc->get_last_track();
	uint32_t const leadout = m_disc->get_track_start(0xaa) + 150;
	auto const control = [this] (int track) { return uint8_t(m_disc->get_track_type(track) == cdrom_file::CD_TRACK_AUDIO ? 0x01 : 0x41); };
	std::fill(std::begin(m_cd_q), std::end(m_cd_q), 0);
	if (m_cd_frame < 0)
	{
		int const entry = m_cd_toc_entry++ / 3 % (tracks + 3);
		uint32_t const t = uint32_t(m_cd_frame + 20000);
		msf(&m_cd_q[3], t);
		if (entry < tracks)
		{
			m_cd_q[0] = control(entry);
			m_cd_q[2] = bcd(entry + 1);
			msf(&m_cd_q[7], m_disc->get_track_start(entry) + 150);
		}
		else if (entry == tracks)
		{
			m_cd_q[0] = control(0);
			m_cd_q[2] = 0xa0;
			m_cd_q[7] = 0x01;
		}
		else if (entry == tracks + 1)
		{
			m_cd_q[0] = control(tracks - 1);
			m_cd_q[2] = 0xa1;
			m_cd_q[7] = bcd(tracks);
		}
		else
		{
			m_cd_q[0] = control(tracks - 1);
			m_cd_q[2] = 0xa2;
			msf(&m_cd_q[7], leadout);
		}
		return;
	}
	uint32_t const frame = uint32_t(m_cd_frame);
	if (frame >= leadout)
	{
		m_cd_q[0] = control(tracks - 1);
		m_cd_q[1] = 0xaa;
		m_cd_q[2] = 0x01;
		msf(&m_cd_q[3], frame - leadout);
		msf(&m_cd_q[7], frame);
		return;
	}
	uint32_t const lba = frame >= 150 ? frame - 150 : 0;
	int const track = m_disc->get_track(lba);
	uint32_t const start = m_disc->get_track_start(track) + 150;
	m_cd_q[0] = control(track);
	m_cd_q[1] = bcd(track + 1);
	m_cd_q[2] = frame < start ? 0x00 : 0x01;
	msf(&m_cd_q[3], frame < start ? start - frame : frame - start);
	msf(&m_cd_q[7], frame);
}

// 8a/8b: the sectors descrambled and not yet sent, from the first one not
// sent (where descrambling or the latest transfer started, or after the
// last one sent) to the last descrambled; sectors before a transfer's
// start unit are passed over
uint16_t n5xx_state::waiting() const
{
	uint16_t const end = unit_r(0x88);
	if (!unit_valid(end) || !unit_valid(m_unit_next))
		return 0;
	return (end + 1 + 0xd0 - m_unit_next) % 0xd0;
}

// While the disc turns under a focused, tracking pickup, a sector passes
// every 1/676s (a DVD at 1x)
// Setting 12 bit 6 sends descrambled sectors to the NUON's coded data
// interface from the unit in 34/35, as many as 3a/3b says (ffff for no
// end): with 19 bit 0 set, all 2064 bytes (the ID, IEC and CPR_MAI, the data
// and the EDC), otherwise the 2048 bytes of data.  A byte goes every 240ns
// (19 bit 2) or 480ns while the NUON asks for them (DATREQ), with TOS on the
// first.  4a bit 5 marks the start of each sector, with its ID in 64-67 and
// its unit in 84/85; bit 4 the end of the last; bit 2 says the buffer has
// run dry.
TIMER_CALLBACK_MEMBER(n5xx_state::transfer_tick)
{
	if (!m_sent)
	{
		if (!waiting() || !unit_valid(m_unit_t))
		{
			m_dsp_irq[0] |= 0x04;
			update_dsp_irq();
			return;
		}

		uint8_t const *const header = &m_dram[0x7e000 + m_unit_t * 0x20];
		uint8_t const *const data = &m_dram[m_unit_t * 0x800];
		if (BIT(m_sic1_reg[0x19], 0))
		{
			std::copy_n(header, 12, &m_sending[0]);
			std::copy_n(data, 0x800, &m_sending[12]);
			std::copy_n(&header[0x10], 4, &m_sending[12 + 0x800]);
			m_sending_size = 12 + 0x800 + 4;
		}
		else
		{
			std::copy_n(data, 0x800, &m_sending[0]);
			m_sending_size = 0x800;
		}
		std::copy_n(header, 4, &m_sic1_reg[0x64]);
		unit_w(0x84, m_unit_t);
		m_dsp_irq[0] |= 0x20;
		update_dsp_irq();
	}

	if (!m_nuon->cdi_request())
		return;
	m_nuon->cdi_write(&m_sending[m_sent], 16, !m_sent);
	m_sent += 16;
	if (m_sent < m_sending_size)
		return;

	m_sent = 0;
	m_unit_t = m_unit_next = next_unit(m_unit_t);
	if (m_to_send != 0xffff && !--m_to_send)
	{
		m_dsp_irq[0] |= 0x10;
		m_transfer_timer->adjust(attotime::never);
		update_dsp_irq();
	}
}

// A sector header's IEC: two Reed-Solomon parity bytes over its ID, in
// GF(2^8) with x^8+x^4+x^3+x^2+1 and the generator (x+1)(x+a)
uint16_t n5xx_state::sector_iec(uint32_t id)
{
	auto const mul = [] (uint8_t a, uint8_t b)
	{
		uint8_t p = 0;
		for (; b; b >>= 1)
		{
			if (b & 1)
				p ^= a;
			a = (a << 1) ^ ((a & 0x80) ? 0x1d : 0);
		}
		return p;
	};
	uint8_t r0 = 0, r1 = 0; // the remainder's x^1 and x^0 terms
	for (int i = 3; i >= 0; i--)
	{
		uint8_t const f = BIT(id, 8 * i, 8) ^ r0;
		r0 = r1 ^ mul(f, 3); // 1 + a
		r1 = mul(f, 2);      // a
	}
	return r0 << 8 | r1;
}

// A sector's EDC: a CRC over its header and data, x^32+x^31+x^4+1
uint32_t n5xx_state::sector_edc(uint8_t const *header, uint8_t const *data)
{
	uint32_t crc = 0;
	auto const add = [&crc] (uint8_t byte)
	{
		for (int b = 7; b >= 0; b--)
		{
			bool const top = BIT(crc, 31) ^ BIT(byte, b);
			crc = (crc << 1) ^ (top ? 0x80000011 : 0);
		}
	};
	for (int i = 0; i < 12; i++)
		add(header[i]);
	for (int i = 0; i < 0x800; i++)
		add(data[i]);
	return crc;
}

TIMER_CALLBACK_MEMBER(n5xx_state::sector_tick)
{
	// a CD's frames come with its output clock
	bool const cd = m_disc->exists() && m_disc->is_cd();
	if (cd != !m_cd_audio_timer->expire().is_never())
		m_cd_audio_timer->adjust(cd ? attotime::from_hz(44100) : attotime::never, 0, attotime::from_hz(44100));
	if (cd)
		return;
	if (spindle_on() && focus_locked())
	{
		m_psn++;
		if (BIT(m_sic1_reg[0x12], 7))
			buffer_sector();
		m_dsp_irq[0] |= 0x80;
		update_dsp_irq();
	}
}

// What the servo measures.  The program trims the RF amplifier's offsets
// until these cross zero, so each falls as its trim rises.
uint16_t n5xx_state::sic1_servo_read(uint16_t address)
{
	switch (address)
	{
	case 0x1083: // measured after command 11 2000, trimmed with RF register 5
		return int16_t((0x80 - m_rf_reg[5]) * 0x40);
	case 0x1085: // after command 11 a000, trimmed with RF register 4
		return int16_t((0x80 - m_rf_reg[4]) * 0x40);
	case 0x10d7: // the program steps 1088 by how far this is from its target
		return m_sic1_ram[0x1088];
	}
	return m_sic1_ram[address];
}

void n5xx_state::sic1_servo_command(uint8_t command, uint16_t data)
{
	LOG("%s: SIC1 servo command %02x %04x\n", machine().describe_context(), command, data);
	m_sic1_command[command] = data;
	switch (command)
	{
	case 0x00:
		// 8000 stops the servos
		if (BIT(data, 15))
			m_sic1_command[0x02] = 0;
		break;

	case 0x01:
		if (BIT(data, 15))
			m_focus_sweep = machine().time();
		break;

	case 0x02:
		// focus on (FONcmd): bit 15 (LYRX) picks the layer, and moving
		// to the other one keeps the radius
		if (two_layers() && BIT(data, 15) != m_layer)
		{
			m_layer = BIT(data, 15);
			m_psn = ~m_psn & 0xffffff;
			LOGSEEK("%.3f: layer jump to layer %d, sector %x\n", machine().time().as_double(), m_layer, m_psn);
		}
		break;

	case 0x08:
		// the mode, in the top byte: after a reset the program waits until it
		// reads back in the bottom byte of 1000
		m_sic1_ram[0x1000] = data >> 8;
		break;

	case 0x05:
	{
		// a jump (the data sheet's JMPcmd): bit 15 set for inwards, bits
		// 13-14 the type, 10 for a sled move of 8 tracks a count, and the
		// count in bits 0-12 (Freefall's seek from 77596 to 30111, 8774
		// tracks in, is c44b: 1099 counts; Iron Soldier 3's from e18df to
		// 301dd, about 19100, is c95e: 2398).  Type 11 repeats one-track
		// jumps at the rate in bits 10-12, not emulated
		int const tracks = BIT(data, 0, 13) * (BIT(data, 13, 2) == 2 ? 8 : 1);
		track_jump(BIT(data, 15) ? -tracks : tracks);
		break;
	}

	case 0x1e:
		m_sic1_address = data;
		break;

	case 0x1f:
		m_sic1_ram[m_sic1_address++] = data;
		break;
	}
}

// The deck's switches and motors, as the MIC2 program drives them.  The
// tray motor is on P53 (open) and P54 (close); the tray's switches are on P10
// (fully closed) and P11 (fully open), low when made.  The sled's limit switch
// (LIMITSW) is on P13, low at the inner limit; it lets go a few steps out
// from where it closes.  P13 also reads low while the focus servo is locked:
// the program waits for that after turning it on with servo command 02.  The sled motor is driven by the S5L1454: servo
// command 04, with bit 14 set to move and bit 13 inwards.
uint8_t n5xx_state::host_port1_r()
{
	uint8_t data = 0xff;
	if (m_tray == 0)
		data &= ~0x01;
	if (m_tray == TRAY_TRAVEL)
		data &= ~0x02;
	if (m_sled_limit || focus_locked())
		data &= ~0x08;
	return data;
}

void n5xx_state::host_port5_w(uint8_t data)
{
	m_tray_motor = BIT(data, 3, 2);
}

void n5xx_state::host_portz_w(uint8_t data)
{
	// PZ2 resets the S5L1454 (RSTB)
	if (!BIT(data, 2))
	{
		std::fill_n(m_sic1_command, std::size(m_sic1_command), 0);
		std::fill_n(m_sic1_ram.get(), 0x10000, 0);
		dsp_reset();
	}
}

// P83-P85 shift 16 bits out, high bit first: a register number, then its
// value.  P84 is high for the whole write and P85 clocks each bit (P83) in on
// its rising edge.  Register 6 steps the sled: the program counts it up to
// move in and down to move out.
void n5xx_state::host_port8_w(uint8_t data)
{
	if (BIT(data, 4))
	{
		if (!BIT(m_host_port8, 4))
			m_rf_bits = 0;
		else if (BIT(data, 5) && !BIT(m_host_port8, 5))
		{
			m_rf_shift = (m_rf_shift << 1) | BIT(data, 3);
			m_rf_bits++;
		}
	}
	else if (BIT(m_host_port8, 4) && m_rf_bits == 16)
		rf_write(m_rf_shift >> 8, m_rf_shift & 0xff);
	m_host_port8 = data;
}

void n5xx_state::rf_write(uint8_t reg, uint8_t data)
{
	LOG("RF register %d = %02x\n", reg, data);
	if (reg == 6)
	{
		int8_t const step = data - m_rf_reg[6];
		sled_move(-step);
	}
	m_rf_reg[reg & 15] = data;
}

// The RF level (RFO, on AN3), 10 bits.  During a focus sweep the lens passes
// through focus on the disc, and the level rises while it does.  The MIC2
// program samples it about every 31us, and takes a peak more than 0x8f above
// the resting level for 10 to 100 samples, and never above 0x2bc, for a DVD;
// a longer or higher one is a CD.  With no disc it stays put.
uint16_t n5xx_state::rfo_r()
{
	if (!m_focus_sweep.is_never() && m_disc->exists())
	{
		attotime const since = machine().time() - m_focus_sweep;
		// a CD's peak is the broader and the higher
		if (m_disc->is_cd())
		{
			if (since >= attotime::from_usec(5000) && since < attotime::from_usec(8000))
				return 0x300;
		}
		else if (since >= attotime::from_usec(5000) && since < attotime::from_usec(6500))
			return 0x260;
	}
	return 0x100;
}

void n5xx_state::sled_move(int steps)
{
	m_sled = std::clamp(m_sled + steps, 0, int(SLED_TRAVEL));
	if (m_sled == 0)
		m_sled_limit = true;
	else if (m_sled >= 3)
		m_sled_limit = false;
}

// The spindle motor's FG output pulses P90 (INT5) and P94 (TB0IN1): timer B0
// captures the time between pulses, and the program speeds the spindle up or
// down (servo command 38) until that is in its window.  SENSE (PA1) is high
// while the spindle is too slow, and SLOCK (PA2) high once it is locked.  For
// now the spindle is at speed as soon as it is driven at all.
TIMER_CALLBACK_MEMBER(n5xx_state::spindle_fg)
{
	if (param)
	{
		m_maincpu->set_input_line(TLCS900_INT5, CLEAR_LINE);
		m_maincpu->tb0in1_w(0);
		m_fg_timer->adjust(fg_period() / 2, 0);
	}
	else
	{
		if (spindle_on())
		{
			m_maincpu->set_input_line(TLCS900_INT5, ASSERT_LINE);
			m_maincpu->tb0in1_w(1);
		}
		m_fg_timer->adjust(fg_period() / 2, 1);
	}
}

uint8_t n5xx_state::host_porta_r()
{
	uint8_t data = 0xff;
	if (spindle_on())
		data &= ~0x02;
	else
		data &= ~0x04;
	return data;
}

TIMER_CALLBACK_MEMBER(n5xx_state::deck_tick)
{
	if (m_tray_motor == 1 && m_tray < TRAY_TRAVEL)
		m_tray++;
	else if (m_tray_motor == 2 && m_tray > 0)
		m_tray--;

	uint16_t const sled = m_sic1_command[0x04];
	if (BIT(sled, 14))
		sled_move(BIT(sled, 13) ? -1 : 1);
}

// Sally, as far as the HAL and the MIC2 program show it (none of this is
// documented).  The NUON reaches it with single longs on the Other Bus, a
// register every 4 bytes with the data in bits 16-23:
//   0-4    the bytes of a message: sent from register 4 down, received in 0 up
//   5      bits 0-2: the length of a message to the host; bit 3: a message to
//          the front controller instead
//   6      the front controller's command byte
//   7      bit 0: the host's answer to this message will be 10 bytes, not 5
//   8      control: bit 4 resets the links, bits 0-3 clear status bits; status:
//          bit 0 an answer from the host has arrived, bits 1 and 2 a message
//          has gone (the HAL takes either), bit 3 the front controller has sent
//          a message (its command and length in 6 and 5)
//   9-13   bytes 5 to 9 of an answer
// A message goes when register 4 is written.  To the host, Sally pulses RRQ0
// and the TMP91C219 clocks the bytes in itself; the host raises SRQ0 when it
// has an answer, Sally pulses RRQ0 again, and the host clocks the answer out.
// TODO: messages to the front controller only go, and only the remote's keys
// come back; its program is not dumped
uint32_t n5xx_state::sally_r(offs_t offset, uint32_t mem_mask)
{
	unsigned const reg = BIT(offset, 0, 5);
	uint8_t data = 0;
	if (reg == 8)
		data = m_sally_status;
	else if (reg < std::size(m_sally_in))
		data = m_sally_in[reg];
	if (!machine().side_effects_disabled() && reg != 8)
		LOG("%s: Sally register %02x%s read %02x\n", machine().describe_context(), reg, BIT(offset, 21) ? " (A23)" : "", data);
	return u32(data) << 16;
}

void n5xx_state::sally_w(offs_t offset, uint32_t data, uint32_t mem_mask)
{
	unsigned const reg = BIT(offset, 0, 5);
	uint8_t const value = BIT(data, 16, 8);
	LOG("%s: Sally register %02x%s = %02x\n", machine().describe_context(), reg, BIT(offset, 21) ? " (A23)" : "", value);
	if (reg == 8)
	{
		if (BIT(value, 4))
		{
			m_sally_send = m_sally_sent = 0;
			m_sally_answer = m_sally_answered = 0;
			m_sally_status = 0;
			m_sally_panel_timer->adjust(attotime::never);
		}
		m_sally_status &= ~(value & 0x0f);
		panel_deliver();
	}
	else if (reg < std::size(m_sally_out))
	{
		m_sally_out[reg] = value;
		if (reg == 4)
			sally_send();
	}
}

void n5xx_state::sally_send()
{
	if (BIT(m_sally_out[5], 3))
	{
		m_sally_panel_timer->adjust(attotime::from_usec(100));
	}
	else
	{
		m_sally_send = std::min<uint8_t>(BIT(m_sally_out[5], 0, 3), 5);
		m_sally_sent = 0;
		m_sally_answer = BIT(m_sally_out[7], 0) ? 10 : 5;
		m_maincpu->pulse_input_line(TLCS900_INT1, attotime::from_usec(1)); // RRQ0
	}
}

void n5xx_state::machine_reset()
{
	// its mode register at power on: all outputs on, 48kHz
	m_pll_mode = 0x73f0;
	pll_set_rate();
}

// The PLL1700 takes 16-bit words MSB first on MC's rising edge and latches
// one on ML's.  The mode register (top six bits 011100) picks the sample
// rate: bits 1-0 48, 44.1 or 32kHz, bits 3-2 standard or double.  The
// HAL sets 48kHz at start-up, and the BIOS 32kHz for a game.
void n5xx_state::pll_mc_w(int state)
{
	if (state && !m_pll_mc)
		m_pll_shift = (m_pll_shift << 1) | m_pll_md;
	m_pll_mc = state;
}

void n5xx_state::pll_ml_w(int state)
{
	if (state && !m_pll_ml && (m_pll_shift & 0xfc00) == 0x7000)
	{
		m_pll_mode = m_pll_shift;
		pll_set_rate();
	}
	m_pll_ml = state;
}

// the NUON's audio clock is the 256fs output, SCKO2
void n5xx_state::pll_set_rate()
{
	static constexpr uint32_t RATE[4] = { 48000, 44100, 32000, 0 };
	uint32_t rate = RATE[BIT(m_pll_mode, 0, 2)];
	if (BIT(m_pll_mode, 2, 2) == 1)
		rate *= 2;
	else if (BIT(m_pll_mode, 2, 2))
		rate = 0;
	m_nuon->set_audio_clock(BIT(m_pll_mode, 5) ? rate * 256 : 0);
}

TIMER_CALLBACK_MEMBER(n5xx_state::sally_panel_done)
{
	m_sally_status |= 0x04;
}

// A message from the front controller: its command in register 6 and a
// byte in register 5, with status bit 3 set until the HAL clears it.  The
// HAL's remote driver queues commands 0-2 with their byte as remote codes
// and turns a code into the player's key number with a table (80777C7C in
// HAL 1.3.52); commands 3 and 4 it keeps, for what is not known.  Each key
// held goes as command 0, again and again; the HAL makes up the release
// when they stop coming.
void n5xx_state::panel_deliver()
{
	if (!m_panel_count || BIT(m_sally_status, 3))
		return;
	m_sally_in[6] = 0x00;
	m_sally_in[5] = m_panel_queue[0];
	std::copy(&m_panel_queue[1], &m_panel_queue[m_panel_count], &m_panel_queue[0]);
	m_panel_count--;
	m_sally_status |= 0x08;
}

TIMER_CALLBACK_MEMBER(n5xx_state::remote_poll)
{
	// the lowest numbered key held
	int key = -1;
	for (int port = 0; port < 2 && key < 0; port++)
	{
		uint32_t const held = m_remote[port]->read();
		if (held)
			key = port * 32 + std::countr_zero(held);
	}
	if (key < 0)
	{
		m_remote_key = -1;
		return;
	}
	if (key == m_remote_key && --m_remote_repeat)
		return;
	m_remote_repeat = key == m_remote_key ? REMOTE_REPEAT : REMOTE_DELAY;
	m_remote_key = key;
	if (m_panel_count < std::size(m_panel_queue))
		m_panel_queue[m_panel_count++] = key;
	panel_deliver();
}

// the host's SRQ0: it has an answer to send
void n5xx_state::sally_host_port7_w(uint8_t data)
{
	if (BIT(data, 1) && !BIT(m_host_port7, 1))
	{
		m_sally_answered = 0;
		m_maincpu->pulse_input_line(TLCS900_INT1, attotime::from_usec(1)); // RRQ0
	}
	m_host_port7 = data;
}

// the host clocks a byte of a message in
uint8_t n5xx_state::sally_host_r()
{
	if (m_sally_sent >= m_sally_send)
		return 0xff;
	uint8_t const data = m_sally_out[4 - m_sally_sent];
	if (++m_sally_sent == m_sally_send)
		m_sally_status |= 0x02;
	return data;
}

// the host clocks a byte of an answer out
void n5xx_state::sally_host_w(uint8_t data)
{
	if (m_sally_answered >= m_sally_answer)
		return;
	unsigned const n = m_sally_answered;
	m_sally_in[(n < 5) ? n : (n + 4)] = data;
	if (++m_sally_answered == m_sally_answer)
	{
		LOG("Sally: answer %02x %02x %02x %02x %02x\n", m_sally_in[0], m_sally_in[1], m_sally_in[2], m_sally_in[3], m_sally_in[4]);
		m_sally_status |= 0x01;
	}
}

void n5xx_state::main_map(address_map &map)
{
	map(0x400000, 0x7fffff).rw(FUNC(n5xx_state::sic1_r), FUNC(n5xx_state::sic1_w)); // CS3, A0 picks index or data
	map(0xf80000, 0xfbffff).mirror(0x040000).rom().region("maincpu", 0); // CS2, the flash twice
}

void n5xx_state::nuon_main_map(address_map &map)
{
	map(0x40000000, 0x407fffff).ram(); // NIC12 SDRAM
}

void n5xx_state::nuon_other_map(address_map &map)
{
	map(0x80000000, 0x807fffff).ram(); // NIC2 SDRAM
	map(0x90000000, 0x90ffffff).rw(FUNC(n5xx_state::sally_r), FUNC(n5xx_state::sally_w)); // NIC7, chip select 0
	map(0xf0000000, 0xf01fffff).mirror(0x00e00000).rom().region("nuon", 0); // NIC11 flash on the ROM bus, A0-A20 latched
}


// The remote's keys, each at the bit of the code the front controller
// sends for it.  The codes are the HAL's: its table turns them into the
// player's key numbers, which the BIOS's own tables name.  The codes the
// table has no key number for, and those whose keys are not known, are
// left out.
static INPUT_PORTS_START( n501 )
	PORT_START("REMOTE0")
	PORT_BIT( 0x00000001, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 0") PORT_CODE(KEYCODE_0_PAD)
	PORT_BIT( 0x00000002, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 1") PORT_CODE(KEYCODE_1_PAD)
	PORT_BIT( 0x00000004, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 2") PORT_CODE(KEYCODE_2_PAD)
	PORT_BIT( 0x00000008, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 3") PORT_CODE(KEYCODE_3_PAD)
	PORT_BIT( 0x00000010, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 4") PORT_CODE(KEYCODE_4_PAD)
	PORT_BIT( 0x00000020, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 5") PORT_CODE(KEYCODE_5_PAD)
	PORT_BIT( 0x00000040, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 6") PORT_CODE(KEYCODE_6_PAD)
	PORT_BIT( 0x00000080, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 7") PORT_CODE(KEYCODE_7_PAD)
	PORT_BIT( 0x00000100, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 8") PORT_CODE(KEYCODE_8_PAD)
	PORT_BIT( 0x00000200, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote 9") PORT_CODE(KEYCODE_9_PAD)
	PORT_BIT( 0x00000400, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Power")
	PORT_BIT( 0x00001000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Open/Close")
	PORT_BIT( 0x00004000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Stop")
	PORT_BIT( 0x00008000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Play")
	PORT_BIT( 0x00020000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Skip Back")
	PORT_BIT( 0x00040000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Skip Forward")
	PORT_BIT( 0x00080000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Fast Forward")
	PORT_BIT( 0x00100000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Fast Reverse")
	PORT_BIT( 0x00400000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Up")
	PORT_BIT( 0x00800000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Down")
	PORT_BIT( 0x01000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Left")
	PORT_BIT( 0x02000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Right")
	PORT_BIT( 0x04000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Enter") PORT_CODE(KEYCODE_ENTER_PAD)
	PORT_BIT( 0x08000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Clear")
	PORT_BIT( 0x10000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Return")
	PORT_BIT( 0x20000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Setup")
	PORT_BIT( 0x40000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Title Menu")
	PORT_BIT( 0x80000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Disc Menu")

	PORT_START("REMOTE1")
	PORT_BIT( 0x00000001, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Angle")
	PORT_BIT( 0x00000002, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Subtitle")
	PORT_BIT( 0x00000004, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Audio")
	PORT_BIT( 0x00000200, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Zoom")
	PORT_BIT( 0x00010000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote Display")
	PORT_BIT( 0x00020000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Remote NUON")
	PORT_BIT( 0x80000000, IP_ACTIVE_HIGH, IPT_OTHER ) PORT_NAME("Screen Fit") // on the front panel
INPUT_PORTS_END


void n5xx_state::n501(machine_config &config)
{
	// basic machine hardware
	TMP91C219(config, m_maincpu, 20_MHz_XTAL);
	m_maincpu->set_am8_16(1); // 8-bit bus to the MIC2 flash
	m_maincpu->set_addrmap(AS_PROGRAM, &n5xx_state::main_map);
	m_maincpu->tx_byte().set(FUNC(n5xx_state::sally_host_w)); // TXD0 to Sally
	m_maincpu->rx_clocked().set(FUNC(n5xx_state::sally_host_r)); // RXD0 from Sally
	m_maincpu->port7_write().set(FUNC(n5xx_state::sally_host_port7_w)); // P71 is SRQ0, Sally's RRQ0 is INT1 on P70
	m_maincpu->port1_read().set(FUNC(n5xx_state::host_port1_r));
	m_maincpu->port5_write().set(FUNC(n5xx_state::host_port5_w));
	m_maincpu->portz_write().set(FUNC(n5xx_state::host_portz_w));
	m_maincpu->port8_write().set(FUNC(n5xx_state::host_port8_w));
	m_maincpu->an_read<3>().set(FUNC(n5xx_state::rfo_r));
	m_maincpu->porta_read().set(FUNC(n5xx_state::host_porta_r));

	// video hardware
	screen_device &screen(SCREEN(config, "screen")); // TODO: timing should come from the NUON's video output unit
	screen.set_raw(108_MHz_XTAL / 8, 858, 0, 720, 525, 0, 480); // CCIR 601 NTSC, one frame of two interlaced fields
	screen.set_screen_update(FUNC(n5xx_state::screen_update));

	NUON_ARIES2(config, m_nuon, 108_MHz_XTAL); // ARIES 2.1, internally divided by 2
	// the MPEs share buses and talk over the Communication Bus within a few
	// ticks of each other, so they run in step
	config.set_perfect_quantum("nuon:mpe0");
	m_nuon->set_addrmap(nuon_aries2_device::AS_MAIN_BUS, &n5xx_state::nuon_main_map);
	m_nuon->set_addrmap(nuon_aries2_device::AS_OTHER_BUS, &n5xx_state::nuon_other_map);
	m_nuon->set_ctrl_exchange(FUNC(n5xx_state::ctrl_exchange));
	m_nuon->set_ctrl_reset(FUNC(n5xx_state::ctrl_reset));
	NUON_CONTROL_PORT(config, m_ctrl[0], nuon_control_port_devices, "gamepad");
	NUON_CONTROL_PORT(config, m_ctrl[1], nuon_control_port_devices, nullptr);

	UPD78053(config, "upd", 5_MHz_XTAL); // actually uPD78F0233

	I2C_24C02(config, m_eeprom); // on the NUON's serial peripheral bus
	m_nuon->spb_scl().set(m_eeprom, FUNC(i2c_24c02_device::write_scl));
	m_nuon->spb_sda().set(m_eeprom, FUNC(i2c_24c02_device::write_sda));
	m_nuon->spb_sda_in().set(m_eeprom, FUNC(i2c_24c02_device::read_sda));

	// MM1540A

	// SAA7128H

	// S5L1462A01-Q0

	// S5L1454A01-Q0
	DVDROM(config, m_disc).set_interface("nuon_disc");

	// sound hardware
	SPEAKER(config, "speaker", 2).front();

	// AK4382A, fed over I2S by the NUON's audio interface
	m_nuon->add_route(0, "speaker", 1.0, 0);
	m_nuon->add_route(1, "speaker", 1.0, 1);

	// PLL1700E, in software mode
	m_nuon->gpio_out<12>().set(FUNC(n5xx_state::pll_md_w));
	m_nuon->gpio_out<13>().set(FUNC(n5xx_state::pll_mc_w));
	m_nuon->gpio_out<14>().set(FUNC(n5xx_state::pll_ml_w));

	SOFTWARE_LIST(config, "dvd_list").set_original("nuon");

	// the player has drawn its start-up screen by then
	QUICKLOAD(config, "quickload", "cof", attotime::from_seconds(5)).set_load_callback(FUNC(n5xx_state::quickload_cb));
}


ROM_START( n501 )
	ROM_REGION( 0x40000, "maincpu", 0 )
	ROM_LOAD( "dvd-n501_xaa_ver1.2.mic2", 0x00000, 0x40000, CRC(7308046b) SHA1(c33a77aa12908a9506495a67488349f536eee0b9) )

	ROM_REGION32_BE( 0x200000, "nuon", 0 )
	ROM_LOAD( "dvd-n501_xaa_ver1.2.nic11", 0x000000, 0x200000, CRC(0285411e) SHA1(cd8c1c210c3c15a2d88e508792c5fa58257aee43) )

	ROM_REGION( 0x6000, "upd", ROMREGION_ERASE00 )
	ROM_LOAD( "upd78f0233.flash", 0x0000, 0x6000, NO_DUMP ) // undumped internal flash ROM

	ROM_REGION( 0x100, "ks24c021", 0 ) // serial EEPROM
	ROM_LOAD( "dvd-n501_xaa_ver1.2.nic5",  0x000, 0x100, CRC(1afb3e8f) SHA1(7284b1fb1394842edb97fe2decaf0e71a0643b35) )
ROM_END

// the firmware the official update disc writes (BIOS and HAL 1.3.52.00)
ROM_START( n501u )
	ROM_REGION( 0x40000, "maincpu", 0 )
	ROM_LOAD( "dvd-n501_xaa_ver1.2.mic2", 0x00000, 0x40000, CRC(7308046b) SHA1(c33a77aa12908a9506495a67488349f536eee0b9) )

	ROM_REGION32_BE( 0x200000, "nuon", 0 )
	ROM_LOAD( "dvd-n501_xaa_update.nic11", 0x000000, 0x200000, CRC(bc425c42) SHA1(4bd84d678230a1909bab2aab5cef765bac2b68bb) )

	ROM_REGION( 0x6000, "upd", ROMREGION_ERASE00 )
	ROM_LOAD( "upd78f0233.flash", 0x0000, 0x6000, NO_DUMP ) // undumped internal flash ROM

	ROM_REGION( 0x100, "ks24c021", 0 ) // serial EEPROM
	ROM_LOAD( "dvd-n501_xaa_ver1.2.nic5",  0x000, 0x100, CRC(1afb3e8f) SHA1(7284b1fb1394842edb97fe2decaf0e71a0643b35) )
ROM_END

} // anonymous namespace


SYST( 2001, n501, 0, 0, n501, n501, n5xx_state, empty_init, "Samsung", "Samsung NUON Enhanced DVD Player / DVD-N501", MACHINE_IMPERFECT_SOUND | MACHINE_NOT_WORKING )
SYST( 2001, n501u, n501, 0, n501, n501, n5xx_state, empty_init, "Samsung", "Samsung NUON Enhanced DVD Player / DVD-N501 (BIOS 1.3.52)", MACHINE_IMPERFECT_SOUND | MACHINE_NOT_WORKING )
