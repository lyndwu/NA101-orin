/*
* NU4K_CAM_mode_tbls.h - NU4K_CAM sensor mode tables
*/

#ifndef __NU4K_CAM_I2C_TABLES__
#define __NU4K_CAM_I2C_TABLES__

#include <media/camera_common.h>

/*
 * define register table operation macro
 */
#define NU4K_CAM_TABLE_END	(0xff00)
#define NU4K_CAM_TABLE_WAIT_MS	(0xff01)

#define NU4K_CAM_FUSE_ID_SIZE		8
#define NU4K_CAM_FUSE_ID_STR_SIZE		(NU4K_CAM_FUSE_ID_SIZE * 2)

#define DEFAULT_DESERIAL_ADDR 0x52
#define DEFAULT_SERIAL_ADDR 0x80

#define MAX96712_LINK_A 0x001A
#define MAX96712_LINK_B 0x000A
#define MAX96712_LINK_C 0x000B
#define MAX96712_LINK_D 0x000C
#define MAX96712_MIPI_CSI_OUT 0x040b

/* NU4K camera I2C commands */
#define I2C_SEND_DATA_LEN           512

#define CMD_CONTROL_VID             0x09
#define I2C_CMD_COMMAND_ACK         0x0a
#define I2C_ACK_VALUE               0xaa

#define I2C_REGISTER_ADDR           0x400
#define I2C_REGISTER_STAT           0x01

#define I2C_NU4K_SET_EXPTIME        66
#define I2C_NU4K_SET_GAIN           67
#define I2C_NU4K_START_STREAM       68
#define I2C_NU4K_STOP_STREAM        69
#define I2C_NU4K_SET_ISP_EXPTIME    70
#define I2C_NU4K_SET_ISP_GAIN       71
#define I2C_NU4K_DIS_INTER_TRIGGER  79
#define I2C_NU4K_NU4K_DEV_RST       99
#define I2C_NU4K_HW_MIPI_PAUSE      100
#define I2C_NU4K_HW_MIPI_RESUME     101
#define I2C_SLAVE_CMD_READ_SOC_REGS	0x16


#define VCMD_PAUSE                  0x10
#define VCMD_RESUME                 0x20

#define NU4K_CAM_FS_IOCTL_CHANGE_MODE	(0x5A5A0000)
#define NU4K_CAM_FS_IOCTL_SET_STRM_CFG	(0x5A5A0001)
#define NU4K_CAM_FS_IOCTL_SET_STRM_STAT	(0x5A5A0002)
#define NU4K_CAM_FS_IOCTL_HW_REG_DUMP	(0x5A5A0003)

//#define TRIGGER_MODE_EXTERNAL
typedef enum {
	NU4K_CAM_MODE_NORMAL = 0,
	NU4K_CAM_MODE_DYN_CALIB = 1,
	NU4K_CAM_MODE_NO_DEPTH = 2,
	NU4K_CAM_MODE_MAX
}NU4K_CAM_MODE_T;

#define STREAM_CFG_D2C_OFF	(0x1) //1 - D2C ON, 0 - D2C OFF
#define STREAM_CFG_BIN_EN	(0x2) //1 - binnning, 0 - full

#define START_MODE_DYN_CALIB	0xAEDCAEDC
#define START_MODE_NO_DEPTH	0xAEEDAEED

#pragma pack(push, 1)
typedef struct {
	unsigned int crc_info;
	int cmd;
	int entry_info;
	int dgain;
	int dev;
}i2c_command_infor_t;

typedef struct {
	unsigned char addr[2];
	unsigned char head[2];
	unsigned char command;
	unsigned short data_len;
	i2c_command_infor_t cmd_info;
} i2c_packet_t;

typedef struct {
	uint16_t ack_data;
	uint8_t status_ack;
} i2c_ack_t;

typedef struct {
	uint8_t  addr[2];
	uint8_t  head[2];
	uint8_t  command;
	uint16_t data_len;
	uint32_t crc_info;
	uint32_t reg_num;
	uint32_t reg_addr[16];
} hw_regs_req_t;

typedef struct {
	uint32_t reg_vals[16];
	uint32_t crc32;
} hw_regs_resp_t;

#pragma pack(pop)


static const u16 link_regs[] = {
	MAX96712_LINK_A,
	MAX96712_LINK_B,
	MAX96712_LINK_C,
	MAX96712_LINK_D
};

typedef struct {
    u8 dev_addr;
	u16 reg;
	u8 val;
}serdes_reg;


serdes_reg max96712_init_regs[] = {

	{DEFAULT_DESERIAL_ADDR, 0x040b, 0x00}, //disable cis_output
	{DEFAULT_DESERIAL_ADDR, 0x0010, 0x22}, //GMSL linkA,B 6GB
	{DEFAULT_DESERIAL_ADDR, 0x0011, 0x22}, //GMSL linkC,D 6GB
	// recommended by data sheet 
	{DEFAULT_DESERIAL_ADDR, 0x148C, 0x20},
	{DEFAULT_DESERIAL_ADDR, 0x1498, 0xC0},

	{DEFAULT_DESERIAL_ADDR, 0x0006, 0xFF}, // GMSL2, enable links A/B/C/D
        {DEFAULT_DESERIAL_ADDR, 0x0018, 0x0F}, // oneshot reset all links
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	/*
	 * Each nu4k link carries two streams: serializer pipe Z = stream 0
	 * (main eye; the eye that answers START_STREAM), pipe X = stream 2
	 * (IR/depth eye). See max9295a 0x0053 / 0x005B.
	 *
	 * 0xF0..0xF3 nibble layout: bits[1:0] pipeN stream id, bits[3:2]
	 * pipeN link (0=A..3=D). The low nibble selects the stream for the
	 * first pipe of the link, the high nibble for the second one.
	 *
	 * Measured on the M1 module: only stream 0 carries a full-width
	 * 1280x721 frame. With pipe0 fed from stream 2 the VI receives
	 * truncated lines and flags every buffer V4L2_BUF_FLAG_ERROR with
	 * err_data 512 (PIXEL_SHORT_LINE). Keep 0x00F0 = 0x20:
	 * pipe0 <- stream 0 (main, -> video0), pipe1 <- stream 2 (video1).
	 *
	 * pipe0/1 link A -> CSI controller 1 VC0/VC1 (video0/video1)
	 * pipe2/3 link B -> CSI controller 1 VC2/VC3 (video2/video3)
	 * pipe4/5 link C -> CSI controller 2 VC0/VC1 (video4/video5)
	 * pipe6/7 link D -> CSI controller 2 VC2/VC3 (video6/video7)
	 */
	{DEFAULT_DESERIAL_ADDR, 0x00F0, 0x20}, /* A: pipe0<-s0, pipe1<-s2 */
	{DEFAULT_DESERIAL_ADDR, 0x00F1, 0x64}, /* B: pipe2<-s0, pipe3<-s2 */
	{DEFAULT_DESERIAL_ADDR, 0x00F2, 0xA8}, /* C: pipe4<-s0, pipe5<-s2 */
	{DEFAULT_DESERIAL_ADDR, 0x00F3, 0xEC}, /* D: pipe6<-s0, pipe7<-s2 */
	{DEFAULT_DESERIAL_ADDR, 0x00F4, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0903, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0904, 0x91},
	{DEFAULT_DESERIAL_ADDR, 0x0943, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0944, 0x91},
	{DEFAULT_DESERIAL_ADDR, 0x0983, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0984, 0x91},
	{DEFAULT_DESERIAL_ADDR, 0x09C3, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x09C4, 0x91},
	{DEFAULT_DESERIAL_ADDR, 0x0A03, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0A04, 0x91},
	{DEFAULT_DESERIAL_ADDR, 0x0A43, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0A44, 0x91},
	/* Same heartbeat disable cam_gmsl uses on the stereo pipes. */
	{DEFAULT_DESERIAL_ADDR, 0x0106, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x0118, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x012A, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x013C, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x014E, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x0166, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x0178, 0x0A},
	{DEFAULT_DESERIAL_ADDR, 0x018A, 0x0A},

	/* pipe 0, link A stream 0, VC0, controller 1 */
	{DEFAULT_DESERIAL_ADDR, 0x090B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x092D, 0x15},
	{DEFAULT_DESERIAL_ADDR, 0x090D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x090E, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x090F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0910, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0911, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0912, 0x01},
	/* pipe 1, link A stream 2, VC1, controller 1 */
	{DEFAULT_DESERIAL_ADDR, 0x094B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x096D, 0x15},
	{DEFAULT_DESERIAL_ADDR, 0x094D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x094E, 0x62}, /* VC1 | RGB565 */
	{DEFAULT_DESERIAL_ADDR, 0x094F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0950, 0x40},
	{DEFAULT_DESERIAL_ADDR, 0x0951, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0952, 0x41},
	/* pipe 2, link B stream 0, VC2, controller 1 */
	{DEFAULT_DESERIAL_ADDR, 0x098B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x09AD, 0x15},
	{DEFAULT_DESERIAL_ADDR, 0x098D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x098E, 0xA2},
	{DEFAULT_DESERIAL_ADDR, 0x098F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0990, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0991, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0992, 0x81},
	/* pipe 3, link B stream 2, VC3, controller 1 */
	{DEFAULT_DESERIAL_ADDR, 0x09CB, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x09ED, 0x15},
	{DEFAULT_DESERIAL_ADDR, 0x09CD, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x09CE, 0xE2},
	{DEFAULT_DESERIAL_ADDR, 0x09CF, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x09D0, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x09D1, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x09D2, 0xC1},
	/* pipe 4, link C stream 0, VC0, controller 2 */
	{DEFAULT_DESERIAL_ADDR, 0x0A0B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x0A2D, 0x2A},
	{DEFAULT_DESERIAL_ADDR, 0x0A0D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x0A0E, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x0A0F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0A10, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0A11, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0A12, 0x01},
	/* pipe 5, link C stream 2, VC1, controller 2 */
	{DEFAULT_DESERIAL_ADDR, 0x0A4B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x0A6D, 0x2A},
	{DEFAULT_DESERIAL_ADDR, 0x0A4D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x0A4E, 0x62},
	{DEFAULT_DESERIAL_ADDR, 0x0A4F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0A50, 0x40},
	{DEFAULT_DESERIAL_ADDR, 0x0A51, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0A52, 0x41},
	/* pipe 6, link D stream 0, VC2, controller 2 */
	{DEFAULT_DESERIAL_ADDR, 0x0A8B, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x0AAD, 0x2A},
	{DEFAULT_DESERIAL_ADDR, 0x0A8D, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x0A8E, 0xA2},
	{DEFAULT_DESERIAL_ADDR, 0x0A8F, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0A90, 0x80},
	{DEFAULT_DESERIAL_ADDR, 0x0A91, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0A92, 0x81},
	/* pipe 7, link D stream 2, VC3, controller 2 */
	{DEFAULT_DESERIAL_ADDR, 0x0ACB, 0x07},
	{DEFAULT_DESERIAL_ADDR, 0x0AED, 0x2A},
	{DEFAULT_DESERIAL_ADDR, 0x0ACD, 0x22},
	{DEFAULT_DESERIAL_ADDR, 0x0ACE, 0xE2},
	{DEFAULT_DESERIAL_ADDR, 0x0ACF, 0x00},
	{DEFAULT_DESERIAL_ADDR, 0x0AD0, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x0AD1, 0x01},
	{DEFAULT_DESERIAL_ADDR, 0x0AD2, 0xC1},
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},

	/* bit7 FORCE_CSI_OUT: keep MIPI clocks running so VI sees FS even
	 * when only one eye is streaming. 0x04 alone leaves 0x08D0/0x08D2
	 * stuck at 0 and tegra-capture-vi times out.
	 */
	{DEFAULT_DESERIAL_ADDR, 0x08A0, 0x84}, // phy 2x4 + force CSI clocks
	{DEFAULT_DESERIAL_ADDR, 0x08A3, 0xE4},
	{DEFAULT_DESERIAL_ADDR, 0x08A4, 0xE4},

	{DEFAULT_DESERIAL_ADDR, 0x090A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x094A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x098A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x09CA, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x0A0A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x0A4A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x0A8A, 0xC0},
	{DEFAULT_DESERIAL_ADDR, 0x0ACA, 0xC0},

	// enable some interrupt regs for debugging
	{DEFAULT_DESERIAL_ADDR, 0x002D, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0025, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0027, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0029, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x002B, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x002F, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0030, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0035, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0036, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0039, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x003A, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0044, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0046, 0xFF},
	{DEFAULT_DESERIAL_ADDR, 0x0049, 0x3F},
	{DEFAULT_DESERIAL_ADDR, 0x0046, 0xE4},

	// Turn on MIPI PHYs
	{DEFAULT_DESERIAL_ADDR, 0x08A2, 0xF4}, // PHY0-3 out of standby; 0x34 left PHY2/PHY3 off so link C/D had no CSI clock

	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	//{DEFAULT_DESERIAL_ADDR, 0x040b, 0x02},
	{DEFAULT_DESERIAL_ADDR, 0x08a0, 0x84}, // phy 2x4 + force all mipi clocks running

   	{DEFAULT_DESERIAL_ADDR, 0x0300, 0x83}, //Resistor 1M, GPIO_TX_EN = 1 and GPIO_OUT_DIS = 1, use MFP0 for GMSLA trigger
   	{DEFAULT_DESERIAL_ADDR, 0x0301, 0x26}, //push pull, GPIO_TX_ID = 0x6 keep align to max9295D
   	{DEFAULT_DESERIAL_ADDR, 0x0302, 0x06}, //GPIO_RX_ID keep align to 0x301
	{DEFAULT_DESERIAL_ADDR, 0x033C, 0x83}, // link B GPIO0, same trigger id
	{DEFAULT_DESERIAL_ADDR, 0x033D, 0x26},
	{DEFAULT_DESERIAL_ADDR, 0x033E, 0x06},
	{DEFAULT_DESERIAL_ADDR, 0x0373, 0x83}, // link C GPIO0
	{DEFAULT_DESERIAL_ADDR, 0x0374, 0x26},
	{DEFAULT_DESERIAL_ADDR, 0x0375, 0x06},
	{DEFAULT_DESERIAL_ADDR, 0x03A9, 0x83}, // link D GPIO0
	{DEFAULT_DESERIAL_ADDR, 0x03AA, 0x26},
	{DEFAULT_DESERIAL_ADDR, 0x03AB, 0x06},


   	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x0415, 0x30}, //1600M per lane    2E 1400 M
	{DEFAULT_DESERIAL_ADDR, 0x0418, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041B, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041E, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x08C9, 0x03},	//for multi VCs, maybe SOFs should be aligned,so reset MIPI controller here to achieve synchronization 
	{0xf1, NU4K_CAM_TABLE_WAIT_MS,  0x1A},
	{DEFAULT_DESERIAL_ADDR, 0x08C9, 0x00},
	
	{DEFAULT_DESERIAL_ADDR, 0x040b, 0x02},
	{0x00, NU4K_CAM_TABLE_END, 0x00},
};


serdes_reg max96712_post_stream_init[] = {
   	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF4},

	{DEFAULT_DESERIAL_ADDR, 0x0415, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x0418, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041B, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041E, 0x30},

	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF5},

	{DEFAULT_DESERIAL_ADDR, 0x08C9, 0x03},	//for multi VCs, maybe SOFs should be aligned,so reset MIPI controller here to achieve synchronization 
	{0xf1, NU4K_CAM_TABLE_WAIT_MS,  0x1A},
	{DEFAULT_DESERIAL_ADDR, 0x08C9, 0x00},
	
	{0x00, NU4K_CAM_TABLE_END, 0x00},
};

serdes_reg max96712_mipi_clock_speed_regs[] = {
   	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF4},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF4},

	{DEFAULT_DESERIAL_ADDR, 0x0415, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x0418, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041B, 0x30},
	{DEFAULT_DESERIAL_ADDR, 0x041E, 0x30},

	{DEFAULT_DESERIAL_ADDR, 0x1C00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1D00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1E00, 0xF5},
	{DEFAULT_DESERIAL_ADDR, 0x1F00, 0xF5},

        //{DEFAULT_DESERIAL_ADDR, 0x0018, 0x0F},
	//{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	{0x00, NU4K_CAM_TABLE_END, 0x00},
};

serdes_reg max9295a_init_regs[] = {
#if 0
	{DEFAULT_SERIAL_ADDR, 0x0330, 0x00},
	{DEFAULT_SERIAL_ADDR, 0x0332, 0xee},
	{DEFAULT_SERIAL_ADDR, 0x0333, 0xe4},
	{DEFAULT_SERIAL_ADDR, 0x0331, 0x33},
	{DEFAULT_SERIAL_ADDR, 0x0311, 0xf0},
	{DEFAULT_SERIAL_ADDR, 0x0308, 0x7f},
	{DEFAULT_SERIAL_ADDR, 0x0314, 0xe2},
	{DEFAULT_SERIAL_ADDR, 0x0316, 0x5e},
	{DEFAULT_SERIAL_ADDR, 0x0318, 0x62},
	{DEFAULT_SERIAL_ADDR, 0x031a, 0x62},
	{DEFAULT_SERIAL_ADDR, 0x03f0, 0x51},
	{DEFAULT_SERIAL_ADDR, 0x0003, 0x03},
	{DEFAULT_SERIAL_ADDR, 0x0006, 0xb1},

	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	{DEFAULT_SERIAL_ADDR, 0x0570, 0x0C},
	{DEFAULT_SERIAL_ADDR, 0x0003, 0x03},
	{DEFAULT_SERIAL_ADDR, 0x03f0, 0x59},
	{DEFAULT_SERIAL_ADDR, 0x0006, 0xb0},
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	{DEFAULT_SERIAL_ADDR, 0x02d6, 0x00},
	{DEFAULT_SERIAL_ADDR, 0x02d7, 0x60},
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 0x64},
	{DEFAULT_SERIAL_ADDR, 0x02be, 0x18},
	{DEFAULT_SERIAL_ADDR, 0x02bf, 0xa0},
	{DEFAULT_SERIAL_ADDR, 0x0002, 0xf3},
#else
	{DEFAULT_SERIAL_ADDR, 0x0010, 0xf1},     //enable device all
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 120},
        {DEFAULT_SERIAL_ADDR, 0x0002, 0x03},       //disable output
        {DEFAULT_SERIAL_ADDR, 0x0005, 0xC0},       //Enable ERROR and Lock output
        {DEFAULT_SERIAL_ADDR, 0x02BE, 0x99},       //disable MFP0 GPIO output

	//enable LDO if VDD=1.2V
        {DEFAULT_SERIAL_ADDR, 0x0010, 0x05},       //first set bit2 REG_ENABLE = 1 to enable LDO regulator
        {DEFAULT_SERIAL_ADDR, 0x0012, 0x14},       //then set bit4 REG_MNL = 1 to enable LDO manual control 



        {DEFAULT_SERIAL_ADDR, 0x0330, 0x06},      //two port both enable,and Make sure that the SER is in 2x4 mode
	{0xf1, NU4K_CAM_TABLE_WAIT_MS, 10},
        {DEFAULT_SERIAL_ADDR, 0x0331, 0x55},      //both PORTA and PORTB work with 2lanes,  and deskew enabled
        {DEFAULT_SERIAL_ADDR, 0x0314, 0x62},      //bit7 not enable   RGB565   for PIPE X
        {DEFAULT_SERIAL_ADDR, 0x0318, 0x62},      //RGB565   for PIPE Z

        {DEFAULT_SERIAL_ADDR, 0x0309, 0x01},      //VC filter for Video PIPE X VC0
        {DEFAULT_SERIAL_ADDR, 0x030D, 0x01},      //VC filter for Video PIPE Z VC0

        {DEFAULT_SERIAL_ADDR, 0x0308, 0x7C},       //enable PIPE X ->portA， PIPE Z->portB
        {DEFAULT_SERIAL_ADDR, 0x0311, 0xC3},       //Enable pipe X/Y for portA and Z/U for portB and stream all
        {DEFAULT_SERIAL_ADDR, 0x0332, 0x4E},       //PHY0 and PHY1 belongs PORTA, so  phy0,phy1 lane mapping should be 0xE4??
        {DEFAULT_SERIAL_ADDR, 0x0333, 0xE4},       //PHY0 and PHY1 belongs PORTA, so  phy0,phy1 lane mapping should be 0xE4??

        {DEFAULT_SERIAL_ADDR, 0x0053, 0x12},       //Pipe X stream id 2 (IR/depth eye)
        {DEFAULT_SERIAL_ADDR, 0x005B, 0x10},       //Pipe Z stream id 0 (main eye)

        {DEFAULT_SERIAL_ADDR, 0x001A, 0xFF},       //enable all INTR
        {DEFAULT_SERIAL_ADDR, 0x001C, 0xFF},       //enable all INTR
        {DEFAULT_SERIAL_ADDR, 0x001E, 0xFF},       //enable all INTR

        {DEFAULT_SERIAL_ADDR, 0x0042, 0x4c},       //enable all INTR
        {DEFAULT_SERIAL_ADDR, 0x0043, 0x2c},       //enable all INTR

#ifdef DISABLE_HEARTBEAT
        {DEFAULT_SERIAL_ADDR, 0x0102, 0x0E},       //disable heartbeat for PIPEX
        {DEFAULT_SERIAL_ADDR, 0x010A, 0x0E},       //disable heartbeat for PIPEY
        {DEFAULT_SERIAL_ADDR, 0x0112, 0x0E},       //disable heartbeat for PIPEZ
        {DEFAULT_SERIAL_ADDR, 0x011A, 0x0E},       //disable heartbeat for PIPEU
#endif

        {DEFAULT_SERIAL_ADDR, 0x0003, 0x13},   // REG3: UART_1_EN(bit4)=1, RCLKSEL=11(Ref PLL)
        {DEFAULT_SERIAL_ADDR, 0x004F, 0x0C},   // UART_PT_0: BITLEN_MAN_CFG_1(bit3)+DIS_PAR_1(bit2)
        {DEFAULT_SERIAL_ADDR, 0x0548, 0x16},   // BITLEN_PT_1_L: 115200baud low byte (1302=0x0516)
        {DEFAULT_SERIAL_ADDR, 0x0549, 0x05},   // BITLEN_PT_1_H: 115200baud high byte

	{DEFAULT_SERIAL_ADDR, 0x02be, 0x84},   // Resistor 1M, GPIO_RX_EN = 1, GPIO_OUT_DIS = 0, enable MFP0 out put enable when trigger from external
        {DEFAULT_SERIAL_ADDR, 0x02bf, 0x26},   // push pull GPIO_TX_ID = 6, keep align with 0x2C0
        {DEFAULT_SERIAL_ADDR, 0x02c0, 0x06},   // GPIO_RX_ID = 6
        {DEFAULT_SERIAL_ADDR, 0x02BE, 0x99},   // If trigger by internal FSG, disable MFP0 GPIO output. But if trigger from external, you should disable this code
        
	{DEFAULT_SERIAL_ADDR, 0x0002, 0xF3},       //enable output

    {DEFAULT_SERIAL_ADDR, 0x0042, 0x4c},       //enable all INTR
    {DEFAULT_SERIAL_ADDR, 0x0043, 0x2c},       //enable all INTR


#endif
	{0x00, NU4K_CAM_TABLE_END, 0x00},
};

/*
 * NU4K_CAM mode related structure
 */
enum {
	NU4K_CAM_INIT_MODE,
	NU4K_CAM_MODE_START_STREAM,
	NU4K_CAM_MODE_STOP_STREAM
};

static const int NU4K_CAM_30_fr[] = {
	30,
};

//#define NU4K_CAM_BINNING_MODE

static const struct camera_common_frmfmt nu4k_cam_frmfmt[] = {
#ifdef NU4K_CAM_BINNING_MODE
	{{640, 364}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{640, 364}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
#else
	{{1280, 721}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{2160, 721}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{1088, 361}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{1080, 721}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{640, 361}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{544, 361}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
	{{640, 481}, NU4K_CAM_30_fr, 1, 0, NU4K_CAM_INIT_MODE},
#endif
};


int fs_reg_read(struct i2c_client *client, char *rcv_buf, int count, u16 offset);
int fs_reg_write(struct i2c_client *client,char *w_buf, int w_count);
unsigned int crc32(const unsigned char *data, int len);

#endif  /* __NU4K_CAM_I2C_TABLES__ */
