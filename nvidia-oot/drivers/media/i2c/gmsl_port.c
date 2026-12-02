/*
 * gmsl_port.c - Generic GMSL VI/NVCSI placeholder (NT100 imx185-style)
 *
 * Binds DT sensor nodes and registers /dev/videoN via tegracam.
 * Does NOT program DES/SER/ISP — userspace (libgeaccam / yuv_cam) owns SerDes.
 *
 * Compatible: "nvidia,gmsl_port"
 */
// SPDX-License-Identifier: GPL-2.0-only

#include <nvidia/conftest.h>

#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/string.h>

#include <media/tegracam_core.h>

#define GMSL_PORT_MODE_1920X1200 0
#define GMSL_PORT_MODE_1920X1536 1
#define GMSL_PORT_MODE_1280X801  2
#define GMSL_PORT_MODE_1920X1920 3
#define GMSL_PORT_MODE_1280X721  4	/* M1 / nu4k RGB565 */

static const struct of_device_id gmsl_port_of_match[] = {
	{ .compatible = "nvidia,gmsl_port", },
	{ },
};
MODULE_DEVICE_TABLE(of, gmsl_port_of_match);

static const u32 gmsl_port_ctrl_cid_list[] = {
	TEGRA_CAMERA_CID_GAIN,
	TEGRA_CAMERA_CID_EXPOSURE,
	TEGRA_CAMERA_CID_FRAME_RATE,
	TEGRA_CAMERA_CID_SENSOR_MODE_ID,
};

struct gmsl_port {
	struct i2c_client *i2c_client;
	struct v4l2_subdev *subdev;
	struct camera_common_data *s_data;
	struct tegracam_device *tc_dev;
	struct camera_common_frmfmt frmfmt;
	struct camera_common_sensor_ops sensor_ops;
	int fps;
	u32 def_addr;	/* DT def-addr (debug only; no register access here) */
};

static const struct regmap_config gmsl_port_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.cache_type = REGCACHE_RBTREE,
};

/*
 * Multi geometry for mixed cameras on one flex DT:
 *   mode0 / sensor_mode=0 → AR0234 1920x1200
 *   mode1 / sensor_mode=1 → LH-SF/SL-3M 1920x1536
 *   mode2 / sensor_mode=2 → LI23 1280x801
 *   mode3 / sensor_mode=3 → AVS115D 1920x1920
 *   mode4 / sensor_mode=4 → M1 / nu4k 1280x721 RGB565
 * DT modeN active_w/h must match. Do not collapse via v4l2_frmfmt.
 */
/* AR0234 SPE / gmsl_freq_cfg needs 60; keep 30 for LH-SF / LI23 modes that run slower */
static const int gmsl_port_30_60fps[] = { 30, 60 };

static const struct camera_common_frmfmt gmsl_port_default_frmfmt[] = {
	{
		{ 1920, 1200 },
		gmsl_port_30_60fps,
		2,
		0,
		GMSL_PORT_MODE_1920X1200,
	},
	{
		{ 1920, 1536 },
		gmsl_port_30_60fps,
		2,
		1,
		GMSL_PORT_MODE_1920X1536,
	},
	{
		{ 1280, 801 },
		gmsl_port_30_60fps,
		2,
		0,
		GMSL_PORT_MODE_1280X801,
	},
	{
		{ 1920, 1920 },
		gmsl_port_30_60fps,
		2,
		0,
		GMSL_PORT_MODE_1920X1920,
	},
	{
		{ 1280, 721 },
		gmsl_port_30_60fps,
		2,
		0,
		GMSL_PORT_MODE_1280X721,
	},
};

static int gmsl_port_power_on(struct camera_common_data *s_data)
{
	struct camera_common_power_rail *pw = s_data->power;

	usleep_range(1000, 2000);
	pw->state = SWITCH_ON;
	return 0;
}

static int gmsl_port_power_off(struct camera_common_data *s_data)
{
	struct camera_common_power_rail *pw = s_data->power;

	pw->state = SWITCH_OFF;
	return 0;
}

static int gmsl_port_power_get(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct camera_common_data *s_data = tc_dev->s_data;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	const char *mclk_name;
	const char *parentclk_name;
	struct clk *parent;

	mclk_name = (pdata && pdata->mclk_name) ? pdata->mclk_name : "cam_mclk1";
	pw->mclk = devm_clk_get(dev, mclk_name);
	if (IS_ERR(pw->mclk)) {
		dev_err(dev, "unable to get clock %s\n", mclk_name);
		return PTR_ERR(pw->mclk);
	}

	parentclk_name = pdata ? pdata->parentclk_name : NULL;
	if (parentclk_name) {
		parent = devm_clk_get(dev, parentclk_name);
		if (!IS_ERR(parent))
			clk_set_parent(pw->mclk, parent);
	}

	pw->state = SWITCH_OFF;
	return 0;
}

static int gmsl_port_power_put(struct tegracam_device *tc_dev)
{
	return 0;
}

static int gmsl_port_set_group_hold(struct tegracam_device *tc_dev, bool val)
{
	return 0;
}

static int gmsl_port_set_gain(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static int gmsl_port_set_frame_rate(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static int gmsl_port_set_exposure(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static struct tegracam_ctrl_ops gmsl_port_ctrl_ops = {
	.numctrls = ARRAY_SIZE(gmsl_port_ctrl_cid_list),
	.ctrl_cid_list = gmsl_port_ctrl_cid_list,
	.set_gain = gmsl_port_set_gain,
	.set_exposure = gmsl_port_set_exposure,
	.set_frame_rate = gmsl_port_set_frame_rate,
	.set_group_hold = gmsl_port_set_group_hold,
};

static struct camera_common_pdata *gmsl_port_parse_dt(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct device_node *node = dev->of_node;
	struct camera_common_pdata *pdata;
	const struct of_device_id *match;
	int err;

	if (!node)
		return NULL;

	match = of_match_device(gmsl_port_of_match, dev);
	if (!match) {
		dev_err(dev, "Failed to find matching dt id\n");
		return NULL;
	}

	pdata = devm_kzalloc(dev, sizeof(*pdata), GFP_KERNEL);
	if (!pdata)
		return NULL;

	err = of_property_read_string(node, "mclk", &pdata->mclk_name);
	if (err)
		dev_dbg(dev, "mclk not in DT\n");

	return pdata;
}

static int gmsl_port_set_mode(struct tegracam_device *tc_dev)
{
	/* Geometry comes from DT modes; SerDes/format owned by userspace */
	dev_dbg(tc_dev->dev, "%s: mode_prop_idx=%d\n",
		__func__, tc_dev->s_data->mode_prop_idx);
	return 0;
}

/*
 * Deliberately register-free.
 *
 * All SerDes/ISP register writes belong to the userspace adaptation tool
 * (libgeaccam).  Do NOT poke AP1302 stream control (0x601a) here.
 *
 * Writing 0x601a=0x0180 in stop_streaming parks the AP1302: a later
 * STREAMON only writes 0x0380 (or even 0x0140->0x0380) and the ISP never
 * resumes MIPI output until the whole chain is re-initialised and the ISP
 * firmware reloaded.  That is exactly the "AR0234 stereo video0 reads 0
 * bytes after the preview was stopped" symptom.
 *
 * The userspace init already stops every configured ISP (0x601a=0x0180)
 * before resetting the DES / reloading firmware, so the kernel side must
 * stay a pure V4L2 placeholder.
 */
static int gmsl_port_start_streaming(struct tegracam_device *tc_dev)
{
	dev_dbg(tc_dev->dev, "%s: placeholder noop (userspace SerDes)\n",
		__func__);
	return 0;
}

static int gmsl_port_stop_streaming(struct tegracam_device *tc_dev)
{
	dev_dbg(tc_dev->dev, "%s: placeholder noop (userspace SerDes)\n",
		__func__);
	return 0;
}

static const struct camera_common_sensor_ops gmsl_port_common_ops = {
	.numfrmfmts = ARRAY_SIZE(gmsl_port_default_frmfmt),
	.frmfmt_table = gmsl_port_default_frmfmt,
	.power_on = gmsl_port_power_on,
	.power_off = gmsl_port_power_off,
	.parse_dt = gmsl_port_parse_dt,
	.power_get = gmsl_port_power_get,
	.power_put = gmsl_port_power_put,
	.set_mode = gmsl_port_set_mode,
	.start_streaming = gmsl_port_start_streaming,
	.stop_streaming = gmsl_port_stop_streaming,
};

static int gmsl_port_open(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	return 0;
}

static const struct v4l2_subdev_internal_ops gmsl_port_subdev_internal_ops = {
	.open = gmsl_port_open,
};

static int gmsl_port_select_fmt_by_dt(struct gmsl_port *priv,
				     struct device_node *node)
{
	struct device *dev = &priv->i2c_client->dev;
	const char *v4l2_frmfmt;

	/*
	 * Keep multi frmfmt table (1200 + 1536 + 801). Ignoring v4l2_frmfmt
	 * prevents one geometry from breaking other camera types on the same board.
	 */
	if (!of_property_read_string(node, "v4l2_frmfmt", &v4l2_frmfmt))
		dev_info(dev, "%s: ignore v4l2_frmfmt=%s (multi mode table)\n",
			 __func__, v4l2_frmfmt);
	return 0;
}

static int gmsl_port_board_setup(struct gmsl_port *priv)
{
	struct camera_common_data *s_data = priv->s_data;
	struct device *dev = s_data->dev;
	int err;

	err = camera_common_mclk_enable(s_data);
	if (err) {
		dev_err(dev, "Error %d turning on mclk\n", err);
		return err;
	}

	err = gmsl_port_power_on(s_data);
	if (err) {
		camera_common_mclk_disable(s_data);
		dev_err(dev, "Error %d during power on\n", err);
		return err;
	}

	return 0;
}

static int gmsl_port_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct device_node *node = dev->of_node;
	struct tegracam_device *tc_dev;
	struct gmsl_port *priv;
	int err;

	dev_info(dev, "gmsl_port: probing placeholder (userspace SerDes)\n");

	if (!IS_ENABLED(CONFIG_OF) || !node)
		return -EINVAL;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	tc_dev = devm_kzalloc(dev, sizeof(*tc_dev), GFP_KERNEL);
	if (!tc_dev)
		return -ENOMEM;

	priv->i2c_client = tc_dev->client = client;
	tc_dev->dev = dev;
	strscpy(tc_dev->name, "gmsl_port", sizeof(tc_dev->name));
	tc_dev->dev_regmap_config = &gmsl_port_regmap_config;

	/* Remote ISP address for start/stop streaming (optional). */
	if (of_property_read_u32(node, "def-addr", &priv->def_addr))
		priv->def_addr = 0;
	dev_info(dev, "gmsl_port: def-addr=0x%02x\n", priv->def_addr);

	memcpy(&priv->sensor_ops, &gmsl_port_common_ops, sizeof(priv->sensor_ops));
	gmsl_port_select_fmt_by_dt(priv, node);
	tc_dev->sensor_ops = &priv->sensor_ops;
	tc_dev->v4l2sd_internal_ops = &gmsl_port_subdev_internal_ops;
	tc_dev->tcctrl_ops = &gmsl_port_ctrl_ops;

	err = tegracam_device_register(tc_dev);
	if (err) {
		dev_err(dev, "tegra camera driver registration failed\n");
		return err;
	}

	priv->tc_dev = tc_dev;
	priv->s_data = tc_dev->s_data;
	priv->subdev = &tc_dev->s_data->subdev;
	tegracam_set_privdata(tc_dev, (void *)priv);

	err = gmsl_port_board_setup(priv);
	if (err) {
		dev_err(dev, "board setup failed\n");
		return err;
	}

	err = tegracam_v4l2subdev_register(tc_dev, true);
	if (err) {
		dev_err(dev, "tegra camera subdev registration failed\n");
		return err;
	}

	dev_info(dev, "gmsl_port: probe ok @0x%02x (no SerDes init)\n",
		 client->addr);
	return 0;
}

static void gmsl_port_remove(struct i2c_client *client)
{
	struct camera_common_data *s_data = to_camera_common_data(&client->dev);
	struct gmsl_port *priv = (struct gmsl_port *)s_data->priv;

	tegracam_v4l2subdev_unregister(priv->tc_dev);
	tegracam_device_unregister(priv->tc_dev);
	dev_info(&client->dev, "%s\n", __func__);
}

static struct i2c_driver gmsl_port_i2c_driver = {
	.driver = {
		.name = "gmsl_port",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(gmsl_port_of_match),
	},
	.probe = gmsl_port_probe,
	.remove = gmsl_port_remove,
};

module_i2c_driver(gmsl_port_i2c_driver);

MODULE_DESCRIPTION("Generic GMSL VI placeholder (userspace SerDes)");
MODULE_AUTHOR("Linkhou");
MODULE_LICENSE("GPL v2");
