/*
 * cam_gmsl.c - cam_gmsl sensor driver
 *
 * Copyright (c) 2018-2022, NVIDIA CORPORATION.  All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
//#define DEBUG

#include <nvidia/conftest.h>

#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/gpio.h>
#include <linux/module.h>

#include <linux/seq_file.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>

#include <media/max9295.h>
#include <media/max9296.h>

#include <media/tegracam_core.h>
#include "cam_gmsl_mode_li23_tbls.h"

#define CHANNEL_N 13
#define MAX_RADIAL_COEFFICIENTS         6
#define MAX_TANGENTIAL_COEFFICIENTS     2
#define MAX_FISHEYE_COEFFICIENTS        6

#define CAM_GMSL_MIN_GAIN         (1)
#define CAM_GMSL_MAX_GAIN         (8)
#define CAM_GMSL_MAX_GAIN_REG     (0x40)
#define CAM_GMSL_DEFAULT_FRAME_LENGTH    (1224)
#define CAM_GMSL_COARSE_TIME_SHS1_ADDR    0x3012
#define CAM_GMSL_ANALOG_GAIN    0x3060

const struct of_device_id cam_gmsl_of_match[] = {
	{.compatible = "nvidia,gmsl_li23",},
	{ },
};
MODULE_DEVICE_TABLE(of, cam_gmsl_of_match);

static const u32 ctrl_cid_list[] = {
	TEGRA_CAMERA_CID_GAIN,
	TEGRA_CAMERA_CID_EXPOSURE,
	TEGRA_CAMERA_CID_FRAME_RATE,
	TEGRA_CAMERA_CID_HDR_EN,
	TEGRA_CAMERA_CID_SENSOR_MODE_ID,
};

// Coefficients as per distortion model (wide FOV) being used
typedef struct
{
	// Radial coefficients count
	u32 coeff_count;
	// Radial coefficients
	float k[MAX_FISHEYE_COEFFICIENTS];
	// 0 -> equidistant, 1 -> equisolid, 2 -> orthographic, 3 -> stereographic
	u32 mapping_type;
} fisheye_lens_distortion_coeff;

// Coefficients as per distortion model being used
typedef struct
{
	// Radial coefficients count
	u32 radial_coeff_count;
	// Radial coefficients
	float k[MAX_RADIAL_COEFFICIENTS];
	// Tangential coefficients count
	u32 tangential_coeff_count;
	// Tangential coefficients
	float p[MAX_TANGENTIAL_COEFFICIENTS];
} polynomial_lens_distortion_coeff;

/*
 * Stereo Eeprom Data
 */
typedef struct
{
	// Width and height of image in pixels
	u32 width, height;
	// Focal length in pixels
	float fx, fy;
	float skew;
	// Principal point (optical center) in pixels
	float cx, cy;
	/*
	 * Structure for distortion coefficients as per the model being used
	 * 0: pinhole, assuming polynomial distortion
	 * 1: fisheye, assuming fisheye distortion)
	 * 2: ocam (omini-directional)
	 */
	u32 distortion_type;
	union distortion_coefficients {
		polynomial_lens_distortion_coeff poly;
		fisheye_lens_distortion_coeff fisheye;
	} dist_coeff;
} camera_intrinsics;

/*
 * Extrinsic parameters shared by camera and IMU.
 * All rotation + translation with respect to the same reference point
 */
typedef struct
{
	/*
	 * Rotation parameter expressed in Rodrigues notation
	 * angle = sqrt(rx^2+ry^2+rz^2)
	 * unit axis = [rx,ry,rz]/angle
	 */
	float rx, ry, rz;
	// Translation parameter from one camera to another parameter
	float tx, ty, tz;
} camera_extrinsics;

typedef struct
{
	// 3D vector to add to accelerometer readings
	float linear_acceleration_bias[3];
	// 3D vector to add to gyroscope readings
	float angular_velocity_bias[3];
	// gravity acceleration
	float gravity_acceleration[3];
	// Extrinsic structure for IMU device
	camera_extrinsics extr;
} imu_params;

struct cam_gmsl {
	struct i2c_client	*i2c_client;
	const struct i2c_device_id *id;
	struct v4l2_subdev	*subdev;
	u32	frame_length;
	struct camera_common_data	*s_data;
	struct tegracam_device		*tc_dev;
	struct camera_common_sensor_ops sensor_ops;
	struct camera_common_frmfmt frmfmt;
	int fps;
	u32 	dser_ser_init;
	int cam_powen_gpio;
	int dser_reset_gpio;
};

static const struct regmap_config sensor_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.cache_type = REGCACHE_RBTREE,
};


static int cam_gmsl_read_reg(struct cam_gmsl *priv,
		u8 slave_addr, u16 addr, u8 *val)
{
	struct camera_common_data *s_data = priv->s_data;
	struct i2c_client *i2c_client = priv->i2c_client;
	struct device *dev = s_data->dev;
	int err;
	u32 reg_val = 0;
	int addr_bak;

	addr_bak = i2c_client->addr;

	i2c_client->addr = slave_addr;
	err = regmap_read(s_data->regmap, addr, &reg_val);
	*val = reg_val & 0xFF;
	if (err)
	{
		dev_err(dev, "%s:i2c read failed, addr:0x%02x, reg:0x%04x = 0x%02x\n",
				__func__, slave_addr, addr, *val);
		i2c_client->addr = addr_bak;
	}
	else
	{
		dev_dbg(dev, "%s:i2c read success, addr:0x%02x, reg:0x%04x = 0x%02x\n",
				__func__, slave_addr, addr, *val);
		i2c_client->addr = addr_bak;
		return 0;
	}

	return err;
}

static int cam_gmsl_write_reg(struct cam_gmsl *priv,
		u8 slave_addr, u16 addr, u8 val);

/*
 * Mix DES @0x29: OR/clear only this sensor's pipe bit in 0x00F4.
 * Nail pipe0 DST 0x092D only when mismatched. Never touch 0x040B/0x0415/
 * 0x08A0 here — shared CSI/PHY must stay frozen while Orbbec streams.
 */
static void cam_gmsl_des_f4_pipe(struct cam_gmsl *priv, int enable)
{
	struct device *dev = priv->s_data ? priv->s_data->dev : &priv->i2c_client->dev;
	u8 pe = 0;
	u8 dst = 0;
	u8 bit = 0x01; /* LI23 Link A / pipe0 default */
	int err;

	err = cam_gmsl_read_reg(priv, 0x29, 0x00F4, &pe);
	if (err) {
		dev_warn(dev, "%s: read F4 failed (%d)\n", __func__, err);
		return;
	}
	{
		u8 nxt = enable ? (u8)(pe | bit) : (u8)(pe & (u8)~bit);

		if (nxt != pe)
			(void)cam_gmsl_write_reg(priv, 0x29, 0x00F4, nxt);
		pe = nxt;
	}
	if (enable && !cam_gmsl_read_reg(priv, 0x29, 0x092D, &dst) && dst != 0x15)
		(void)cam_gmsl_write_reg(priv, 0x29, 0x092D, 0x15);
	dev_info(dev, "%s: F4=0x%02x bit=0x%02x enable=%d\n",
		 __func__, pe, bit, enable ? 1 : 0);
}

static int cam_gmsl_write_reg(struct cam_gmsl *priv,
		u8 slave_addr, u16 addr, u8 val)
{
	struct camera_common_data *s_data = priv->s_data;
	struct i2c_client *i2c_client = priv->i2c_client;
	struct device *dev = s_data->dev;
	int err;
	int addr_bak;

	addr_bak = i2c_client->addr;

	i2c_client->addr = slave_addr;
	err = regmap_write(s_data->regmap, addr, val);
	if (err)
	{
		dev_dbg(dev, "%s:i2c write failed, addr:0x%02x, reg:0x%04x = 0x%02x\n",
				__func__, slave_addr, addr, val);
		i2c_client->addr = addr_bak;
	}
	else
	{
		dev_dbg(dev, "%s:i2c write success, addr:0x%02x, reg:0x%04x = 0x%02x\n",
				__func__, slave_addr, addr, val);
		i2c_client->addr = addr_bak;
		return 0;
	}

	return err;
}

static int cam_gmsl_write_table(struct cam_gmsl *priv,
		const struct index_reg_8 table[])
{
	struct tegracam_device *tc_dev = priv->tc_dev;
	struct device *dev = tc_dev->dev;
	int i = 0;
	int ret = 0;
	int retry = 0;

	dev_dbg(dev, "%s++\n", __func__);
	while (table[i].source != 0x00)
	{
		if (table[i].source == 0x06)
		{
			if (table[i].addr == CAM_GMSL_TABLE_WAIT_MS)
			{
				dev_dbg(dev, "%s: sleep %d\n", __func__, table[i].val);
				msleep(table[i].val);
				i++;
				continue;
			}
		}
		else
		{
			retry = 0;
retry_serdes:
			ret = cam_gmsl_write_reg(priv, table[i].source/2, table[i].addr, (u8)table[i].val);
			if (ret && (table[i].addr != 0x0000))
			{
				retry--;
				if (retry > 0) {
					dev_warn(dev, "cam_gmsl_write_reg: try %d\n", retry);
					msleep(4);
					goto retry_serdes;
				}
			}
		}
		i++;
	}
	return 0;
}

static int cam_gmsl_power_on(struct camera_common_data *s_data)
{
	int err = 0;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	struct device *dev = s_data->dev;

	dev_dbg(dev, "%s: power on\n", __func__);
	if (pdata && pdata->power_on) {
		err = pdata->power_on(pw);
		if (err)
			dev_err(dev, "%s failed.\n", __func__);
		else
			pw->state = SWITCH_ON;
		return err;
	}

	usleep_range(10000, 20000);
	pw->state = SWITCH_ON;

	return 0;
}

static int cam_gmsl_power_off(struct camera_common_data *s_data)
{
	int err = 0;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	struct device *dev = s_data->dev;

	dev_dbg(dev, "%s:\n", __func__);
	if (pdata && pdata->power_off) {
		err = pdata->power_off(pw);
		if (!err)
			goto power_off_done;
		else
			dev_err(dev, "%s failed.\n", __func__);
		return err;
	}

power_off_done:
	pw->state = SWITCH_OFF;

	return 0;
}

static int cam_gmsl_power_get(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct camera_common_data *s_data = tc_dev->s_data;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	const char *mclk_name;
	const char *parentclk_name;
	struct clk *parent;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	mclk_name = pdata->mclk_name ?
		pdata->mclk_name : "cam_mclk1";
	pw->mclk = devm_clk_get(dev, mclk_name);
	if (IS_ERR(pw->mclk)) {
		dev_err(dev, "unable to get clock %s\n", mclk_name);
		return PTR_ERR(pw->mclk);
	}

	parentclk_name = pdata->parentclk_name;
	if (parentclk_name) {
		parent = devm_clk_get(dev, parentclk_name);
		if (IS_ERR(parent)) {
			dev_err(dev, "unable to get parent clcok %s",
					parentclk_name);
		} else
			clk_set_parent(pw->mclk, parent);
	}

	pw->state = SWITCH_OFF;

	return err;
}

static int cam_gmsl_power_put(struct tegracam_device *tc_dev)
{
	struct camera_common_data *s_data = tc_dev->s_data;
	struct camera_common_power_rail *pw = s_data->power;

	if (unlikely(!pw))
		return -EFAULT;

	return 0;
}

static int cam_gmsl_set_group_hold(struct tegracam_device *tc_dev, bool val)
{
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static int cam_gmsl_set_gain(struct tegracam_device *tc_dev, s64 val)
{
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static int cam_gmsl_set_frame_rate(struct tegracam_device *tc_dev, s64 val)
{
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static int cam_gmsl_set_exposure(struct tegracam_device *tc_dev, s64 val)
{
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static struct tegracam_ctrl_ops cam_gmsl_ctrl_ops = {
	.numctrls = ARRAY_SIZE(ctrl_cid_list),
	.ctrl_cid_list = ctrl_cid_list,
	.set_gain = cam_gmsl_set_gain,
	.set_exposure = cam_gmsl_set_exposure,
	.set_frame_rate = cam_gmsl_set_frame_rate,
	.set_group_hold = cam_gmsl_set_group_hold,
};

static struct camera_common_pdata *cam_gmsl_parse_dt(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct device_node *node = dev->of_node;
	struct camera_common_pdata *board_priv_pdata;
	const struct of_device_id *match;
	int err;

	if (!node)
		return NULL;

	dev_dbg(dev, "%s++\n", __func__);
	match = of_match_device(cam_gmsl_of_match, dev);
	if (!match) {
		dev_err(dev, "Failed to find matching dt id\n");
		return NULL;
	}

	board_priv_pdata = devm_kzalloc(dev, sizeof(*board_priv_pdata), GFP_KERNEL);

	err = of_property_read_string(node, "mclk",
			&board_priv_pdata->mclk_name);
	if (err)
		dev_err(dev, "mclk not in DT\n");

	return board_priv_pdata;
}

static int cam_gmsl_set_mode(struct tegracam_device *tc_dev)
{
//	struct cam_gmsl *priv = (struct cam_gmsl *)tegracam_get_privdata(tc_dev);
	struct camera_common_data *s_data = tc_dev->s_data;
	struct device *dev = tc_dev->dev;
	const struct of_device_id *match;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	match = of_match_device(cam_gmsl_of_match, dev);
	if (!match) {
		dev_err(dev, "Failed to find matching dt id\n");
		return -EINVAL;
	}

	dev_dbg(dev, "%s: mode index:%d\n", __func__,s_data->mode_prop_idx);
//	err = cam_gmsl_write_table(priv, mode_table[s_data->mode_prop_idx]);
	if (err)
		return err;

	return 0;
}

static int cam_gmsl_start_streaming(struct tegracam_device *tc_dev)
{
	struct cam_gmsl *priv = (struct cam_gmsl *)tegracam_get_privdata(tc_dev);
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	/* OR F4 before VI waits on an empty pipe (mix with Orbbec). */
	cam_gmsl_des_f4_pipe(priv, 1);
	err = cam_gmsl_write_table(priv, mode_table[CAM_GMSL_MODE_START_STREAM]);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		cam_gmsl_des_f4_pipe(priv, 0);
		return err;
	}

	return 0;
}

static int cam_gmsl_stop_streaming(struct tegracam_device *tc_dev)
{
	struct cam_gmsl *priv = (struct cam_gmsl *)tegracam_get_privdata(tc_dev);
	struct device *dev = tc_dev->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	err = cam_gmsl_write_table(priv, mode_table[CAM_GMSL_MODE_STOP_STREAM]);
	cam_gmsl_des_f4_pipe(priv, 0);
	if (err) {
		dev_err(dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static const struct camera_common_sensor_ops cam_gmsl_common_ops = {
	.numfrmfmts = ARRAY_SIZE(cam_gmsl_frmfmt),
	.frmfmt_table = cam_gmsl_frmfmt,
	.power_on = cam_gmsl_power_on,
	.power_off = cam_gmsl_power_off,
	.parse_dt = cam_gmsl_parse_dt,
	.power_get = cam_gmsl_power_get,
	.power_put = cam_gmsl_power_put,
	.set_mode = cam_gmsl_set_mode,
	.start_streaming = cam_gmsl_start_streaming,
	.stop_streaming = cam_gmsl_stop_streaming,
};

static int cam_gmsl_open(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	struct i2c_client *client = v4l2_get_subdevdata(sd);
	int err = 0;

	dev_dbg(&client->dev, "%s:\n", __func__);
	if (err) {
		dev_err(&client->dev, "%s: error\n", __func__);
		return err;
	}

	return 0;
}

static const struct v4l2_subdev_internal_ops cam_gmsl_subdev_internal_ops = {
	.open = cam_gmsl_open,
};

static int cam_gmsl_board_setup(struct cam_gmsl *priv)
{
	struct camera_common_data *s_data = priv->s_data;
	struct device *dev = s_data->dev;
	int err = 0;

	dev_dbg(dev, "%s++\n", __func__);
	err = camera_common_mclk_enable(s_data);
	if (err) {
		dev_err(dev, "Error %d turning on mclk\n", err);
		goto error;
	}

	err = cam_gmsl_power_on(s_data);
	if (err) {
		dev_err(dev, "Error %d during power on sensor\n", err);
		goto error;
	}

	return 0;
error:
	cam_gmsl_power_off(s_data);
	camera_common_mclk_disable(s_data);
	return err;
}

static int cam_gmsl_select_fmt_by_dt(struct cam_gmsl *priv, struct device_node *node)
{
	struct device *dev = &priv->i2c_client->dev;
	const char *v4l2_frmfmt;
	int fps, width, height;

	if (of_property_read_string(node, "v4l2_frmfmt", &v4l2_frmfmt)) {
		dev_info(dev, "%s: no v4l2_frmfmt in dt, keep default frmfmt\n", __func__);
		return 0;
	}

	if (sscanf(v4l2_frmfmt, "cam_gmsl_%dfps_%dx%d_frmfmt", &fps, &width, &height) == 3) {
		priv->fps = fps;
		priv->frmfmt.size.width = width;
		priv->frmfmt.size.height = height;
		priv->frmfmt.framerates = &priv->fps;
		priv->frmfmt.num_framerates = 1;
		priv->frmfmt.hdr_en = 0;
		priv->frmfmt.mode = CAM_GMSL_MODE_Dser_Ser;

		priv->sensor_ops.frmfmt_table = &priv->frmfmt;
		priv->sensor_ops.numfrmfmts = 1;

		dev_info(dev, "%s: use frmfmt %dx%d@%dfps\n", __func__, width, height, fps);
		return 0;
	}

	dev_warn(dev, "%s: unknown v4l2_frmfmt=%s, keep default frmfmt\n", __func__, v4l2_frmfmt);
	return 0;
}

#if defined(NV_I2C_DRIVER_STRUCT_PROBE_WITHOUT_I2C_DEVICE_ID_ARG) /* Linux 6.3 */
static int cam_gmsl_probe(struct i2c_client *client)
#else
static int cam_gmsl_probe(struct i2c_client *client,
		const struct i2c_device_id *id)
#endif
{
	struct device *dev = &client->dev;
	struct device_node *node = dev->of_node;
	struct tegracam_device *tc_dev;
	struct cam_gmsl *priv;
	int err;
//	u8 link;

	dev_info(dev, "probing v4l2 sensor.\n");

	if (!IS_ENABLED(CONFIG_OF) || !node)
		return -EINVAL;

	priv = devm_kzalloc(dev, sizeof(struct cam_gmsl), GFP_KERNEL);
	if (!priv) {
		dev_err(dev, "unable to allocate memory!\n");
		return -ENOMEM;
	}
	tc_dev = devm_kzalloc(dev,
			sizeof(struct tegracam_device), GFP_KERNEL);
	if (!tc_dev)
		return -ENOMEM;

	priv->i2c_client = tc_dev->client = client;
	tc_dev->dev = dev;
	strncpy(tc_dev->name, "cam_gmsl", sizeof(tc_dev->name));
	tc_dev->dev_regmap_config = &sensor_regmap_config;

	memcpy(&priv->sensor_ops, &cam_gmsl_common_ops, sizeof(priv->sensor_ops));
	cam_gmsl_select_fmt_by_dt(priv, node);
	tc_dev->sensor_ops = &priv->sensor_ops;

	tc_dev->v4l2sd_internal_ops = &cam_gmsl_subdev_internal_ops;
	tc_dev->tcctrl_ops = &cam_gmsl_ctrl_ops;

	err = tegracam_device_register(tc_dev);
	if (err) {
		dev_err(dev, "tegra camera driver registration failed\n");
		return err;
	}
	priv->tc_dev = tc_dev;
	priv->s_data = tc_dev->s_data;
	priv->subdev = &tc_dev->s_data->subdev;
	tegracam_set_privdata(tc_dev, (void *)priv);

	err = cam_gmsl_board_setup(priv);
	if (err) {
		dev_err(dev, "board setup failed\n");
		return err;
	}

	err = tegracam_v4l2subdev_register(tc_dev, true);
	if (err) {
		dev_err(dev, "tegra camera subdev registration failed\n");
		return err;
	}
/*
	err = of_property_read_u32(node, "dser-ser-init", &priv->dser_ser_init);
	if (priv->dser_ser_init)
	{
		//camera reset
		priv->cam_powen_gpio = of_get_named_gpio(node, "cam-powen-gpio", 0);
		dev_dbg(dev, "cam-powen-gpio = %d\n", priv->cam_powen_gpio);

		devm_gpio_request(priv->cam_powen_gpio, "cam-powen-gpio");
		gpio_direction_output(priv->cam_powen_gpio, 0);
		usleep_range(500000, 1000000);
		gpio_direction_output(priv->cam_powen_gpio, 1);

		//dser reset
		priv->dser_reset_gpio = of_get_named_gpio(node, "dser-reset-gpio", 0);
		dev_dbg(dev, "dser-reset-gpio = %d\n", priv->dser_reset_gpio);

		devm_gpio_request(priv->dser_reset_gpio, "dser-reset-gpio");
		gpio_direction_output(priv->dser_reset_gpio, 1);
		usleep_range(500000, 1000000);
		gpio_direction_output(priv->dser_reset_gpio, 0);

		msleep(500);
		cam_gmsl_write_table(priv, mode_table[CAM_GMSL_MODE_Dser_Ser]);
	}

	// MAX96712 GMSL2 link lock
	cam_gmsl_read_reg(priv, 0x29, 0x1A, &link);
	dev_dbg(&client->dev,"link = 0x%x\n", link);
	if (!(link & 0x8))
		dev_err(&client->dev,"Detect CAM_GMSL Error\n");
	else
		dev_info(&client->dev, "Detected CAM_GMSL sensor\n");
*/

	dev_info(&client->dev, "Probe is successful!\n");
	return 0;
}

#if defined(NV_I2C_DRIVER_STRUCT_REMOVE_RETURN_TYPE_INT) /* Linux 6.1 */
static int cam_gmsl_remove(struct i2c_client *client)
#else
static void cam_gmsl_remove(struct i2c_client *client)
#endif
{
	struct camera_common_data *s_data = to_camera_common_data(&client->dev);
	struct cam_gmsl *priv = (struct cam_gmsl *)s_data->priv;

	tegracam_v4l2subdev_unregister(priv->tc_dev);
	tegracam_device_unregister(priv->tc_dev);

	dev_info(&client->dev, "%s\n", __func__);
#if defined(NV_I2C_DRIVER_STRUCT_REMOVE_RETURN_TYPE_INT) /* Linux 6.1 */
	return 0;
#endif
}


static struct i2c_driver cam_gmsl_i2c_driver = {
	.driver = {
		/* Keep short: tegra querycap "vi-output, <sd->name>" must fit card[32]. */
		.name = "gmsl_li23",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(cam_gmsl_of_match),
	},
	.probe = cam_gmsl_probe,
	.remove = cam_gmsl_remove,
};

module_i2c_driver(cam_gmsl_i2c_driver);

MODULE_DESCRIPTION("Media Controller driver for CAM_GMSL");
MODULE_AUTHOR("zhang");
MODULE_LICENSE("GPL v2");
