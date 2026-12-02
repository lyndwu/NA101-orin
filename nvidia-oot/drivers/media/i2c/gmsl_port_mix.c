/*
 * gmsl_port_mix.c - Mix / flex-v2 / dynamic DT GMSL VI placeholder (single mode0)
 *
 * Binds DT sensor nodes and registers /dev/videoN via tegracam.
 * Does NOT program DES/SER/ISP — userspace (libgeaccam / yuv_cam) owns SerDes.
 *
 * Compatible: "nvidia,gmsl_port_mix"
 *
 * Paired with ~/gmsl-camera-na101 mix / flex-v2 / dynamic DT.
 * Legacy multi-mode FLEX DT + ~/test tool keeps using gmsl_port.c
 * (compatible "nvidia,gmsl_port").
 *
 * Mix / flex-v2 / dynamic DT: each node has a single mode0. Geometry comes only from
 * that mode0 (active_w/h). No multi-mode frmfmt table.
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

static const struct of_device_id gmsl_port_mix_of_match[] = {
	{ .compatible = "nvidia,gmsl_port_mix", },
	{ },
};
MODULE_DEVICE_TABLE(of, gmsl_port_mix_of_match);

static const u32 gmsl_port_mix_ctrl_cid_list[] = {
	TEGRA_CAMERA_CID_GAIN,
	TEGRA_CAMERA_CID_EXPOSURE,
	TEGRA_CAMERA_CID_FRAME_RATE,
	TEGRA_CAMERA_CID_SENSOR_MODE_ID,
};

struct gmsl_port_mix {
	struct i2c_client *i2c_client;
	struct v4l2_subdev *subdev;
	struct camera_common_data *s_data;
	struct tegracam_device *tc_dev;
	struct camera_common_frmfmt frmfmt;
	struct camera_common_sensor_ops sensor_ops;
	int framerates[2];
	int fps;
	u32 def_addr;	/* DT def-addr (debug only; no register access here) */
};

static const struct regmap_config gmsl_port_mix_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.cache_type = REGCACHE_RBTREE,
};

/* Fallback if mode0 active_w/h missing */
static const int gmsl_port_mix_default_framerates[] = { 30, 60 };

static int gmsl_port_mix_power_on(struct camera_common_data *s_data)
{
	struct camera_common_power_rail *pw = s_data->power;

	usleep_range(1000, 2000);
	pw->state = SWITCH_ON;
	return 0;
}

static int gmsl_port_mix_power_off(struct camera_common_data *s_data)
{
	struct camera_common_power_rail *pw = s_data->power;

	pw->state = SWITCH_OFF;
	return 0;
}

static int gmsl_port_mix_power_get(struct tegracam_device *tc_dev)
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

static int gmsl_port_mix_power_put(struct tegracam_device *tc_dev)
{
	return 0;
}

static int gmsl_port_mix_set_group_hold(struct tegracam_device *tc_dev, bool val)
{
	return 0;
}

static int gmsl_port_mix_set_gain(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static int gmsl_port_mix_set_frame_rate(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static int gmsl_port_mix_set_exposure(struct tegracam_device *tc_dev, s64 val)
{
	return 0;
}

static struct tegracam_ctrl_ops gmsl_port_mix_ctrl_ops = {
	.numctrls = ARRAY_SIZE(gmsl_port_mix_ctrl_cid_list),
	.ctrl_cid_list = gmsl_port_mix_ctrl_cid_list,
	.set_gain = gmsl_port_mix_set_gain,
	.set_exposure = gmsl_port_mix_set_exposure,
	.set_frame_rate = gmsl_port_mix_set_frame_rate,
	.set_group_hold = gmsl_port_mix_set_group_hold,
};

static struct camera_common_pdata *gmsl_port_mix_parse_dt(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct device_node *node = dev->of_node;
	struct camera_common_pdata *pdata;
	const struct of_device_id *match;
	int err;

	if (!node)
		return NULL;

	match = of_match_device(gmsl_port_mix_of_match, dev);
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

static int gmsl_port_mix_set_mode(struct tegracam_device *tc_dev)
{
	/* Geometry comes from DT mode0; SerDes/format owned by userspace */
	dev_dbg(tc_dev->dev, "%s: mode_prop_idx=%d\n",
		__func__, tc_dev->s_data->mode_prop_idx);
	return 0;
}

/*
 * Deliberately register-free.
 *
 * All SerDes/ISP register writes belong to the userspace adaptation tool
 * (libgeaccam).  Do NOT poke AP1302 stream control (0x601a) here.
 */
static int gmsl_port_mix_start_streaming(struct tegracam_device *tc_dev)
{
	dev_dbg(tc_dev->dev, "%s: placeholder noop (userspace SerDes)\n",
		__func__);
	return 0;
}

static int gmsl_port_mix_stop_streaming(struct tegracam_device *tc_dev)
{
	dev_dbg(tc_dev->dev, "%s: placeholder noop (userspace SerDes)\n",
		__func__);
	return 0;
}

static const struct camera_common_sensor_ops gmsl_port_mix_common_ops = {
	.numfrmfmts = 0,
	.frmfmt_table = NULL,
	.power_on = gmsl_port_mix_power_on,
	.power_off = gmsl_port_mix_power_off,
	.parse_dt = gmsl_port_mix_parse_dt,
	.power_get = gmsl_port_mix_power_get,
	.power_put = gmsl_port_mix_power_put,
	.set_mode = gmsl_port_mix_set_mode,
	.start_streaming = gmsl_port_mix_start_streaming,
	.stop_streaming = gmsl_port_mix_stop_streaming,
};

static int gmsl_port_mix_read_u32_str(struct device_node *node, const char *name,
				  u32 *out)
{
	const char *str;
	u32 val = 0;
	int err;

	err = of_property_read_string(node, name, &str);
	if (err || !str || !*str)
		return err ? err : -EINVAL;
	/* local parse — avoid kstrto* modversion issues on hot-replaced .ko */
	while (*str >= '0' && *str <= '9') {
		val = val * 10 + (*str - '0');
		str++;
	}
	if (*str != '\0')
		return -EINVAL;
	*out = val;
	return 0;
}

/*
 * Single-mode0 policy: frmfmt size/mode index always come from DT mode0.
 * mode_prop_idx == 0 so tegracam loads properties from mode0 only.
 */
static int gmsl_port_mix_setup_frmfmt_from_mode0(struct gmsl_port_mix *priv,
					     struct device_node *node)
{
	struct device *dev = &priv->i2c_client->dev;
	struct device_node *mode0;
	u32 w = 1920, h = 1200;
	int err;

	mode0 = of_get_child_by_name(node, "mode0");
	if (!mode0) {
		dev_err(dev, "gmsl_port_mix: missing mode0 node\n");
		return -EINVAL;
	}

	err = gmsl_port_mix_read_u32_str(mode0, "active_w", &w);
	if (err)
		dev_warn(dev, "gmsl_port_mix: mode0 active_w missing, default %u\n",
			 w);
	err = gmsl_port_mix_read_u32_str(mode0, "active_h", &h);
	if (err)
		dev_warn(dev, "gmsl_port_mix: mode0 active_h missing, default %u\n",
			 h);
	of_node_put(mode0);

	if (!w || !h) {
		dev_err(dev, "gmsl_port_mix: invalid mode0 geometry %ux%u\n", w, h);
		return -EINVAL;
	}

	priv->framerates[0] = gmsl_port_mix_default_framerates[0];
	priv->framerates[1] = gmsl_port_mix_default_framerates[1];

	priv->frmfmt.size.width = w;
	priv->frmfmt.size.height = h;
	priv->frmfmt.framerates = priv->framerates;
	priv->frmfmt.num_framerates = ARRAY_SIZE(priv->framerates);
	priv->frmfmt.hdr_en = 0;
	priv->frmfmt.mode = 0; /* always mode0 */

	priv->sensor_ops.numfrmfmts = 1;
	priv->sensor_ops.frmfmt_table = &priv->frmfmt;

	dev_info(dev, "gmsl_port_mix: mode0 frmfmt %ux%u (single mode)\n", w, h);
	return 0;
}

static int gmsl_port_mix_open(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	return 0;
}

static const struct v4l2_subdev_internal_ops gmsl_port_mix_subdev_internal_ops = {
	.open = gmsl_port_mix_open,
};

static int gmsl_port_mix_board_setup(struct gmsl_port_mix *priv)
{
	struct camera_common_data *s_data = priv->s_data;
	struct device *dev = s_data->dev;
	int err;

	err = camera_common_mclk_enable(s_data);
	if (err) {
		dev_err(dev, "Error %d turning on mclk\n", err);
		return err;
	}

	err = gmsl_port_mix_power_on(s_data);
	if (err) {
		camera_common_mclk_disable(s_data);
		dev_err(dev, "Error %d during power on\n", err);
		return err;
	}

	return 0;
}

static int gmsl_port_mix_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct device_node *node = dev->of_node;
	struct tegracam_device *tc_dev;
	struct gmsl_port_mix *priv;
	int err;

	dev_info(dev, "gmsl_port_mix: probing placeholder (userspace SerDes)\n");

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
	strscpy(tc_dev->name, "gmsl_port_mix", sizeof(tc_dev->name));
	tc_dev->dev_regmap_config = &gmsl_port_mix_regmap_config;

	/* Remote ISP address for start/stop streaming (optional). */
	if (of_property_read_u32(node, "def-addr", &priv->def_addr))
		priv->def_addr = 0;
	dev_info(dev, "gmsl_port_mix: def-addr=0x%02x\n", priv->def_addr);

	memcpy(&priv->sensor_ops, &gmsl_port_mix_common_ops, sizeof(priv->sensor_ops));
	err = gmsl_port_mix_setup_frmfmt_from_mode0(priv, node);
	if (err)
		return err;

	tc_dev->sensor_ops = &priv->sensor_ops;
	tc_dev->v4l2sd_internal_ops = &gmsl_port_mix_subdev_internal_ops;
	tc_dev->tcctrl_ops = &gmsl_port_mix_ctrl_ops;

	err = tegracam_device_register(tc_dev);
	if (err) {
		dev_err(dev, "tegra camera driver registration failed\n");
		return err;
	}

	priv->tc_dev = tc_dev;
	priv->s_data = tc_dev->s_data;
	priv->subdev = &tc_dev->s_data->subdev;
	tegracam_set_privdata(tc_dev, (void *)priv);

	err = gmsl_port_mix_board_setup(priv);
	if (err) {
		dev_err(dev, "board setup failed\n");
		return err;
	}

	err = tegracam_v4l2subdev_register(tc_dev, true);
	if (err) {
		dev_err(dev, "tegra camera subdev registration failed\n");
		return err;
	}

	dev_info(dev, "gmsl_port_mix: probe ok @0x%02x (no SerDes init)\n",
		 client->addr);
	return 0;
}

static void gmsl_port_mix_remove(struct i2c_client *client)
{
	struct camera_common_data *s_data = to_camera_common_data(&client->dev);
	struct gmsl_port_mix *priv = (struct gmsl_port_mix *)s_data->priv;

	tegracam_v4l2subdev_unregister(priv->tc_dev);
	tegracam_device_unregister(priv->tc_dev);
	dev_info(&client->dev, "%s\n", __func__);
}

static struct i2c_driver gmsl_port_mix_i2c_driver = {
	.driver = {
		.name = "gmsl_port_mix",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(gmsl_port_mix_of_match),
	},
	.probe = gmsl_port_mix_probe,
	.remove = gmsl_port_mix_remove,
};

module_i2c_driver(gmsl_port_mix_i2c_driver);

MODULE_DESCRIPTION("Mix GMSL VI placeholder (single mode0, userspace SerDes)");
MODULE_AUTHOR("Linkhou");
MODULE_LICENSE("GPL v2");
