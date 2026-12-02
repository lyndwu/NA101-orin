// SPDX-License-Identifier: GPL-2.0
/*
 * max96712.c - max96712 IO Expander driver
 *
 * Copyright (c) 2016-2023, NVIDIA CORPORATION & AFFILIATES. All Rights Reserved.
 */

#define DEBUG

#include <nvidia/conftest.h>

#include <linux/seq_file.h>
#include <linux/debugfs.h>
#include <media/camera_common.h>
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/of_device.h>
#include <linux/workqueue.h>

#include <media/obc_max96712.h>

/* 1: link_pipe_bind keeps pipe map/bind and does not write 0xF4. */
static int freeze_pipe;



/*
 Programming Steps - Video Data Path
Configuring the forward video path from the GMSL2 quad deserializer consists of four basic programming steps:
 1. Link Initialization
 2. Video Pipe Selection
 3. Video Pipe to MIPI Controller Mapping
 4. MIPI PHY Settings
*/

/*-----------------------------------------------------------------------------------------------
 * 4. MIPI PHY Settings
 *----------------------------------------------------------------------------------------------*/
#define MAX96712_DST_CSI_MODE_ADDR 0x8A0 //MIPI PHY Mode Select Register: 2x4 mode, 1x4 mode, 4x2 mode

#define MAX96712_PWDN_PHYS_ADDR  0x8A2  //MIPI PHY Enable Register: MIPI PHY 0~3, 0 = PHY in standby, 1 = PHY enabled

#define MAX96712_LANE_MAP1_ADDR  0x8A3 //MIPI PHY 0&1 Lane Mapping Register
#define MAX96712_LANE_MAP2_ADDR  0x8A4 //MIPI PHY 3&2 Lane Mapping Register
#define MAX96712_LANE_POLA1_ADDR 0x8A5 //MIPI PHY 0&1 Lane Polarity Register
#define MAX96712_LANE_POLA2_ADDR 0x8A6 //MIPI PHY 3&2 Lane Polarity Register

#define MAX96712_LANE_CTRL0_ADDR 0x90A //MIPI PHY 0 Lane Count / C-PHY enable Register
#define MAX96712_LANE_CTRL1_ADDR 0x94A //MIPI PHY 1 Lane Count / C-PHY enable Register
#define MAX96712_LANE_CTRL2_ADDR 0x98A //MIPI PHY 2 Lane Count / C-PHY enable Register
#define MAX96712_LANE_CTRL3_ADDR 0x9CA //MIPI PHY 3 Lane Count / C-PHY enable Register

#define MAX96712_PHY0_CLK_ADDR 	 0x415 //MIPI PHY 0 DPLL Freq Register
#define MAX96712_PHY1_CLK_ADDR 	 0x418 //MIPI PHY 1 DPLL Freq Register
#define MAX96712_PHY2_CLK_ADDR 	 0x41B //MIPI PHY 2 DPLL Freq Register
#define MAX96712_PHY3_CLK_ADDR 	 0x41E //MIPI PHY 3 DPLL Freq Register

#define MAX96712_CSI_OUT_EN      0x40B //CSI_OUT_EN: CSI output enabled, en:0x2, dis:0x0

/*-----------------------------------------------------------------------------------------------
 * 3. Video Pipe to MIPI Controller Mapping
 *----------------------------------------------------------------------------------------------*/
#define MAX96712_TX11_PIPE_X_EN_ADDR   0x90B //Mapping Enable Low Byte, 0~7
#define MAX96712_TX11_PIPE_X_EN_H_ADDR 0x90C //Mapping Enable High Byte, 8~15

#define MAX96712_PIPE_X_SRC_0_MAP_ADDR 0x90D //MAP_SRC_0 Register: VC+DT
#define MAX96712_PIPE_X_DST_0_MAP_ADDR 0x90E //MAP_DES_0 Register: VC+DT
#define MAX96712_PIPE_X_SRC_1_MAP_ADDR 0x90F //MAP_SRC_1 Register: VC+DT
#define MAX96712_PIPE_X_DST_1_MAP_ADDR 0x910 //MAP_DES_1 Register: VC+DT
#define MAX96712_PIPE_X_SRC_2_MAP_ADDR 0x911 //MAP_SRC_2 Register: VC+DT
#define MAX96712_PIPE_X_DST_2_MAP_ADDR 0x912 //MAP_DES_2 Register: VC+DT
#define MAX96712_PIPE_X_SRC_3_MAP_ADDR 0x913 //MAP_SRC_3 Register: VC+DT
#define MAX96712_PIPE_X_DST_3_MAP_ADDR 0x914 //MAP_DES_3 Register: VC+DT

#define MAX96712_TX45_PIPE_X_DST_CTRL_ADDR  0x92D //MAP Destination Controller Register: 0~3
#define MAX96712_TX45_PIPE_X_DST_CTRL2_ADDR 0x92E //MAP Destination Controller Register: 4~7

//--------------------------------------------------------------------
// others
#define MAX96712_PIPE_X_ST_SEL_ADDR 0x50 //RX packets with selected stream ID, add b7: RX_CRC_EN

#define MAX96712_PWR1_RESET_ALL_ADDR 0x13  //b6: 1->RESET_ALL, Chip reset

#define MAX96712_CTRL0_ADDR 0x17 //bit2 REG_ENABLE: VDD LDO Regulator Enable: 1 -> enable,0 -> disable
#define MAX96712_CTRL2_ADDR 0x19 //bit4 REG_MNL: VDD LDO Regulator Enable: 1 -> enable,0 -> disable
#define MAX96712_CTRL3_ADDR 0x1A

#define MAX96712_LOCKED_MASK 0x08 //b3, GMSL2 link locked

/*-----------------------------------------------------------------------------------------------
 * 2. Video Pipe Selection
 *----------------------------------------------------------------------------------------------*/
#define MAX96712_PIPE_SEL_01_ADDR  0xF0 //Video Pipe Select & Stream ID Select Register: PHY A~D Stream 0~3 for Pipe 0&1
#define MAX96712_PIPE_SEL_23_ADDR  0xF1 //Video Pipe Select & Stream ID Select Register: PHY A~D Stream 0~3 for Pipe 2&3
#define MAX96712_PIPE_SEL_45_ADDR  0xF2 //Video Pipe Select & Stream ID Select Register: PHY A~D Stream 0~3 for Pipe 4&5
#define MAX96712_PIPE_SEL_67_ADDR  0xF3 //Video Pipe Select & Stream ID Select Register: PHY A~D Stream 0~3 for Pipe 6&7

#define MAX96712_PIPE_EN_ADDR  	  0xF4 //Video Pipe Enable Register: bits[7:0] for Pipe [7:0]

/*-----------------------------------------------------------------------------------------------
 * 1. Link Initialization
 *----------------------------------------------------------------------------------------------*/
#define MAX96712_LINK_MASK_ADDR     0x03 //Disable GMSL2 remote control channel link
#define MAX96712_LINK_EN_MODE_ADDR  0x06 //GMSL Link/PHY Enable b[3:0]A~D, Mode b[7:4] (0:GMSL1,1:GMSL2) Select Register

#define MAX96712_LINK_AB_RATE_ADDR  0x10 //GMSL Link/PHY A&B Rate Select Register
#define MAX96712_LINK_CD_RATE_ADDR  0x11 //GMSL Link/PHY C&D Rate Select Register

#define MAX96712_LINK_RESET_ADDR    0x18 //GMSL Link Reset Register: Bits [7:4]: Link reset for link D/C/B/A,  Bits [3:0]: One-shot link reset for link D/C/B/A

#define CTRL0_REG_ENABLE 	0x4 //Enable VDD LDO regulator
#define CTRL0_REG_MNL 	0x10 //Enable VDD LDO regulator
/*-----------------------------------------------------------------------------------------------
 * data defines
 *----------------------------------------------------------------------------------------------*/
/* MIPI PHY Mode Select */
#define MAX96712_CSI_MODE_4X2 0x1
#define MAX96712_CSI_MODE_1X4 0x2
/*
 * 0x8A0 bit7 must be set on NA101: vendor FLEX tool (cam_des_csi_on) and the
 * GMSL1 DES both run with 0x84 and stream fine, while plain 0x04 leaves the
 * MIPI TX quiet — GMSL pipes lock but Tegra VI never sees a packet.
 */
#define MAX96712_CSI_MODE_2X4 0x84
#define MAX96712_CSI_MODE_1X4A_2X2 0x8
#define MAX96712_CSI_MODE_1X4B_2X2 0x10

/* MIPI PHY Lane Mapping */
#define MAX96712_LANE_MAP1_4X2 0x44 
#define MAX96712_LANE_MAP2_4X2 0x44
#define MAX96712_LANE_MAP1_2X4 0x4E
#define MAX96712_LANE_MAP2_2X4 0xE4

#define MAX96712_LANE_CTRL_MAP(num_lanes) \
	(((num_lanes) << 6) & 0xF0)

/* Hardware has 8 pipes; Depth+Color × 4 links needs all 8. */
#define MAX96712_MAX_PIPES 8
#define MAX96712_MAX_LINKS 4

#define SERI_DEFAULT_ADDR 0x40 // >>1 = 0x40

#define TO_SERI_ADDR(A)	(priv->seri_start_addr + (A))
#define TO_SNR_ADDR(A)	(priv->snr_proxy_addr + (A))

//--------------------------------------------------------------------------------------
struct index_reg_8 {
	u8 source;
	u16 addr;
	u8 val;
};

struct max96712 {
	struct mutex lock;
	struct i2c_client *i2c_client;
	struct regmap *regmap;
	u8 csi_mode;
	u8 links_map;
	u8 links_init_flag;
	u8 links_remapped; /* bitN: SER on link N already remapped off 0x40 */
	u8 claim_mask; /* DT link_mask: Orbbec links only; 0x0F = all */
	u8 claim_armed; /* this probe already did 0xF0, enable, one oneshot */
	u8 gmsl2; /* DT gmsl-mode: 0 = GMSL1, 1 = GMSL2 */
	u8 i2c_dead; /* deser NACKed; do not write 0x0006 again */
	struct mutex refresh_lock; /* serialize refresh; released during waits */
	struct delayed_work late_refresh_work; /* boot: cameras may lock after probe */
	u8 pipes_map;
	u8 index;
	u8 deser_addr; //deser address
	u8 seri_start_addr; //serializer start address
	u8 snr_proxy_addr;  // sensor proxy address
	u8 snr_real_addr;   // sensor real address
	int reset_gpio;
	int fsync_mfp_x;
	int pps_mfp_x;
	int vdd_supply_1v2;
};

//--------------------------------------------------------------------------------------
static int _max96712_write_reg_with_addr(struct device *dev, u8 i2c_addr, u16 addr, u8 val)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	struct i2c_client *i2c_client;
	int err;

	i2c_client = priv->i2c_client;

	i2c_client->addr = i2c_addr;
	err = regmap_write(priv->regmap, addr, val);
	i2c_client->addr = priv->deser_addr;
	if (err) {
		dev_err(dev, "%s err: 0x%02x, 0x%04x = 0x%02x\n", __func__, i2c_addr, addr, val);
		if (i2c_addr == priv->deser_addr)
			priv->i2c_dead = 1;
	}

	usleep_range(100, 110);

	dev_dbg(dev, "[%s] wr reg: 0x%02x, 0x%04x = 0x%02x\n", (i2c_addr == priv->deser_addr) ? "dser" : "seri", i2c_addr, addr, val);

	return err;
}

int max96712_write_reg_with_addr(struct device *dev, u8 i2c_addr, u16 addr, u8 val)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret;

	if (priv == NULL)
		return -1;

	mutex_lock(&priv->lock);
	ret = _max96712_write_reg_with_addr(dev, i2c_addr, addr, val);
	mutex_unlock(&priv->lock);

	return ret;
}
EXPORT_SYMBOL(max96712_write_reg_with_addr);

int max96712_write_tab_with_addr(struct device *dev, u8 i2c_addr, struct max_reg_pair tab[], u16 size)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	struct i2c_client *i2c_client;
	int i, err;

	if (priv == NULL)
		return -1;

	mutex_lock(&priv->lock);

	i2c_client = priv->i2c_client;

	i2c_client->addr = i2c_addr;
	for (i = 0; i < size; i++) {
		err = regmap_write(priv->regmap, tab[i].addr, tab[i].val);
		if (err) {
			dev_err(dev, "%s: error, 0x%02x --> 0x%04x = 0x%02x\n", __func__, i2c_addr, tab[i].addr, tab[i].val);
			if (i2c_addr == priv->deser_addr)
				priv->i2c_dead = 1;
			break;
		}
		usleep_range(100, 110);
		dev_dbg(dev, "[%s] wr tab: 0x%02x, 0x%04x = 0x%02x\n", (i2c_addr == priv->deser_addr) ? "dser" : "seri", i2c_addr, tab[i].addr, tab[i].val);
	}
	i2c_client->addr = priv->deser_addr;

	mutex_unlock(&priv->lock);

	return err;
}
EXPORT_SYMBOL(max96712_write_tab_with_addr);

int max96712_read_reg_with_addr(struct device *dev, u8 i2c_addr, u16 addr, u8 *val)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	struct i2c_client *i2c_client;
	unsigned int value = 0;
	int err;

	if (priv == NULL)
		return -1;

	mutex_lock(&priv->lock);

	i2c_client = priv->i2c_client;

	i2c_client->addr = i2c_addr;
	err = regmap_read(priv->regmap, addr, &value);
	i2c_client->addr = priv->deser_addr;
	if (err)
		dev_err(dev, "%s: 0x%02x, 0x%04x = 0x%02x\n", __func__, i2c_addr, addr, value);

	*val = value;

	usleep_range(100, 110);

	mutex_unlock(&priv->lock);

	dev_dbg(dev, "dser rd reg: 0x%02x, 0x%04x = 0x%02x\n", i2c_addr, addr, value);

	return err;
}
EXPORT_SYMBOL(max96712_read_reg_with_addr);

int max96712_write_seri_reg(struct device *dev, u8 link_id, u16 addr, u8 val)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	if (priv->i2c_dead)
		return -EREMOTEIO;
	if (link_id >= MAX96712_MAX_LINKS ||
	    !(priv->links_remapped & (1 << link_id))) {
		dev_err(dev, "%s: link %u SER not remapped, skip 0x%04x\n",
			__func__, link_id, addr);
		return -ENODEV;
	}
	dev_info(dev, "%s: link_id=%d, reg=0x%04x, val=0x%02x\n",
		__func__, link_id, addr, val);
	return max96712_write_reg_with_addr(dev, TO_SERI_ADDR(link_id), addr, val);
}
EXPORT_SYMBOL(max96712_write_seri_reg);

int max96712_write_seri_tab(struct device *dev, u8 link_id, struct max_reg_pair buf[], u16 size)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	if (priv->i2c_dead)
		return -EREMOTEIO;
	if (link_id >= MAX96712_MAX_LINKS ||
	    !(priv->links_remapped & (1 << link_id))) {
		dev_err(dev, "%s: link %u SER not remapped, skip tab\n",
			__func__, link_id);
		return -ENODEV;
	}
	dev_info(dev, "%s: link_id=%d, size=%d\n",
		__func__, link_id, size);
	return max96712_write_tab_with_addr(dev, TO_SERI_ADDR(link_id), buf, size);
}
EXPORT_SYMBOL(max96712_write_seri_tab);

int max96712_write_sensor(struct device *dev, u8 link_id, void *data, u16 length)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	struct i2c_msg send_msg = {
		.addr = TO_SNR_ADDR(link_id),
		.flags = 0,
		.buf = (uint8_t*)data,
		.len = length,
	};
	int error;
	u16 *header = data;

	dev_info(dev, "%s: link_id=%d, length=%d\n",
		__func__, link_id, length);

	mutex_lock(&priv->lock);
	error = i2c_transfer(priv->i2c_client->adapter, &send_msg, 1);
	mutex_unlock(&priv->lock);
	if (error != 1) {
		dev_err(dev, "\nsensor i2c tx error, code=%d, len=%d, index=%d\n", header[1], header[0], header[2]);
		return -1;
	}

	dev_dbg(dev, "[snr] i2c wr: 0x%02x, %d\n", send_msg.addr, length);

	return 0;
}
EXPORT_SYMBOL(max96712_write_sensor);

int max96712_read_sensor(struct device *dev, u8 link_id, void *data, u16 length)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	struct i2c_msg recv_msg = {
		.addr = TO_SNR_ADDR(link_id),
		.flags = I2C_M_RD,
		.buf = data,
		.len = length,
	};
	int error;

	dev_info(dev, "%s: link_id=%d, length=%d\n",
		__func__, link_id, length);

	mutex_lock(&priv->lock);
	error = i2c_transfer(priv->i2c_client->adapter, &recv_msg, 1);
	// dev_info(dev, "orb: i2c read: %x, %d\n", client->addr, length);
	mutex_unlock(&priv->lock);
	if (error != 1) {
		dev_err(dev, "\n i2c_read_orbbec error \n");
		return -1;
	}

	return 0;
}
EXPORT_SYMBOL(max96712_read_sensor);

static int max96712_write_reg(struct device *dev, u16 addr, u8 val)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	int err = regmap_write(priv->regmap, addr, val);
	if (err) {
		dev_err(dev, "%s err: 0x%04x = 0x%02x\n", __func__, addr, val);
		priv->i2c_dead = 1;
	}

	/* delay before next i2c command as required for SERDES link */
	usleep_range(100, 110);

	dev_dbg(dev, "[dser] i2c wr: 0x%04x = 0x%02x\n", addr, val);

	return err;
}

static int max96712_read_reg(struct device *dev, u16 addr, u8 *val)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	unsigned int value;

	int err = regmap_read(priv->regmap, addr, &value);
	if (err) {
		dev_err(dev, "%s err: 0x%04x\n", __func__, addr);
		priv->i2c_dead = 1;
	}

	*val = value&0xff;

	// delay before next i2c command as required for SERDES link 
	usleep_range(100, 110);

	dev_dbg(dev, "[dser] i2c rd: 0x%04x = 0x%02x\n", addr, value);

	return err;
}

static int max96712_set_registers(struct device *dev, struct max_reg_pair *map, u16 count)
{
	int err = 0;
	u16 i;

	for (i = 0; i < count; i++) {
		err = max96712_write_reg(dev, map[i].addr, map[i].val);
		if (err != 0)
			break;
	}

	return err;
}

//--------------------------------------------------------------------------------------
static int max96712_read_link_lock(struct device *dev, int index)
{
	u16 addr_tab[4] = {0x1A, 0x0A, 0x0B, 0x0C}; // link A, B, C, D
	u8 val = 0;
	int try, ret;

	/* 链路复位后偶发单次 NACK，重试避免误杀整次 refresh。 */
	for (try = 0; try < 3; try++) {
		ret = max96712_read_reg(dev, addr_tab[index], &val);
		if (!ret)
			return (val & 0x8) ? 1 : 0;
		usleep_range(500, 800);
	}
	dev_info(dev, "read link reg 0x%04x err, %d\n", addr_tab[index], ret);
	return -1;
}

static int max96712_check_link_lock(struct device *dev)
{
	int i, ret;
	u8 links = 0;

	for (i = 0; i < MAX96712_MAX_LINKS; i++) {
		ret = max96712_read_link_lock(dev, i);// link A, B, C, D
		if(ret < 0)
			return ret;
		else if(ret == 1)
			links |= (1<<i);
	}
	dev_info(dev, "check link status: 0x%02x\n", links);
	return links;
}

/* 0x00: nothing on that link. Any other bit (0xC0 on Link D) means the
 * serializer is still handshaking and bit3 is not set yet. 335Lg does this
 * for longer than the 1s empty-link cutoff.
 */
static int max96712_claim_handshaking(struct device *dev, u8 claim)
{
	static const u16 addr_tab[4] = { 0x001A, 0x000A, 0x000B, 0x000C };
	int i;
	u8 val = 0;

	for (i = 0; i < 4; i++) {
		if (!(claim & (1u << i)))
			continue;
		if (max96712_read_reg(dev, addr_tab[i], &val))
			continue;
		if (val & (u8)~MAX96712_LOCKED_MASK)
			return 1;
	}
	return 0;
}

u8 max96712_get_link_map(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	dev_info(dev, "%s: map=0x%02x remapped=0x%02x\n",
		 __func__, priv->links_map, priv->links_remapped);
	return priv->links_map;
}
EXPORT_SYMBOL(max96712_get_link_map);

u8 max96712_get_link_init_flag(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	dev_info(dev, "%s\n", __func__);
	return priv->links_init_flag;
}
EXPORT_SYMBOL(max96712_get_link_init_flag);

void max96712_set_link_init_flag(struct device *dev, u8 link)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	dev_info(dev, "%s: link=%d\n", __func__, link);
	priv->links_init_flag &= ~(1 << link);
}
EXPORT_SYMBOL(max96712_set_link_init_flag);

#if 1
#if 0
/* Video channel is locked and outputting valid video data */
u8 max96712_check_video_channel_lock(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	u16 addr_tab[8] = {0x01DC, 0x01FC, 0x021C, 0x023C, 0x025C, 0x027C, 0x029C, 0x02BC}; //pipe 0~7
	int i, ret;
	u8 val = 0, ch_lock = 0;

	mutex_lock(&priv->lock);
	for (i = 0; i < 8; i++) {
		val = 0;
		ret = max96712_read_reg(dev, addr_tab[i], &val); //pipe 0~7
		if(ret)
			break;
		if(val&0x1) //bit0
			ch_lock |= (1<<i);
	}
    mutex_unlock(&priv->lock);

	if(ret)
		ch_lock = 0;

	dev_info(dev, "check channel lock: 0x%x\n", ch_lock);

	return ch_lock;
}
EXPORT_SYMBOL(max96712_check_video_channel_lock);
#endif

u8 max96712_check_pipe_lock(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int i, ret;
	/* MAX96712: pipe 1..7 在 pipe0(0x108) 基础上按 0x12 步进。 */
	u16 addr_tb[]={0x108, 0x11A, 0x12C, 0x13E, 0x150, 0x162, 0x174, 0x186};
	u8 val = 0, pipe_lock = 0;

	dev_info(dev, "%s\n", __func__);

	mutex_lock(&priv->lock);
	for (i = 0; i < MAX96712_MAX_PIPES; i++) {
		val = 0;
		ret = max96712_read_reg(dev, addr_tb[i], &val); //video pipeline locked 0~7
		if(ret)
			break;
		if(val&0x40) //bit6
			pipe_lock |= (1<<i);
	}
    mutex_unlock(&priv->lock);

	if(ret)
		pipe_lock = -1;

	dev_info(dev, "check pipe lock: 0x%02x\n", pipe_lock);

	return pipe_lock;
}
EXPORT_SYMBOL(max96712_check_pipe_lock);
#endif

/*
 * 0x0006: low 4 bits enable links, high 4 bits are GMSL2 mode.
 * These serializers are MAX9295 and only answer when the mode bits are 1.
 * 0x02 (GMSL1, link B) leaves the lock bit set and 0x40 silent.
 * 0xF0|links is GMSL2 with only those links enabled — not 0xFF.
 */
static u8 max96712_link_en(struct max96712 *priv, u8 link_bits)
{
	(void)priv;
	return (u8)(0xf0 | (link_bits & 0x0f));
}

/* Only the DT claim links, used before those serializers leave 0x40. */
static u8 max96712_link_en_claim(struct max96712 *priv)
{
	u8 links = priv->claim_mask & 0x0f;

	if (!links)
		links = 0x0f;
	return max96712_link_en(priv, links);
}

/*
 * After the claim serializer has a unique address, enable every link in
 * GMSL2 (0xFF). Until then keep non-claim links off so a second 0x40
 * cannot answer.
 */
static u8 max96712_link_en_restore(struct max96712 *priv)
{
	if (priv->links_remapped & priv->claim_mask & 0x0f)
		return 0xff;
	return max96712_link_en_claim(priv);
}

/* Same order as cam_des_link_wait_lock. Oneshot while 0x0006 is already
 * the claim value leaves the lock register at 0xC0, then 0x00.
 */
static int max96712_arm_claim_link(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	u8 shot = priv->claim_mask & 0x0f;
	u8 enable;
	int ret;

	if (!shot)
		shot = 0x0f;
	enable = max96712_link_en_claim(priv);

	mutex_lock(&priv->lock);
	ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
					    MAX96712_LINK_EN_MODE_ADDR, 0xf0);
	mutex_unlock(&priv->lock);
	if (ret)
		return ret;
	msleep(100);

	mutex_lock(&priv->lock);
	ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
					    MAX96712_LINK_EN_MODE_ADDR, enable);
	if (!ret)
		ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
						    MAX96712_LINK_RESET_ADDR, shot);
	mutex_unlock(&priv->lock);
	if (!ret)
		dev_info(dev, "claim arm: 0x0006=0xF0 then 0x%02x oneshot=0x%02x\n",
			 enable, shot);
	return ret;
}

static void max96712_log_claim_raw(struct device *dev, u8 claim)
{
	static const u16 addr_tab[4] = { 0x001A, 0x000A, 0x000B, 0x000C };
	struct max96712 *priv = dev_get_drvdata(dev);
	char buf[64];
	int i, n = 0;
	u8 val;

	if (!claim)
		claim = 0x0f;
	mutex_lock(&priv->lock);
	for (i = 0; i < 4; i++) {
		if (!(claim & (1u << i)))
			continue;
		val = 0;
		if (max96712_read_reg(dev, addr_tab[i], &val))
			val = 0xff;
		n += scnprintf(buf + n, sizeof(buf) - n, "%c=0x%02x ", 'A' + i, val);
	}
	mutex_unlock(&priv->lock);
	if (n)
		dev_info(dev, "claim lock raw %s\n", buf);
}

/*
 * Enable claimed links, wait for lock, then remap each locked serializer
 * from the shared default 0x40 to seri_start_addr+link (unique).
 * Safe to call again for hot-plugged links (only remaps newly locked ones).
 */
int max96712_refresh_links(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int i, ret = 0, links = 0, try, just_armed = 0;
	u8 enable_mask;

	/* One refresh at a time; waiters reuse the result (do not nest waits). */
	if (!mutex_trylock(&priv->refresh_lock)) {
		mutex_lock(&priv->refresh_lock);
		mutex_unlock(&priv->refresh_lock);
		return 0;
	}

	if (priv->i2c_dead) {
		u8 id = 0;

		/*
		 * Boot 时偶发一次 DES NACK 会把 i2c_dead 钉死，之后 g300
		 * 永远 defer。总线常已恢复（用户态仍可读 0x29），先探活再清。
		 */
		mutex_lock(&priv->lock);
		ret = max96712_read_reg(dev, 0x000D, &id);
		mutex_unlock(&priv->lock);
		if (ret || id == 0) {
			dev_warn(dev, "%s: deser still NACK, skip 0x0006\n",
				 __func__);
			ret = -EREMOTEIO;
			goto out_refresh;
		}
		priv->i2c_dead = 0;
		dev_info(dev, "%s: DES alive id=0x%02x, clear i2c_dead\n",
			 __func__, id);
	}

	/* Not remapped yet. Arm once: 0xF0, then 0xF0|claim, one oneshot.
	 * A later refresh that still sees handshake bits only polls.
	 * Writing 0x0006/0x0018 again on an already-enabled link drops bit3.
	 * A claim link that already has bit3 is left enabled.
	 */
	if ((priv->links_remapped & priv->claim_mask & 0x0f) == 0) {
		u8 claim = priv->claim_mask & 0x0f;
		int locked, shaking;

		if (!claim)
			claim = 0x0f;
		mutex_lock(&priv->lock);
		locked = max96712_check_link_lock(dev);
		shaking = (locked < 0) ? 0 : max96712_claim_handshaking(dev, claim);
		mutex_unlock(&priv->lock);
		if (locked < 0) {
			priv->i2c_dead = 1;
			ret = -EREMOTEIO;
			goto out_refresh;
		}
		if ((locked & claim) == 0 && (!shaking || !priv->claim_armed)) {
			ret = max96712_arm_claim_link(dev);
			if (ret) {
				priv->i2c_dead = 1;
				goto out_refresh;
			}
			priv->claim_armed = 1;
			just_armed = 1;
		} else if (shaking) {
			dev_info(dev, "claim 0x%02x handshake in progress, poll only\n",
				 claim);
		}
	}

	/*
	 * 等待链路锁定。
	 *
	 * 不能因为「已锁的链路状态稳定」就提前退出：不同型号的上电/握手耗时
	 * 差异很大（335Lg 明显慢于 305G）。若先锁上的那条稳定 1 秒就跳出，
	 * 慢的那条再也没有机会被等到，probe 会把它判成 "not locked"。
	 *
	 * 但也不能死等满 8 秒：单相机场景下未接的口永远是 0，白等 8 秒会
	 * 拖慢每次 probe。折中做法 —— 只有「已经出现至少一条锁定链路」时
	 * 才继续等剩余端口（说明相机正在上电），否则按 no-lock 走重试。
	 */
	for (try = 0; try < 40; try++) {
		mutex_lock(&priv->lock);
		links = max96712_check_link_lock(dev);
		mutex_unlock(&priv->lock);
		if (links < 0) {
			priv->i2c_dead = 1;
			dev_err(dev, "%s: deser NACK, stop link poll\n", __func__);
			ret = -EREMOTEIO;
			goto out_refresh;
		}
		{
			u8 claim = priv->claim_mask & 0x0f;

			if (!claim)
				claim = 0x0f;
			if ((links & claim) == claim)
				break;
			/* Unarmed and still 0x00 after 1s: nothing on the link.
			 * A fresh arm stays at 0x00 for that first second, so it
			 * keeps the 8s budget. 0xC0 keeps the budget either way.
			 */
			if ((links & claim) == 0 && !just_armed && try >= 5 &&
			    !max96712_claim_handshaking(dev, claim))
				break;
			if ((links & claim) == 0 && try == 5)
				dev_info(dev, "claim 0x%02x handshaking, keep waiting\n",
					 claim);
		}
		msleep(200);
	}
	max96712_log_claim_raw(dev, priv->claim_mask & 0x0f);

	mutex_lock(&priv->lock);
	if (links <= 0) {
		dev_warn(dev, "%s: no GMSL link lock yet (map=0)\n", __func__);
		priv->links_map = 0;
		ret = 0; /* not fatal — g300 may retry via EPROBE_DEFER */
		goto out_priv;
	}

	dev_info(dev, "%s: locked=0x%02x remapped=0x%02x\n",
		 __func__, links, priv->links_remapped);

	/* Nothing new to remap on claimed links — publish map and keep links on. */
	if ((links & priv->claim_mask & ~priv->links_remapped) == 0) {
		priv->links_map = (u8)(links & priv->claim_mask);
		if (!priv->links_init_flag)
			priv->links_init_flag = priv->links_map;
		ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
						    MAX96712_LINK_EN_MODE_ADDR,
						    max96712_link_en_restore(priv));
		if (ret)
			priv->i2c_dead = 1;
		goto out_priv;
	}

	ret = _max96712_write_reg_with_addr(dev, priv->deser_addr, 0x40B, 0x00);
	if (ret)
		goto out_priv;

	for (i = 0; i < MAX96712_MAX_LINKS; i++) {
		if (!(links & (1 << i)))
			continue;
		/* Mix seat: only remap Orbbec-claimed links; leave generic SER alone. */
		if (!(priv->claim_mask & (1 << i)))
			continue;
		if (priv->links_remapped & (1 << i))
			continue;

		/*
		 * GMSL2 mode, only this link plus claim links already moved
		 * off 0x40. Do not assert RESET_LINK on the neighbours:
		 * that hold drops the control channel of the link being
		 * programmed, so 0x40 NACKs even though its lock bit is set.
		 */
		enable_mask = max96712_link_en(priv,
				(u8)((1 << i) |
				     (priv->links_remapped & priv->claim_mask)));
		ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
						    MAX96712_LINK_EN_MODE_ADDR, enable_mask);
		if (ret)
			goto out_priv;
		/*
		 * Wait briefly after claim-isolate. Do NOT skip remap when
		 * neighbour link bits stay sticky: mix LI23 already at 0x41
		 * still shows Link-A VIDEO_LOCK while Orbbec is the only
		 * remaining 0x40. Skipping here left Orbbec at 0x40 across
		 * reboot (cable unplug was the only recovery). Claim-only
		 * 0x0006 already prevents a second 0x40 from answering.
		 */
		for (try = 0; try < 10; try++) {
			int locked = max96712_check_link_lock(dev);
			u8 claim = priv->claim_mask & 0x0f;

			if (locked < 0) {
				priv->i2c_dead = 1;
				ret = -EREMOTEIO;
				goto out_priv;
			}
			if ((locked & ~claim & 0x0f) == 0)
				break;
			mutex_unlock(&priv->lock);
			msleep(20);
			mutex_lock(&priv->lock);
		}
		{
			int locked = max96712_check_link_lock(dev);

			if (locked < 0) {
				priv->i2c_dead = 1;
				ret = -EREMOTEIO;
				goto out_priv;
			}
			if (locked & ~(priv->claim_mask & 0x0f) & 0x0f)
				dev_info(dev,
					 "link %d: neighbour sticky lock 0x%02x (claim-isolated, still remap)\n",
					 i, locked);
		}

		ret = _max96712_write_reg_with_addr(dev, SERI_DEFAULT_ADDR, 0x0002, 0);
		if (ret) {
			/* SER may already be at unique addr after prior remap (no SER reset). */
			ret = _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(i), 0x0002, 0);
			if (ret) {
				dev_warn(dev,
					 "link %d: SER neither @0x40 nor @0x%02x (ret=%d), skip\n",
					 i, TO_SERI_ADDR(i), ret);
				ret = 0;
				continue;
			}
			dev_info(dev, "link %d: SER already at 0x%02x\n", i, TO_SERI_ADDR(i));
		} else {
			ret = _max96712_write_reg_with_addr(dev, SERI_DEFAULT_ADDR, 0x0000,
							    TO_SERI_ADDR(i) << 1);
			if (ret) {
				dev_err(dev, "link %d: SER remap to 0x%02x failed %d\n",
					i, TO_SERI_ADDR(i), ret);
				goto out_priv;
			}
			dev_info(dev, "transf seri i2c addr, link%d 0x40 -> 0x%02x\n",
				 i, TO_SERI_ADDR(i));
		}
		priv->links_remapped |= (1 << i);

		/* Proxy sensor I2C through this SER. */
		ret = _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(i), 0x0042,
						    (priv->snr_proxy_addr + i) << 1);
		ret += _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(i), 0x0043,
						     priv->snr_real_addr << 1);
		if (ret)
			dev_warn(dev, "link %d: set snr proxy failed %d\n", i, ret);
		ret = 0;
	}

	/* Only links whose SER actually left 0x40. A skipped remap must not
	 * make g300 write the new address into a still-shared 0x40. */
	priv->links_map = (u8)(priv->links_remapped & priv->claim_mask);
	if (!priv->links_init_flag)
		priv->links_init_flag = priv->links_map;

	/* Keep all GMSL2 links enabled so deferred/hotplug probes can lock. */
	/* bit1 开 CSI，bit7–3 是 pipe0 位宽，不要整字节写成 0x02。 */
	{
		u8 csi = 0;

		if (!max96712_read_reg(dev, 0x040B, &csi))
			csi = (csi & 0xf8) | 0x02;
		else
			csi = 0x02;
		ret = _max96712_write_reg_with_addr(dev, priv->deser_addr, 0x40B, csi);
	}
	if (ret)
		goto out_priv;
	if ((priv->links_remapped & priv->claim_mask & 0x0f) == 0) {
		dev_err(dev, "claim SER still at 0x40, keep other links disabled\n");
		goto out_priv;
	}
	ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
					    MAX96712_LINK_EN_MODE_ADDR,
					    max96712_link_en_restore(priv));
	if (!ret) {
		u8 claim = priv->claim_mask & 0x0f;

		ret = _max96712_write_reg_with_addr(dev, priv->deser_addr,
						    MAX96712_LINK_RESET_ADDR,
						    (u8)((~claim) & 0x0f));
	}
	if (ret) {
		priv->i2c_dead = 1;
		goto out_priv;
	}

	/*
	 * 重映射过程中链路可能因 PHY 被切换而短暂掉锁，这里重新读一次实际
	 * 锁定状态，避免把已掉锁的链路也报给 g300（后续 probe 会一直失败）。
	 */
	usleep_range(2000, 3000);
	links = max96712_check_link_lock(dev);
	if (links >= 0) {
		priv->links_map = (u8)(links & priv->links_remapped & priv->claim_mask);
		if (priv->links_map != (u8)(priv->links_remapped & priv->claim_mask))
			dev_info(dev, "refresh: relock check map=0x%02x (remapped=0x%02x claim=0x%02x)\n",
				 priv->links_map, priv->links_remapped, priv->claim_mask);
	}

out_priv:
	mutex_unlock(&priv->lock);
out_refresh:
	mutex_unlock(&priv->refresh_lock);
	return ret;
}
EXPORT_SYMBOL(max96712_refresh_links);

static void max96712_late_refresh_workfn(struct work_struct *work)
{
	struct max96712 *priv =
		container_of(to_delayed_work(work), struct max96712, late_refresh_work);
	struct device *dev = &priv->i2c_client->dev;
	u8 before = priv->links_remapped;
	int ret;

	ret = max96712_refresh_links(dev);
	dev_info(dev, "late refresh: ret=%d map=0x%02x remapped 0x%02x->0x%02x\n",
		 ret, priv->links_map, before, priv->links_remapped);
}

/* Initial SER remapping at deser probe (may see 0 cameras — OK). */
static int max96712_seri_i2c_addr_trans(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret;

	/*
	 * Arm and wait both happen inside refresh_links: 0xF0, then
	 * 0xF0|claim, one oneshot, then poll. A second 0x0006/0x0018 here
	 * oneshots a link that is already enabled and cuts the handshake.
	 */
	if (priv->i2c_dead)
		return -EREMOTEIO;

	ret = max96712_refresh_links(dev);

	if (priv->vdd_supply_1v2 == 1) {
		mutex_lock(&priv->lock);
		max96712_write_reg(dev, MAX96712_CTRL0_ADDR, 0x10 | CTRL0_REG_ENABLE);
		msleep(100);
		max96712_write_reg(dev, MAX96712_CTRL2_ADDR, 0x84 | CTRL0_REG_MNL);
		msleep(100);
		mutex_unlock(&priv->lock);
	}

	return ret;
}


#define ORBBEC_POWER_GPIOA_ADDR 0x2D6
#define ORBBEC_POWER_GPIOB_ADDR 0x2D7

#if 0
static int max96712_set_sensor_on(struct device *dev, int link_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret = _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(link_id), ORBBEC_POWER_GPIOA_ADDR, 0x00);
	if (ret)
		dev_err(dev, "%s:set_sensor_on fail\n", __func__);
	return ret;
}

static int max96712_set_all_links_sensor_on(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;
	int i = 0;
	if(priv->links_map == 0) return err;
	/* power on */
	mutex_lock(&priv->lock);
	for (i = 0; i < MAX9296_MAX_LINKS; i++) { //link A~D
		if(priv->links_map & (1<<i)) {
			err = max96712_set_sensor_on(dev, i); 
			if(err) {
				dev_err(dev, "max96712 power on MX6800 :link %d failed \n", i);
				continue;
				//break;
			}
			dev_info(dev, "%s power on MX6800 :link %d success\n", __func__, i);
		}
	}
	mutex_unlock(&priv->lock);

	dev_info(dev, "%s : sleep 3(s) after power on MX6800\n", __func__);
	msleep(3000);
	return err;
}
#endif

static int max96712_set_sensor_off(struct device *dev, int link_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret = _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(link_id), ORBBEC_POWER_GPIOA_ADDR, 0x10);
	if (ret)
		dev_err(dev, "%s:set_sensor_off fail\n", __func__);
	return ret;
}

static int max96712_set_all_links_sensor_off(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;
	int i = 0;
	if(priv->links_map == 0) return err;
	/* power on */
	mutex_lock(&priv->lock);
	for (i = 0; i < MAX96712_MAX_LINKS; i++) { //link A~D
		if(priv->links_map & (1<<i)) {
			err = max96712_set_sensor_off(dev, i); //power off
			if(err) {
				dev_err(dev, "max96712 power off MX6800 : link %d failed \n", i);
				continue;
				//break;
			}
			dev_info(dev, "%s power off MX6800 : link %d success\n", __func__, i);
			msleep(10);
		}
	}
	mutex_unlock(&priv->lock);

	msleep(2000);
	return err;
}

/* set sensor proxy address */
static int max96712_set_snr_proxy_addr(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int i, err = 0;
	if(priv->links_map == 0) return err;
	mutex_lock(&priv->lock);

	for (i = 0; i < MAX96712_MAX_LINKS; i++) { //link A~D
		if(priv->links_map & (1<<i)) {
			int ret = 0;
			ret  = _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(i), 0x0042, (priv->snr_proxy_addr + i)<<1);
			ret += _max96712_write_reg_with_addr(dev, TO_SERI_ADDR(i), 0x0043, priv->snr_real_addr<<1);
			if(ret) {
				dev_err(dev, "max96712 set link %d snr_proxy_addr failed %d\n", i, ret);
				err = ret;
				continue;
			}
		}
	}
	mutex_unlock(&priv->lock);
	return err;
}

static int __max96712_set_pipe(struct device *dev, u8 link_id, u8 pipe_id, 
				u8 data_type1, u8 data_type2, u8 src_vc_id, u8 dst_vc_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int i, err;
	u8 mapping2csi, mappings_en = 0x0F;

	struct max_reg_pair map_pipe_control[] = {
		/* Enable 4 mappings for Pipe X */
		{MAX96712_TX11_PIPE_X_EN_ADDR,   0x0F}, //0x90B
		/* Map data_type1 on vc_id */
		{MAX96712_PIPE_X_SRC_0_MAP_ADDR, 0x1E}, //0x90D
		{MAX96712_PIPE_X_DST_0_MAP_ADDR, 0x1E},
		/* Map frame_start on vc_id */
		{MAX96712_PIPE_X_SRC_1_MAP_ADDR, 0x00}, //0x90F
		{MAX96712_PIPE_X_DST_1_MAP_ADDR, 0x00},
		/* Map frame end on vc_id */
		{MAX96712_PIPE_X_SRC_2_MAP_ADDR, 0x01}, //0x911
		{MAX96712_PIPE_X_DST_2_MAP_ADDR, 0x01},
		/* Map data_type2 on vc_id */
		{MAX96712_PIPE_X_SRC_3_MAP_ADDR, 0x12}, //0x913
		{MAX96712_PIPE_X_DST_3_MAP_ADDR, 0x12},
		/* All mappings to PHY1 (master for port A) */
		{MAX96712_TX45_PIPE_X_DST_CTRL_ADDR, 0x55}, //0x92D
		/* Disable “Heartbeat” Mode, I's use for DSI */
		{0x0100, 0x23}, //0x23, SEQ_MISS_EN=0, LINE_CRC_EN=0, DIS_PKT_DET=1
		{0x0106, 0x0A}, //LIM_HEART
	};

	for (i = 0; i < 10; i++)
		map_pipe_control[i].addr += 0x40 * pipe_id;
	for (; i < 12; i++)
		map_pipe_control[i].addr += (pipe_id < 5) ? (0x12 * pipe_id) : (0x12 * pipe_id + 6);

	/* 2x4: pipes 0–3 stay on PHY1 (0x55), pipes 4–7 on PHY2 (0xAA).
	 * The pipe number is the brick, not the link letter.
	 */
	if (priv->csi_mode == MAX96712_CSI_MODE_2X4)
		mapping2csi = (pipe_id >= 4) ? 0xAA : 0x55;
	else
		mapping2csi = 0x55 * link_id;

	if (data_type2 == 0) {
		mapping2csi &= 0x3f;
		mappings_en = 0x07;
	}
	dev_info(dev, "pipe%u link%u map2csi=0x%02x en=0x%02x\n",
		 pipe_id, link_id, mapping2csi, mappings_en);

	map_pipe_control[0].val = mappings_en;
	map_pipe_control[1].val = (src_vc_id << 6) | data_type1;
	map_pipe_control[2].val = (dst_vc_id << 6) | data_type1;
	map_pipe_control[3].val = (src_vc_id << 6) | 0x00;
	map_pipe_control[4].val = (dst_vc_id << 6) | 0x00;
	map_pipe_control[5].val = (src_vc_id << 6) | 0x01;
	map_pipe_control[6].val = (dst_vc_id << 6) | 0x01;
	map_pipe_control[7].val = (src_vc_id << 6) | data_type2;
	map_pipe_control[8].val = (dst_vc_id << 6) | data_type2;
	map_pipe_control[9].val = mapping2csi;

	dev_info(dev, "set pipe start\n");

	err = max96712_set_registers(dev, map_pipe_control, ARRAY_SIZE(map_pipe_control));

	dev_info(dev, "set pipe %s!\n", err ? "failed" : "success");

	return err;
}

/*
   link_id: 0~3 -> deser link A ~ D
   pipe_id: 0~7 -> deser pipe
   seri_pipe_id: 0~3 ->seri pipe
*/
int max96712_link_pipe_bind(struct device *dev, u8 link_id, u8 pipe_id, u8 seri_pipe_id)
{
#if 1
	struct max96712 *priv = dev_get_drvdata(dev);
	const u8 pipe_sel_tb[4] = {
		MAX96712_PIPE_SEL_01_ADDR,
		MAX96712_PIPE_SEL_23_ADDR,
		MAX96712_PIPE_SEL_45_ADDR,
		MAX96712_PIPE_SEL_67_ADDR
	};
	int err;
	u8 addr, val, temp;

	dev_info(dev, "%s bind pipe, deser link=%d, deser id=%d, seri id=%d\n", __func__, link_id, pipe_id, seri_pipe_id);

	addr = pipe_sel_tb[pipe_id/2];

	mutex_lock(&priv->lock);

	err = max96712_read_reg(dev, addr, &val);
	if(err) {
		dev_err(dev, "%s read reg failed, 0x%04x\n", __func__, addr);
		mutex_unlock(&priv->lock);
		return -1;
	}

	temp = (link_id<<2) | seri_pipe_id;
	if (pipe_id & 1) {
		val = (val & 0x0f) | (temp<<4);
	} else {
		val = (val & 0xf0) | temp;
	}

	err = max96712_write_reg(dev, addr, val);
	if(err == 0)
		dev_info(dev, "%s bind pipe success\n", __func__);

	dev_info(dev, "%s oneshot reset all link\n", __func__);
	//max96712_write_reg(dev, MAX96712_LINK_RESET_ADDR, 0x0f); //0x18, 0x0f -> all link oneshot reset
	msleep(100);

	/*
	 * RMW 0xF4: only OR this pipe bit. Do NOT OR priv->pipes_map —
	 * that map reserves Depth+Color before both STREAMON; ORing it
	 * enables an empty sibling on the shared CSI and wedges VI
	 * (LI23 timeout / uncorr_err sticky). Never write 0xFF here.
	 * Re-assert 0x8A0 FORCE_CSI (0x84) only when mismatched — rewriting
	 * shared CSI mode every STREAMON can glitch LI23 on the same brick.
	 *
	 * freeze_pipe=1: mapping/bind still run, but 0xF4 is owned by the
	 * boot nail (CSI off, one write). Do not OR a bit here.
	 */
	if (freeze_pipe) {
		dev_info(dev, "%s freeze_pipe: skip PIPE_EN pipe%u\n",
			 __func__, pipe_id);
	} else {
		u8 pe = 0, csi_mode = 0;

		(void)max96712_read_reg(dev, MAX96712_PIPE_EN_ADDR, &pe);
		{
			u8 nxt = pe | (u8)(1u << pipe_id);

			if (nxt != pe)
				max96712_write_reg(dev, MAX96712_PIPE_EN_ADDR, nxt);
			pe = nxt;
		}
		if (!max96712_read_reg(dev, MAX96712_DST_CSI_MODE_ADDR, &csi_mode) &&
		    csi_mode != MAX96712_CSI_MODE_2X4) {
			max96712_write_reg(dev, MAX96712_DST_CSI_MODE_ADDR,
					   MAX96712_CSI_MODE_2X4);
			csi_mode = MAX96712_CSI_MODE_2X4;
		}
		dev_info(dev, "%s PIPE_EN=0x%02x (pipe%u) FORCE_CSI=0x%02x\n",
			 __func__, pe, pipe_id,
			 csi_mode ? csi_mode : MAX96712_CSI_MODE_2X4);
	}

	mutex_unlock(&priv->lock);

	return err;
#else
	return 0;
#endif
}
EXPORT_SYMBOL(max96712_link_pipe_bind);

/*
 * OR/clear one 0xF4 bit only while CSI output is off (0x040B bit1 clear).
 * Tegra is not receiving, so the pipe-mask change is not a live packet edit.
 */
int max96712_set_pipe_en(struct device *dev, u8 pipe_id, int enable)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	u8 csi = 0, pe = 0, nxt;
	int err = 0;

	if (pipe_id >= MAX96712_MAX_PIPES)
		return -EINVAL;

	mutex_lock(&priv->lock);
	err = max96712_read_reg(dev, 0x040B, &csi);
	if (err) {
		mutex_unlock(&priv->lock);
		return err;
	}
	if (csi & 0x02) {
		dev_err(dev, "%s: CSI output on (040B=0x%02x), refuse F4 pipe%u\n",
			__func__, csi, pipe_id);
		mutex_unlock(&priv->lock);
		return -EBUSY;
	}
	err = max96712_read_reg(dev, MAX96712_PIPE_EN_ADDR, &pe);
	if (err) {
		mutex_unlock(&priv->lock);
		return err;
	}
	nxt = enable ? (pe | (u8)(1u << pipe_id)) : (pe & (u8)~(1u << pipe_id));
	if (nxt != pe)
		err = max96712_write_reg(dev, MAX96712_PIPE_EN_ADDR, nxt);
	dev_info(dev, "%s pipe%u %s F4 0x%02x -> 0x%02x (CSI off)\n",
		 __func__, pipe_id, enable ? "on" : "off", pe, nxt);
	mutex_unlock(&priv->lock);
	return err;
}
EXPORT_SYMBOL(max96712_set_pipe_en);

int max96712_set_pipe(struct device *dev, u8 link_id, u8 pipe_id,
		     u8 data_type1, u8 data_type2, u8 src_vc_id, u8 dst_vc_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;

	dev_info(dev, "%s: link_id=%d, pipe_id=%d, dt1=0x%02x, dt2=0x%02x, src_vc=%d, dst_vc=%d\n",
		__func__, link_id, pipe_id, data_type1, data_type2, src_vc_id, dst_vc_id);

	// u8 pipe_lock = 0;

	if (pipe_id > (MAX96712_MAX_PIPES - 1)) {
		dev_err(dev, "%s, input pipe_id: %d exceed max96712 max pipes\n", __func__, pipe_id);
		return -EINVAL;
	}

	dev_info(dev, "%s pipe_id:%d, dt1:%u, dt2:%u, src_vc:%u, dst_vc:%u\n",
		__func__, pipe_id, data_type1, data_type2, src_vc_id, dst_vc_id);

	mutex_lock(&priv->lock);

	err = __max96712_set_pipe(dev, link_id, pipe_id, data_type1, data_type2, src_vc_id, dst_vc_id);

	mutex_unlock(&priv->lock);

	/* Bind GMSL stream ID (src_vc), not CSI dst VC — camera always
	 * sends Depth/Color as stream 0/1 even when CSI VC is remapped. */
	err |= max96712_link_pipe_bind(dev, link_id, pipe_id, src_vc_id);

	return err;
}
EXPORT_SYMBOL(max96712_set_pipe);

int max96712_init_settings(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;
	struct max_reg_pair map_pipe_opt[8];
	int n_pipe = 0;

	struct max_reg_pair map_phy_opt_2x4[] = 
	{
		/* MIPI D-PHY Config */
		{MAX96712_DST_CSI_MODE_ADDR, (MAX96712_CSI_MODE_2X4)}, //0x8A0
		{MAX96712_LANE_MAP1_ADDR, 0xE4}, //0x8A3, Default 4x2 lane mapping
		{MAX96712_LANE_MAP2_ADDR, 0xE4}, //0x8A4, Default 4x2 lane mapping

		/* 4 lanes on port A,  0x40 -> 2 lanes, 0xC0 -> 4 lanes */
		// {MAX96712_LANE_CTRL0_ADDR, 0xC0}, //0x90A, MIPI PHY0
		{MAX96712_LANE_CTRL1_ADDR, 0xC0}, //0x94A, MIPI PHY1, as Master controller for A 4lane
		{MAX96712_LANE_CTRL2_ADDR, 0xC0}, //0x98A, MIPI PHY2, as Master controller for B 4lane
		// {MAX96712_LANE_CTRL3_ADDR, 0xC0}, //0x9CA, MIPI PHY3

		/* Put DPLL for ctrl 1 and 2 in reset (config_soft_rst_n = 0) before changing MIPI lane rates */
		// {0x1C00, 0xF4}, //PHY0
		{0x1D00, 0xF4}, //PHY1
		{0x1E00, 0xF4}, //PHY2
		// {0x1F00, 0xF4}, //PHY3

		/* 1500Mbps/lane on port A */
		// {MAX96712_PHY0_CLK_ADDR, 0x2F}, //0x415, MIPI PHY0
		{MAX96712_PHY1_CLK_ADDR, 0x2F}, //0x418, MIPI PHY1, this
		{MAX96712_PHY2_CLK_ADDR, 0x2F}, //0x41B, MIPI PHY2, this
		// {MAX96712_PHY3_CLK_ADDR, 0x2F}, //0x41E, MIPI PHY3

		/* Release DPLL reset (config_soft_rst_n = 1) */
		// {0x1C00, 0xF5}, //PHY0
		{0x1D00, 0xF5}, //PHY1
		{0x1E00, 0xF5}, //PHY2
		// {0x1F00, 0xF5}, //PHY3

		/* Do not un-double 8bpp (Un-double 8bpp data) */
		//{0x0414, 0xF0}, //Pipe0~3, Process BPP = 8 as 16-bit color
		//{0x0417, 0xF0}, //Enable 8-bit write alternate map to RAMs for pipeline X~U
		//{0x0434, 0xF0}, //Pipe4~7, Process BPP = 8 as 16-bit color
		//{0x0437, 0xF0}, //Enable 8-bit write alternate map to RAMs for pipeline X~U
	
		/* 0x02: ALT_MEM_MAP8, 0x10: ALT2_MEM_MAP8 */
		// {0x0933, 0x10}, //MIPI TX0
		{0x0973, 0x10}, //0x10, MIPI TX1
		{0x09B3, 0x10}, //0x10, MIPI TX2
		// {0x09F3, 0x10}, //MIPI TX3

		{MAX96712_PWDN_PHYS_ADDR, 0xF0}, //0x8A2
		{0x40B, 0x02},  // (CSI_OUT_EN): CSI output enabled
	};
	struct max_reg_pair map_phy_opt_4x2[] = {
		/* MIPI D-PHY Config */
		{MAX96712_DST_CSI_MODE_ADDR, MAX96712_CSI_MODE_4X2}, //0x8A0
		{MAX96712_LANE_MAP1_ADDR, 0x44}, //0x8A3, Default 4x2 lane mapping
		{MAX96712_LANE_MAP2_ADDR, 0x44}, //0x8A4, Default 4x2 lane mapping

		/* 4 lanes on port A,  0x40 -> 2 lanes, 0xC0 -> 4 lanes */
		{MAX96712_LANE_CTRL0_ADDR, 0x40}, //0x90A, MIPI PHY0
		{MAX96712_LANE_CTRL1_ADDR, 0x40}, //0x94A, MIPI PHY1, as Master controller for A 4lane
		{MAX96712_LANE_CTRL2_ADDR, 0x40}, //0x98A, MIPI PHY2, as Master controller for B 4lane
		{MAX96712_LANE_CTRL3_ADDR, 0x40}, //0x9CA, MIPI PHY3

		/* Put DPLL for ctrl 1 and 2 in reset (config_soft_rst_n = 0) before changing MIPI lane rates */
		{0x1C00, 0xF4}, //PHY0
		{0x1D00, 0xF4}, //PHY1
		{0x1E00, 0xF4}, //PHY2
		{0x1F00, 0xF4}, //PHY3

		/* 1500Mbps/lane on port A */
		{MAX96712_PHY0_CLK_ADDR, 0x2F}, //0x415, MIPI PHY0
		{MAX96712_PHY1_CLK_ADDR, 0x2F}, //0x418, MIPI PHY1, this
		{MAX96712_PHY2_CLK_ADDR, 0x2F}, //0x41B, MIPI PHY2, this
		{MAX96712_PHY3_CLK_ADDR, 0x2F}, //0x41E, MIPI PHY3

		/* Release DPLL reset (config_soft_rst_n = 1) */
		{0x1C00, 0xF5}, //PHY0
		{0x1D00, 0xF5}, //PHY1
		{0x1E00, 0xF5}, //PHY2
		{0x1F00, 0xF5}, //PHY3

		/* Do not un-double 8bpp (Un-double 8bpp data) */
		// {0x0414, 0xF0}, //Pipe0~3, Process BPP = 8 as 16-bit color
		// {0x0417, 0xF0}, //Enable 8-bit write alternate map to RAMs for pipeline X~U
		// {0x0434, 0xF0}, //Pipe4~7, Process BPP = 8 as 16-bit color
		// {0x0437, 0xF0}, //Enable 8-bit write alternate map to RAMs for pipeline X~U
	
		/* 0x02: ALT_MEM_MAP8, 0x10: ALT2_MEM_MAP8 */
		{0x0933, 0x10}, //MIPI TX0
		{0x0973, 0x10}, //0x10, MIPI TX1
		{0x09B3, 0x10}, //0x10, MIPI TX2
		{0x09F3, 0x10}, //MIPI TX3

		{MAX96712_PWDN_PHYS_ADDR, 0xF0}, //0x8A2, 0xF4
		{0x40B, 0x02},  // (CSI_OUT_EN): CSI output enabled
	};

	if (priv->i2c_dead) {
		dev_warn(dev, "%s: deser NACK, skip PHY\n", __func__);
		return -EREMOTEIO;
	}

	/*
	 * OrbbecViewer path: PIPE_SEL for claimed links stays in-driver
	 * (g300 STREAMON → set_pipe → link_pipe_bind). Mix seat only
	 * programs claimed links; generic LI23 pipes stay for userspace Init.
	 * Full-Orbbec: legacy A..D s0/s1 map (0x10/0x54/0x98/0xDC).
	 */
	if (priv->claim_mask & 0x01)
		map_pipe_opt[n_pipe++] =
			(struct max_reg_pair){ MAX96712_PIPE_SEL_01_ADDR, 0x10 };
	if (priv->claim_mask & 0x02)
		map_pipe_opt[n_pipe++] =
			(struct max_reg_pair){ MAX96712_PIPE_SEL_23_ADDR, 0x54 };
	if (priv->claim_mask & 0x04)
		map_pipe_opt[n_pipe++] =
			(struct max_reg_pair){ MAX96712_PIPE_SEL_45_ADDR, 0x98 };
	if (priv->claim_mask & 0x08)
		map_pipe_opt[n_pipe++] =
			(struct max_reg_pair){ MAX96712_PIPE_SEL_67_ADDR, 0xDC };
	/*
	 * F4 (PIPE_EN): full-Orbbec (claim_mask=0x0f) may clear once at
	 * init; Viewer STREAMON then RMW-ORs its pipes.
	 * Mix seats MUST NOT write F4=0 — that wipes userspace generic
	 * pipes (e.g. LI23@pipe0) on every probe/rebind and leaves VI with
	 * VIDEO_LOCK but no CSI (F4=0x00). Generic bits stay until
	 * cam_link / UI OR them; Orbbec bits come from link_pipe_bind.
	 * Never write 0xFF here (empty pipes + sticky 0xFC poison CTL1).
	 */
	if ((priv->claim_mask & 0x0f) == 0x0f)
		map_pipe_opt[n_pipe++] =
			(struct max_reg_pair){ MAX96712_PIPE_EN_ADDR, 0x00 };




	dev_info(dev, "%s: csi_mode=%d claim_mask=0x%02x\n",
		 __func__, priv->csi_mode, priv->claim_mask);

	mutex_lock(&priv->lock);

	if (n_pipe > 0)
		err |= max96712_set_registers(dev, map_pipe_opt, n_pipe);

	/*
	 * 四路都是奥比时保持原表。混插只写本路所在 CSI 口的 PHY，
	 * 不写邻路 pipe 的 0x0933/0x0973/0x09B3/0x09F3。
	 * 混插 0x040B 收成 0x82（bit7|bit1），清掉 bit6，避免停在 0x42/0xC2。
	 */
	if ((priv->claim_mask & 0x0f) == 0x0f) {
		if (priv->csi_mode == MAX96712_CSI_MODE_2X4)
			err |= max96712_set_registers(dev, map_phy_opt_2x4,
						     ARRAY_SIZE(map_phy_opt_2x4));
		else
			err |= max96712_set_registers(dev, map_phy_opt_4x2,
						     ARRAY_SIZE(map_phy_opt_4x2));
	} else {
		struct max_reg_pair *phy = (priv->csi_mode == MAX96712_CSI_MODE_2X4)
			? map_phy_opt_2x4 : map_phy_opt_4x2;
		u16 nphy = (priv->csi_mode == MAX96712_CSI_MODE_2X4)
			? ARRAY_SIZE(map_phy_opt_2x4) : ARRAY_SIZE(map_phy_opt_4x2);
		struct max_reg_pair kept[32];
		u16 i, n = 0;
		u8 csi = 0;

		for (i = 0; i < nphy && n < ARRAY_SIZE(kept); i++) {
			u16 addr = phy[i].addr;

			if (addr == 0x040B || addr == 0x0933 || addr == 0x0973 ||
			    addr == 0x09B3 || addr == 0x09F3)
				continue;
			/* Link A/B → port A；Link C/D → port B。没接奥比的口不写。 */
			if (!(priv->claim_mask & 0x03) &&
			    (addr == 0x090A || addr == 0x094A ||
			     addr == 0x1C00 || addr == 0x1D00 ||
			     addr == 0x0415 || addr == 0x0418))
				continue;
			if (!(priv->claim_mask & 0x0C) &&
			    (addr == 0x098A || addr == 0x09CA ||
			     addr == 0x1E00 || addr == 0x1F00 ||
			     addr == 0x041B || addr == 0x041E))
				continue;
			kept[n++] = phy[i];
		}
		if (n)
			err |= max96712_set_registers(dev, kept, n);
		if (!max96712_read_reg(dev, 0x040B, &csi))
			err |= max96712_write_reg(dev, 0x040B,
						  (u8)((csi | 0x82) & ~0x40));
		dev_info(dev, "%s mix PHY %u regs, 0x040B=0x82 (was 0x%02x)\n",
			 __func__, n, csi);
	}

	mutex_unlock(&priv->lock);

	if (err == 0)
		dev_info(dev, "%s done\n", __func__);
	else
		dev_err(dev, "%s failed, err %d\n", __func__, err);

	return err;
}
EXPORT_SYMBOL(max96712_init_settings);

int max96712_init_tx_gpio(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;

	struct max_reg_pair map_fsync_trigger[] = {
		/* MFP2 fsync out */
		/* Set Internal FSYNC off, GPIO is used for FSYNC, type = GMSL2 */
		{0x04A0, 0x08},
		{0x04AF, 0x9F},
		/* Config MAX96712/722 MFP2 to receive external FSYNC signal for each link */
		{0x0306, 0x83}, // RES_CFG[7]: 0->40K, 1->1M; GPIO_RX_EN[2]; GPIO_TX_EN[1], GPIO_OUT[4]; GPIO_IN[3]; GPIO_OUT_DIS[0]: 1->disable
		/* 混插只写 claim 里的 link。奥比出图值是 TX_ID=2：
		 * Link A 0xA2，B/C/D 0x22。LI23 的 0x0307=0x20 由用户态写，这里不覆盖。
		 * SER MFP6 0x02D2=0x02 收 ID 2。 */
		{0x0307, 0xA2},
		{0x033D, 0x22},
		{0x0374, 0x22},
		{0x03AA, 0x22},
	};
#if 0
	struct max_reg_pair map_pps_trigger[] = {
		/* MFP9 pps, TX */
		{0x031C, 0x83}, // RES_CFG[7]: 0->40K, 1->1M; GPIO_RX_EN[2]; GPIO_TX_EN[1], GPIO_OUT[4]; GPIO_IN[3]; 
		{0x031D, 0x1D}, // PULL_UPDN_SEL[7:6]: 0->no pullup, 1->Pullup, 2->Pulldown; OUT_TYPE[5]: 1->Push-pull, 0->Open-drain; GPIO_TX_ID[4:0]
		{0x0354, 0x3D},
		{0x038A, 0x3D},
		{0x03C1, 0x3D},
	};
#endif

	dev_info(dev, "%s: fsync_mfp_x=%d, pps_mfp_x=%d, claim_mask=0x%02x\n",
		__func__, priv->fsync_mfp_x, priv->pps_mfp_x, priv->claim_mask);

	dev_info(dev, "%s start\n", __func__);

	mutex_lock(&priv->lock);

	map_fsync_trigger[2].addr = 0x300 + priv->fsync_mfp_x * 3 + priv->fsync_mfp_x / 5;
	map_fsync_trigger[3].addr = map_fsync_trigger[2].addr + 1;
	map_fsync_trigger[4].addr = 0x337 + priv->fsync_mfp_x * 3 + (priv->fsync_mfp_x + 2) / 5;
	map_fsync_trigger[5].addr = 0x36D + priv->fsync_mfp_x * 3 + (priv->fsync_mfp_x + 4) / 5;
	map_fsync_trigger[6].addr = 0x3A4 + priv->fsync_mfp_x * 3 + (priv->fsync_mfp_x + 1) / 5;
	/*
	 * 表序：0/1 整芯片 FSYNC(0x04A0/0x04AF)，2/3 link A(0x0306/0x0307)，
	 * 4/5/6 link B/C/D TX_ID。
	 *
	 * 混插只 claim Link B(0x02) 时旧逻辑只写 1 个 TX_ID，跳过 0x04A0/0x04AF
	 * 与 0x0306 → 奥比 HW Trigger / Secondary-Synced（prop 1038）被固件拒
	 * (err5)。NA100 全量写这些后写入成功。
	 *
	 * 修复：只要有 Orbbec claim，就写芯片级 FSYNC + MFP2 使能(0x0306)；
	 * Link A 的 0x0307 仍仅在 claim A 时写，避免盖掉 LI23 用户态的 0x20。
	 */
	{
		struct max_reg_pair wr[7];
		u8 claim = priv->claim_mask & 0x0f;
		int n = 0;

		if (!claim)
			claim = 0x0f;
		/* Chip-level: GPIO as FSYNC source (needed for Orbbec sync modes). */
		wr[n++] = map_fsync_trigger[0];
		wr[n++] = map_fsync_trigger[1];
		/* Shared MFP2 pad enable; do not touch per-link A TX_ID unless claimed. */
		wr[n++] = map_fsync_trigger[2];
		if (claim & 0x01)
			wr[n++] = map_fsync_trigger[3];
		if (claim & 0x02)
			wr[n++] = map_fsync_trigger[4];
		if (claim & 0x04)
			wr[n++] = map_fsync_trigger[5];
		if (claim & 0x08)
			wr[n++] = map_fsync_trigger[6];
		dev_info(dev, "%s claim 0x%02x, %d regs\n", __func__, claim, n);
		if (n)
			err |= max96712_set_registers(dev, wr, n);
	}

#if 0
	// PPS Trigger
	map_pps_trigger[0].addr = 0x300 + priv->pps_mfp_x * 3 + priv->fsync_mfp_x / 5;
	map_pps_trigger[1].addr = map_pps_trigger[0].addr + 1;
	map_pps_trigger[2].addr = 0x337 + priv->pps_mfp_x * 3 + (priv->fsync_mfp_x + 2) / 5;
	map_pps_trigger[3].addr = 0x36D + priv->pps_mfp_x * 3 + (priv->fsync_mfp_x + 4) / 5;
	map_pps_trigger[4].addr = 0x3A4 + priv->pps_mfp_x * 3 + (priv->fsync_mfp_x + 1) / 5;
	err |= max96712_set_registers(dev, map_pps_trigger, ARRAY_SIZE(map_pps_trigger));
#endif

	mutex_unlock(&priv->lock);

	if (err == 0)
		dev_info(dev, "%s done\n", __func__);
	else
		dev_err(dev, "%s failed, err %d\n", __func__, err);

	return err;
}
EXPORT_SYMBOL(max96712_init_tx_gpio);

int max96712_reset_dev(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret;

	dev_info(dev, "%s\n", __func__);

	/* 混插不能整芯片复位，否则邻路 pipe 和已经改址的串行器一起被清掉。 */
	if ((priv->claim_mask & 0x0f) != 0x0f) {
		dev_info(dev, "%s skipped (mix claim 0x%02x, no full-chip reset)\n",
			 __func__, priv->claim_mask);
		return 0;
	}

	mutex_lock(&priv->lock);
	ret = max96712_write_reg(dev, MAX96712_PWR1_RESET_ALL_ADDR, 0x40); //reset all
	if(ret)
		dev_err(dev, "reset deseri chip failed, %d\n", ret);
	mutex_unlock(&priv->lock);

	msleep(100); /* delay to settle reset */

	return ret;
}
EXPORT_SYMBOL(max96712_reset_dev);

int max96712_get_link_state(struct device *dev, u8 link_id, int *value)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int ret;

	dev_info(dev, "%s: link_id=%d\n", __func__, link_id);

	mutex_lock(&priv->lock);
	ret = max96712_read_link_lock(dev, link_id);
	if(ret >= 0)
		*value = ret;
	mutex_unlock(&priv->lock);

	dev_info(dev, "%s, %d\n", __func__, ret);

	return ret;
}
EXPORT_SYMBOL(max96712_get_link_state);


int max96712_get_available_pipe_id(struct device *dev, int dst_vc_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int pipe_id = -1;

	/* Caller passes precomputed pipe index: (link/2)*4 + csi_vc */
	dev_info(dev, "%s: pipe_req=%d\n", __func__, dst_vc_id);

	if (dst_vc_id < 0 || dst_vc_id >= MAX96712_MAX_PIPES) {
		dev_err(dev, "%s: pipe_req %d out of range (0..%d)\n",
			__func__, dst_vc_id, MAX96712_MAX_PIPES - 1);
		return -1;
	}

	mutex_lock(&priv->lock);

	if (!(priv->pipes_map & (1 << dst_vc_id))) {
		priv->pipes_map |= (1 << dst_vc_id);
		pipe_id = dst_vc_id;
	}

	mutex_unlock(&priv->lock);

	dev_info(dev, "request pipe id -> %d (map=0x%02x)\n", pipe_id, priv->pipes_map);

	return pipe_id;
}
EXPORT_SYMBOL(max96712_get_available_pipe_id);

int max96712_release_pipe(struct device *dev, u8 link_id, u8 pipe_id)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	dev_info(dev, "%s: link_id=%d, pipe_id=%d\n", __func__, link_id, pipe_id);

	if (link_id >= MAX96712_MAX_LINKS || pipe_id >= MAX96712_MAX_PIPES)
		return -EINVAL;

	mutex_lock(&priv->lock);

	/* Do not oneshot-reset the whole link: Depth+Color share a link. */
	priv->pipes_map &= ~(1u << pipe_id);
	/*
	 * Clear only this Orbbec pipe bit in 0xF4. Keep every other bit
	 * (userspace LI23/generic and remaining Orbbec). Do not replace the
	 * register with pipes_map alone — that drops generic pipes when
	 * pipes_map is empty after the last Orbbec STREAMOFF.
	 */
	{
		u8 cur = 0;

		(void)max96712_read_reg(dev, MAX96712_PIPE_EN_ADDR, &cur);
		max96712_write_reg(dev, MAX96712_PIPE_EN_ADDR,
				   (u8)(cur & ~(1u << pipe_id)));
	}

	mutex_unlock(&priv->lock);

	dev_info(dev, "release pipe id, map=0x%02x\n", priv->pipes_map);

	return 0;
}
EXPORT_SYMBOL(max96712_release_pipe);

int max96712_reset_oneshot(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);
	int err = 0;
	/*
	 * 只 oneshot 奥比占用且已经改址的 link。
	 * 以前 remapped 为 0 时退回 0x0F，会把 LI23 那一路一起复位。
	 */
	u8 claim = priv->claim_mask & 0x0f;
	u8 mask;

	if (!claim)
		claim = 0x0f;
	mask = (priv->links_remapped ? priv->links_remapped : claim) & claim;

	dev_info(dev, "%s mask=0x%02x\n", __func__, mask);

	mutex_lock(&priv->lock);

	err = max96712_write_reg(dev, MAX96712_LINK_RESET_ADDR, mask);
	msleep(100);

	mutex_unlock(&priv->lock);

	return err;
}
EXPORT_SYMBOL(max96712_reset_oneshot);

static int max96712_stats_show(struct seq_file *s, void *data)
{
	return 0;
}

static int max96712_debugfs_open(struct inode *inode, struct file *file)
{
	return single_open(file, max96712_stats_show, inode->i_private);
}

static ssize_t max96712_debugfs_write(struct file *s,
				const char __user *user_buf,
				size_t count, loff_t *ppos)
{
	struct max96712 *priv = ((struct seq_file *)s->private_data)->private;
	struct i2c_client *i2c_client = priv->i2c_client;

	char buf[255];
	int buf_size;
	// u8 val = 0;

	if (!user_buf || count <= 1)
		return -EFAULT;

	memset(buf, 0, sizeof(buf));
	buf_size = min(count, sizeof(buf) - 1);
	if (copy_from_user(buf, user_buf, buf_size))
		return -EFAULT;

	if (buf[0] == 'd') {
		dev_info(&i2c_client->dev, "%s, set daymode\n", __func__);
		// max96712_read_reg(&i2c_client->dev, 0x0010, &val);
		return count;
	}

	if (buf[0] == 'n') {
		dev_info(&i2c_client->dev, "%s, set nightmode\n", __func__);
		return count;
	}

	return count;
}


static const struct file_operations max96712_debugfs_fops = {
	.open = max96712_debugfs_open,
	.read = seq_read,
	.write = max96712_debugfs_write,
	.llseek = seq_lseek,
	.release = single_release,
};

int max96712_power_on(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	dev_info(dev, "%s: reset_gpio=%d\n", __func__, priv->reset_gpio);

	if (priv->reset_gpio > 0) {

		gpio_direction_output(priv->reset_gpio, 1);

		gpio_set_value_cansleep(priv->reset_gpio, 0);
		usleep_range(30, 50);
		gpio_set_value_cansleep(priv->reset_gpio, 1);

		msleep(100);
		dev_info(dev, "%s\n", __func__);
	}

	return 0;
}
EXPORT_SYMBOL(max96712_power_on);

void max96712_power_off(struct device *dev)
{
	struct max96712 *priv = dev_get_drvdata(dev);

	dev_info(dev, "%s: reset_gpio=%d\n", __func__, priv->reset_gpio);

	if (priv->reset_gpio > 0) {
		gpio_set_value_cansleep(priv->reset_gpio, 0);
		dev_info(dev, "%s\n", __func__);
	}
}
EXPORT_SYMBOL(max96712_power_off);

static int max96712_debugfs_init(const char *dir_name,
				struct dentry **d_entry,
				struct dentry **f_entry,
				struct max96712 *priv)
{
	struct dentry  *dp, *fp;
	char dev_name[20];
	struct i2c_client *i2c_client = priv->i2c_client;
	int err = 0;

	err = snprintf(dev_name, sizeof(dev_name), "max96712_%d", priv->index);
	if (err < 0)
		return -EINVAL;

	dp = debugfs_create_dir(dev_name, NULL);
	if (dp == NULL) {
		dev_err(&i2c_client->dev, "%s: debugfs create dir failed\n", __func__);
		return -ENOMEM;
	}

	fp = debugfs_create_file("max96712", 0644, dp, priv, &max96712_debugfs_fops);
	if (!fp) {
		dev_err(&i2c_client->dev, "%s: debugfs create file failed\n", __func__);
		debugfs_remove_recursive(dp);
		return -ENOMEM;
	}

	if (d_entry)
		*d_entry = dp;
	if (f_entry)
		*f_entry = fp;

	return 0;
}

static const struct of_device_id max96712_of_match[] = {
	{ .compatible = "maxim,obc_max96712", },
	{ },
};
MODULE_DEVICE_TABLE(of, max96712_of_match);

static int max96712_parse_dt(struct max96712 *priv, struct i2c_client *client)
{
	struct device_node *node = client->dev.of_node;
	const struct of_device_id *match;
	const char *str_value;
	int value, err = 0;

	if (!node)
		return -EINVAL;

	match = of_match_device(max96712_of_match, &client->dev);
	if (!match) {
		dev_err(&client->dev, "Failed to find matching dt id\n");
		return -EFAULT;
	}

	err = of_property_read_u32(node, "index", &value);
	if (err)
		dev_err(&client->dev, "index not found\n");

	if(value >= 0 && value < 4)
		priv->index = value;
	else
		priv->index = 0;
	dev_dbg(&client->dev, "%s: index %d\n", __func__, priv->index);

	err = of_property_read_string(node, "csi-mode", &str_value);
	if (err < 0) {
		dev_err(&client->dev, "csi-mode property not found\n");
		return err;
	}

	if (!strcmp(str_value, "2x4")) {
		priv->csi_mode = MAX96712_CSI_MODE_2X4;
	} else if (!strcmp(str_value, "4x2")) {
		priv->csi_mode = MAX96712_CSI_MODE_4X2;
	} else {
		dev_err(&client->dev, "invalid csi mode\n");
		return -EINVAL;
	}

	err = of_property_read_u32(node, "seri-addr", &value);
	if (err)
		dev_err(&client->dev, "seri-addr not found\n");
	priv->seri_start_addr = value;

	err = of_property_read_u32(node, "proxy-addr", &value);
	if (err)
		dev_err(&client->dev, "proxy-addr not found\n");
	priv->snr_proxy_addr = value;

	err = of_property_read_u32(node, "real-addr", &value);
	if (err)
		dev_err(&client->dev, "real-addr not found\n");
	priv->snr_real_addr = value;

	priv->deser_addr = client->addr;
	err = of_property_read_u32(node, "fsync_mfp_index", &value);
	if (err < 0) {
		priv->fsync_mfp_x = 2;
		dev_err(&client->dev, "No fsync_mfp_index info\n");
	} else {
		priv->fsync_mfp_x = value;
	}

	err = of_property_read_u32(node, "pps_mfp_index", &value);
	if (err < 0) {
		priv->pps_mfp_x = 9;
		dev_err(&client->dev, "No pps_mfp_index info\n");
	} else {
		priv->pps_mfp_x = value;
	}

	priv->reset_gpio = of_get_named_gpio(node, "reset-gpios", 0);
	if (priv->reset_gpio < 0)
		dev_err(&client->dev, "reset-gpios not found %d\n", err);

	if (of_get_property(node, "vdd_supply_1v2", NULL)) {
		priv->vdd_supply_1v2 = 1;
	} else {
		priv->vdd_supply_1v2 = 0;
	}

	/*
	 * link_mask: which GMSL links this driver may remap / proxy / power.
	 * Missing → 0x0F (legacy all-Orbbec). Mix seats set only Orbbec bits.
	 */
	err = of_property_read_u32(node, "link_mask", &value);
	if (err || (value & 0x0F) == 0)
		priv->claim_mask = 0x0F;
	else
		priv->claim_mask = (u8)(value & 0x0F);
	dev_info(&client->dev, "%s: claim_mask=0x%02x\n", __func__, priv->claim_mask);

	/*
	 * gmsl-mode = "gmsl1" / "gmsl2" on this DES node.
	 * Absent: a partial link_mask is a mix seat and stays GMSL1;
	 * link_mask 0x0F keeps the old all-link GMSL2 value 0xFF.
	 */
	err = of_property_read_string(node, "gmsl-mode", &str_value);
	if (!err && !strcmp(str_value, "gmsl1"))
		priv->gmsl2 = 0;
	else if (!err && !strcmp(str_value, "gmsl2"))
		priv->gmsl2 = 1;
	else if ((priv->claim_mask & 0x0f) != 0x0f)
		priv->gmsl2 = 0;
	else
		priv->gmsl2 = 1;
	dev_info(&client->dev, "%s: gmsl-mode %s\n", __func__,
		 priv->gmsl2 ? "gmsl2" : "gmsl1");

	return 0;
}

static struct regmap_config max96712_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.cache_type = REGCACHE_NONE, // REGCACHE_RBTREE,
};

#if defined(NV_I2C_DRIVER_STRUCT_PROBE_WITHOUT_I2C_DEVICE_ID_ARG) /* Linux 6.3 */
static int max96712_probe(struct i2c_client *client)
#else
static int max96712_probe(struct i2c_client *client, const struct i2c_device_id *id)
#endif
{
	struct max96712 *priv;
	int err = 0;

	dev_info(&client->dev, "%s: enter\n", __func__);

	priv = devm_kzalloc(&client->dev, sizeof(*priv), GFP_KERNEL);
	priv->i2c_client = client;
	priv->claim_mask = 0x0F; /* until DT link_mask is parsed */
	priv->regmap = devm_regmap_init_i2c(priv->i2c_client, &max96712_regmap_config);
	if (IS_ERR(priv->regmap)) {
		dev_err(&client->dev, "regmap init i2c failed: %ld\n", PTR_ERR(priv->regmap));
		return -ENODEV;
	}
	dev_set_drvdata(&client->dev, priv);

	err = max96712_parse_dt(priv, client);   //parse devicetree
	if (err) {
		dev_err(&client->dev, "parse devicetree error, %d\n", err);
		return -EFAULT;
	}

	mutex_init(&priv->lock);
	mutex_init(&priv->refresh_lock);

	max96712_power_off(&client->dev);
	msleep(400);
	err = max96712_power_on(&client->dev);
	if (err) {
		dev_err(&client->dev, "power on failed, %d\n", err);
		return err;
	}
	msleep(200);

	err = max96712_debugfs_init(NULL, NULL, NULL, priv);
	if (err)
		return err;

	/* Serializer i2c address remapping (0 cameras at boot is OK; g300 refreshes). */
	err = max96712_seri_i2c_addr_trans(&client->dev);
	if (err)
		dev_warn(&client->dev, "Serializer i2c address change: %d (will refresh later)\n", err);

	err = max96712_init_settings(&client->dev);
	if (err) {
		dev_err(&client->dev, "max96712 init settings failed, %d\n", err);
		return 0;
	}

	/* Proxy already applied per-link inside refresh_links for remapped SERs. */
	err = max96712_set_snr_proxy_addr(&client->dev);
	if (err)
		dev_warn(&client->dev, "max96712 set_snr_proxy_addr: %d\n", err);

	/*
	 * 0x02D6=0x10 会把奥比模组关掉，GMSL 随即掉锁，之后 0x49 不再应答。
	 * 混插只跳过这一步。四路都是奥比时仍按原表关 sensor。
	 */
	if ((priv->claim_mask & 0x0f) == 0x0f) {
		err = max96712_set_all_links_sensor_off(&client->dev);
		if (err)
			dev_warn(&client->dev,
				 "max96712_set_all_links_sensor_off: %d\n", err);
	}

	dev_info(&client->dev, "%s: success (links_map=0x%02x remapped=0x%02x)\n",
		 __func__, priv->links_map, priv->links_remapped);

	/* Cameras may lock a few seconds after DES power — refresh for g300 defer. */
	INIT_DELAYED_WORK(&priv->late_refresh_work, max96712_late_refresh_workfn);
	schedule_delayed_work(&priv->late_refresh_work, msecs_to_jiffies(4000));

	return 0;
}

#if defined(NV_I2C_DRIVER_STRUCT_REMOVE_RETURN_TYPE_INT) /* Linux 6.1 */
static int max96712_remove(struct i2c_client *client)
#else
static void max96712_remove(struct i2c_client *client)
#endif
{
	struct max96712 *priv;

	if (client != NULL) {
		priv = dev_get_drvdata(&client->dev);
		cancel_delayed_work_sync(&priv->late_refresh_work);
		mutex_destroy(&priv->refresh_lock);
		mutex_destroy(&priv->lock);
		//i2c_unregister_device(client);
		client = NULL;
	}
#if defined(NV_I2C_DRIVER_STRUCT_REMOVE_RETURN_TYPE_INT) /* Linux 6.1 */
	return 0;
#endif
}

static const struct i2c_device_id max96712_id[] = {
	{ "obc_max96712", 0 },
	{ },
};
MODULE_DEVICE_TABLE(i2c, max96712_id);

static struct i2c_driver max96712_i2c_driver = {
	.driver = {
		.owner = THIS_MODULE,
		.name = "obc_max96712",
		.of_match_table = of_match_ptr(max96712_of_match),
	},
	.probe = max96712_probe,
	.remove = max96712_remove,
	.id_table = max96712_id,
};

module_i2c_driver(max96712_i2c_driver);

MODULE_DESCRIPTION("IO Expander driver max96712");
MODULE_AUTHOR("NVIDIA Corporation");
module_param(freeze_pipe, int, 0644);
MODULE_PARM_DESC(freeze_pipe, "1: link_pipe_bind skips 0xF4 pipe enable");

MODULE_LICENSE("GPL v2");
