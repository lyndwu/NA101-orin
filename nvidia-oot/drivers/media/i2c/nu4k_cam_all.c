#include <linux/clk.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/gpio.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>
#include <linux/debugfs.h>
#include <linux/atomic.h>
#include <linux/math64.h>
#include <linux/miscdevice.h>
#include <linux/ktime.h>

#include <media/tegracam_core.h>
#include "nu4k_cam_mode_tbls_all.h"

#define DEFAULT_NU4K_CAM_I2C_DEV_ADDR      0x16

/* Main eye is the sensor whose native address is 0x16. The bus address
 * (client->addr) is translated per link, so it cannot be used here.
 */
#define NU4K_CAM_IS_MAIN_DEV(priv)	((priv)->def_addr == DEFAULT_NU4K_CAM_I2C_DEV_ADDR)

const struct of_device_id nu4k_cam_of_match[] = {
	{ .compatible = "xinming,nu4k_cam",},
	{ },
};
MODULE_DEVICE_TABLE(of, nu4k_cam_of_match);

static const u32 ctrl_cid_list[] = {
	TEGRA_CAMERA_CID_SENSOR_MODE_ID,
	TEGRA_CAMERA_CID_GAIN,
	TEGRA_CAMERA_CID_EXPOSURE,
};

struct nu4k_cam {
	struct		device *dev;
	struct i2c_client	*i2c_client;
	const struct i2c_device_id *id;
	struct v4l2_subdev	*subdev;
	struct camera_common_data	*s_data;
	struct tegracam_device		*tc_dev;

	u32 def_addr;
	u32 act_addr;
	u32 des_link;

	struct kref refcount;
	struct mutex lock;
	bool removed;
	/* Proc fs entry */
	u32 debug_enable;
	struct proc_dir_entry *proc_dir;
	struct task_struct *debug_thread;
	u32 dbg_thr_idle_time;
	/* misc device for i2c trans */ 
	struct clk *clk;
	struct miscdevice miscdev;
	unsigned char *buf;
	size_t buffer_size;
	u32 poc_gpio;
	u32 mdev_valid;
	u32 nu4k_s_stream;
	u32 ser_reseted;
};

static struct nu4k_cam *main_dev_priv = NULL;
static struct nu4k_cam *link_main_priv[4];
/* Bus address of each eye. Link A stays 0x16/0x17. Native address is still 0x16/0x17. */
static const u8 nu4k_bus_addr[4][2] = {
	{ 0x16, 0x17 },
	{ 0x18, 0x19 },
	{ 0x1a, 0x20 },
	{ 0x22, 0x23 },
};

static struct nu4k_cam *nu4k_link_main(struct nu4k_cam *priv)
{
	if (!priv || priv->des_link > 3)
		return NULL;
	return link_main_priv[priv->des_link];
}

/* Link A serializer stays at 0x40. B/C/D move to 0x42/0x43/0x44. */
static u8 nu4k_ser_addr(struct nu4k_cam *priv)
{
	if (!priv || priv->des_link == 0 || priv->des_link > 3)
		return DEFAULT_SERIAL_ADDR >> 1;
	return (DEFAULT_SERIAL_ADDR >> 1) + priv->des_link + 1;
}

static int nu4k_setup_extra_link(struct nu4k_cam *priv);
static uint32_t nu4k_cam_mode = 0; //0 - normal, 1 - dynamic calibration, 2 - no depth
static uint32_t nu4k_cam_cfg = 0; // bit1: bin enable, bit 0: D2C off
static uint32_t nu4k_cam_hw_reg_dump = 0; // Enable dumping nu4k hw regs for debugging, Alert: when this is on, don't read calib data

static const struct regmap_config sensor_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.cache_type = REGCACHE_RBTREE,
#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 4, 0)
	.use_single_rw = true,
#else
	.use_single_read = true,
	.use_single_write = true,
#endif
};

unsigned int dbg_thr_idle_time = 3000;

#define MAX_I2C_BUS_NUM 256
static bool bus_init_flags[MAX_I2C_BUS_NUM] = {false};
static atomic_t link_lock_status = ATOMIC_INIT(0);


static u32 streaming_on[4][2]; /* [link][0]=main 0x16, [link][1]=IR 0x17 */
/* Pipes enabled in MAX96712 0xF4. One link at a time: empty pipes stall CSI. */
/* One bit per eye. The idle eye's pipe stays off: an enabled pipe with
 * no video lock injects bad packets onto the shared CSI port and the VI
 * drops the good eye as well.
 *   link A main/IR = pipe 0/1, B = 2/3, C = 4/5, D = 6/7.
 */
static const u8 nu4k_eye_pipe_bit[4][2] = {
	{ 0x01, 0x02 },
	{ 0x04, 0x08 },
	{ 0x10, 0x20 },
	{ 0x40, 0x80 },
};
static u8 nu4k_active_pipes;
static u32 stream_state[4][2];
ktime_t  tsl = 0;
struct mutex glock;

static u32 policy = 0;
static u32 gmsl_state = 0;

#define REASON_NO_PCLK       (1<<0)
#define REASON_NO_VLOCK      (1<<1)
#define REASON_NO_DES_TX     (1<<2)
#define REASON_NO_PIPE_EN    (1<<3)


#define POLICY_GMSL_NEED_RECONFIG (1<<0)
#define POLICY_GP_NEED_RESET      (1<<1)



static u32 no_tx_cnt = 0;
static u32 dbg_loop_cnt = 0;
static u32 lntcc = 0;
static u32 start_loop_cnt = 0;


/* NU4K camera I2C command */
#define CRC32C_TABLE_SIZE           256

static unsigned int crc32c_table[CRC32C_TABLE_SIZE];

static void init_crc32c_table(void) {
	int i,j;
	for (i = 0; i < 256; i++) {
		unsigned int crc = i;
		for (j = 0; j < 8; j++) {
			crc = (crc & 1) ? (crc >> 1) ^ 0x1EDC6DC1 : crc >> 1;
		}
		crc32c_table[i] = crc;
	}
}

unsigned int crc32(const unsigned char *data, int len) {
	unsigned int  crc = 0xFFFFFFFF;
	int i;
	for (i = 0; i < len; i++) {
		crc = (crc >> 8) ^ crc32c_table[(crc & 0xFF) ^ data[i]];
	}
	return crc ^ 0xFFFFFFFF;
}

static int fs_clear_ack(struct i2c_client *client)
{
	struct i2c_adapter *adap = client->adapter;
	struct i2c_msg msg;
	char cls_buf[6] = {0, 1,'c', 'l', 's', 'e'};
	int ret;

	msg.addr = client->addr;
	msg.buf = cls_buf;
	msg.len = 6;
	msg.flags = 0;
	ret = i2c_transfer(adap, &msg, 1);

	return ret;
}


int fs_reg_write(struct i2c_client *client,char *w_buf, int w_count)
{
	struct i2c_adapter *adap = client->adapter;
	struct i2c_msg msg;
	int ret;

	msg.addr = client->addr;
	msg.buf = w_buf;
	msg.len = w_count;
	msg.flags = 0;
	ret = i2c_transfer(adap, &msg, 1);

	return ret == 1 ? 0 : -EIO;
}

int fs_reg_read(struct i2c_client *client, char *rcv_buf, int count, u16 offset)
{
	int ret;
	u8 buf[2] = {(offset >> 8) & 0xff, offset & 0xff};

	struct i2c_msg msgs[] = {
		{
			.addr  = client->addr,
			.flags = 0,
			.len   = 2,
			.buf   = buf,
		}, {
			.addr  = client->addr,
			.flags = I2C_M_RD,
			.len   = count,
			.buf   = rcv_buf,
		},
	};

	ret = i2c_transfer(client->adapter, msgs, ARRAY_SIZE(msgs));
	if (ret < 0) {
		dev_warn(&client->dev, "Reading register %x from %x failed\n",
			 offset, client->addr);
		return ret;
	}

	return 0;
}

static int nu4k_send_command(struct nu4k_cam *priv, int command, int value, int dgain)
{
        struct i2c_client *client = priv->i2c_client;
	i2c_packet_t pack;
	i2c_ack_t ack;
	int succed = 0;
	int loop;
	int ret;
	int max_retry;

	//Only main cam dev can do the config
	if (!NU4K_CAM_IS_MAIN_DEV(priv)) {
		return 0;
	}

	pack.cmd_info.cmd = command;
	pack.cmd_info.entry_info = value;
	pack.cmd_info.dgain = dgain;
	pack.cmd_info.dev = 0; // this will be used in futrue
	pack.cmd_info.crc_info = 0;

	pack.cmd_info.crc_info = crc32((unsigned char *)&pack.cmd_info, sizeof(i2c_command_infor_t));

	pack.command = CMD_CONTROL_VID;
	pack.addr[0] = I2C_REGISTER_ADDR >> 8;
	pack.addr[1] = I2C_REGISTER_ADDR & 0xff;
	pack.head[0] = 0xa5;
	pack.head[1] = 0x5a;

	pack.command = CMD_CONTROL_VID;
	pack.data_len = sizeof(i2c_command_infor_t);
	mutex_lock(&priv->lock);
        max_retry = (command == I2C_NU4K_START_STREAM) ? 500 : 50;
	for (loop = 0; (loop < max_retry) && (succed != 1); loop++ ) {
		ret = fs_reg_write(client, (char *)&pack,sizeof(pack));
		if(ret == 0) {
			if (command == I2C_NU4K_STOP_STREAM)
				mdelay(150);
			else
				mdelay(10);
			fs_reg_read(client, (char *)&ack, sizeof(ack), I2C_REGISTER_STAT);
			if(((ack.status_ack & 0xfe) == I2C_ACK_VALUE) &&
			   (ack.ack_data == I2C_CMD_COMMAND_ACK))
				succed = 1;
		}
		if(succed == 1)
			fs_clear_ack(client);
	}
	mutex_unlock(&priv->lock);

	printk("===>succed=%d\n", succed);
	return succed == 1 ? 0 : -EIO;
}

static int nu4k_cam_read_regs(struct nu4k_cam *priv, uint32_t *reg_addrs, uint32_t reg_cnt, uint32_t *reg_vals)
{
	int ret;
	hw_regs_req_t req;
        struct i2c_client *client = priv->i2c_client;
	i2c_ack_t ack;
	hw_regs_resp_t resp = {{0}};
	int retry = 0;
	uint32_t i;

	if (!priv || !reg_addrs || reg_cnt == 0 || reg_cnt > 16) {
		return -EINVAL;
	}

	req.addr[0] = I2C_REGISTER_ADDR >> 8;
	req.addr[1] = I2C_REGISTER_ADDR & 0xff;
	req.head[0] = 0xa5;
	req.head[1] = 0x5a;
	req.command = I2C_SLAVE_CMD_READ_SOC_REGS;
	req.data_len = 72;
	req.reg_num = reg_cnt;
	for (i = 0; i < reg_cnt; i++) {
		req.reg_addr[i] = reg_addrs[i];
	}

	req.crc_info = 0;
	req.crc_info = crc32((unsigned char *)&req.crc_info, 72);

	ret = fs_reg_write(client, (char *)&req, sizeof(req));
	if (ret == 0) {
		//Wait for ack
		while (retry < 10) {
			mdelay(30);
			fs_reg_read(client, (char *)&ack, sizeof(ack), I2C_REGISTER_STAT);
			if (ack.ack_data == I2C_SLAVE_CMD_READ_SOC_REGS) {
				break;
			}
			retry++;
		}

		if (retry >= 10) {
			return -EBUSY;
		}

		//Get reg values
		fs_reg_read(client, (char *)&resp, sizeof(resp), 0x4000);
		memcpy(reg_vals, resp.reg_vals, sizeof(uint32_t) * reg_cnt);
		return 0;
	} else {
		return -EIO;
	}
}

static void debug_access_hw_regs(struct nu4k_cam *priv)
{
	int ret;
	uint32_t reg_addrs[16] = {0x8039004, 0x8039304, 0x8038210, 0x8038310, 0x8037190, 0x8037290};
	uint32_t reg_cnt = 4;
	uint32_t reg_vals[16] = {0};
	uint32_t i;

	ret = nu4k_cam_read_regs(priv, reg_addrs, reg_cnt, reg_vals);
	if (ret) {
		printk("%s: error(0x%x)\n", __func__, ret);
		return ;
	}
	for (i = 0; i < reg_cnt; i++) {
		printk("[0x%08X]: 0x%08x\n",  reg_addrs[i], reg_vals[i]);
	}
}

static void nu4k_cam_release(struct kref *ref)
{
	struct nu4k_cam *priv = container_of(ref, struct nu4k_cam, refcount);
	if(!priv)
		return;

	if (priv->tc_dev) {
		kfree(priv->tc_dev);
		priv->tc_dev = NULL;
	}

	kfree(priv);
}

static void nu4k_cam_put(struct nu4k_cam *priv)
{
	if (priv)
		kref_put(&priv->refcount, nu4k_cam_release);
}

#if 0
static int iic_write_reg(struct nu4k_cam *priv, u8 slave_addr,
	u16 addr, u8 val)
{
	struct i2c_client *i2c_client;
	struct device *dev = priv->s_data->dev;
	u8 def_addr;
	int err;

	i2c_client = priv->i2c_client;
	def_addr = i2c_client->addr;
	i2c_client->addr = slave_addr;

	err = regmap_write(priv->s_data->regmap, addr, val);
	if (err)
		dev_err(dev,
		"xinming %s:i2c write failed, 0x%x = %x\n",
		__func__, addr, val);

	usleep_range(100, 110);
	i2c_client->addr = def_addr;
	return err;
}
#endif
static int iic_write_reg(struct nu4k_cam *priv, u8 slave_addr,
        u16 addr, u8 val)
{
        struct i2c_client *i2c_client = priv->i2c_client;
        u8 buf[3];
        struct i2c_msg msg;
        int ret;

        buf[0] = (addr >> 8) & 0xFF;
        buf[1] = addr & 0xFF;
        buf[2] = val;

        msg.addr = slave_addr;
        msg.flags = 0;
        msg.len = 3;
        msg.buf = buf;

        ret = i2c_transfer(i2c_client->adapter, &msg, 1);
        if (ret != 1){
                printk("%s: i2c write failed, addr=0x%x, val=0x%x, err=%d\n",
                        __func__, addr, val, ret);
                return ret < 0 ? ret : -EIO;
        }
        usleep_range(100, 110);
        return 0;
}



#if 0
static int iic_read_reg(struct nu4k_cam *priv, u8 slave_addr,
	u16 addr, u32* val)
{
	struct i2c_client *i2c_client;
	struct device *dev = priv->s_data->dev;
	u8 def_addr;
	int err;

	i2c_client = priv->i2c_client;
	def_addr = i2c_client->addr;
	i2c_client->addr = slave_addr;

	err = regmap_read(priv->s_data->regmap, addr, val);
	if (err) {
		dev_err(dev, "xinming %s:i2c read failed, 0x%x\n",
			__func__, addr);
	}

	usleep_range(100, 110);
	i2c_client->addr = def_addr;
	return err;
}
#endif

static int iic_read_reg(struct nu4k_cam *priv, u8 slave_addr,
        u16 addr, u32 *val)
{
        struct i2c_client *i2c_client = priv->i2c_client;
        struct device *dev = priv->s_data->dev;
        u8 buf[2];
        u8 read_val;
        struct i2c_msg msg[2];
        int ret;

        buf[0] = (addr >> 8) & 0xFF;
        buf[1] = addr & 0xFF;

        msg[0].addr = slave_addr;
        msg[0].flags = 0;
        msg[0].len = 2;
        msg[0].buf = buf;

        msg[1].addr = slave_addr;
        msg[1].flags = I2C_M_RD;
        msg[1].len = 1;
        msg[1].buf = &read_val;

        ret = i2c_transfer(i2c_client->adapter, msg, 2);
        if (ret != 2) {
                dev_err(dev, "%s: i2c read failed, slave=0x%02x, addr=0x%04x, ret=%d\n",
                        __func__, slave_addr, addr, ret);
                return ret < 0 ? ret : -EIO;
        }

        *val = read_val;
        return 0;
}

static int nu4k_cam_write_reg_bulk(struct nu4k_cam *priv, serdes_reg *reg_list)
{
    int err;
	struct device *dev = priv->s_data->dev;
	int i = 0;
	int count = 0;
	if(reg_list == NULL)
		return -EINVAL;

	while(reg_list[i].dev_addr != 0x00){
		if(reg_list[i].dev_addr == 0xf1){
		    msleep(reg_list[i].val);
		}
		else{
			err = iic_write_reg(priv, reg_list[i].dev_addr >> 1, reg_list[i].reg, reg_list[i].val);
			if(err && count <5){
				count++;
				msleep(20);
				continue;
			}
			if(count >= 5){
				dev_err(dev,"xinming %s: write reg 6 times failed\n",__func__);
				return err;
			}
		}
		count = 0;
		++i;
	}

	return err;
}

static int nu4k_cam_power_on(struct camera_common_data *s_data)
{
	int err = 0;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	struct device *dev = s_data->dev;

	if (pdata && pdata->power_on) {
		err = pdata->power_on(pw);
		if (err)
			dev_err(dev, "%s failed.\n", __func__);
		else
			pw->state = SWITCH_ON;
		return err;
	}

	pw->state = SWITCH_ON;

	return 0;
}

static int nu4k_cam_power_off(struct camera_common_data *s_data)
{
	int err = 0;
	struct camera_common_power_rail *pw = s_data->power;
	struct camera_common_pdata *pdata = s_data->pdata;
	struct device *dev = s_data->dev;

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

static int nu4k_cam_power_get(struct tegracam_device *tc_dev)
{
	struct camera_common_data *s_data = tc_dev->s_data;
	struct camera_common_power_rail *pw = s_data->power;

	pw->state = SWITCH_ON;
	return 0;
}

static int nu4k_cam_power_put(struct tegracam_device *tc_dev)
{
	struct camera_common_data *s_data = tc_dev->s_data;
	struct camera_common_power_rail *pw = s_data->power;

	if (unlikely(!pw))
		return -EFAULT;

	pw->state = SWITCH_OFF;
	return 0;
}

static int nu4k_cam_set_group_hold(struct tegracam_device *tc_dev, bool val)
{
	dev_info(tc_dev->dev,"%s\n",__func__);
	return 0;
}

static int nu4k_cam_set_gain(struct tegracam_device *tc_dev, s64 val)
{
        struct nu4k_cam *priv = (struct nu4k_cam *)tc_dev->priv;
        struct device *dev = tc_dev->dev;
	int err = 0;
	int again;
	int dgain;
	int stream;
	struct nu4k_cam *main;

	main = nu4k_link_main(priv);
	if (main == NULL)
		return 0;
	if (priv->des_link > 3 ||
	    !(atomic_read(&link_lock_status) & (1u << priv->des_link)))
		return 0;
        dev_dbg(dev, "%s: val: %lld\n", __func__, val);

	/* def-addr 0x16 is ISP, def-addr 0x17 is IR. Bus address differs per link. */
	stream = NU4K_CAM_IS_MAIN_DEV(priv) ? 2 : 1;
	again = (int)(val & 0xFFFF);
	/* Digital gain fixed at 1.0x for OV9282 */
	dgain = 256;
	if (stream == 2)
		err = nu4k_send_command(main, I2C_NU4K_SET_ISP_GAIN, again, dgain);
	else if (stream == 1)
		err = nu4k_send_command(main, I2C_NU4K_SET_GAIN, again, dgain);
        return err;
}

static int nu4k_cam_set_exposure(struct tegracam_device *tc_dev, s64 val)
{
        struct nu4k_cam *priv = (struct nu4k_cam *)tc_dev->priv;
        struct device *dev = tc_dev->dev;
        int err = 0;
	int stream;
	struct nu4k_cam *main;

	main = nu4k_link_main(priv);
	if (main == NULL)
		return 0;
	if (priv->des_link > 3 ||
	    !(atomic_read(&link_lock_status) & (1u << priv->des_link)))
		return 0;
        dev_dbg(dev, "%s: val: %lld\n", __func__, val);
	stream = NU4K_CAM_IS_MAIN_DEV(priv) ? 2 : 1;
	printk("-----%s: val %lld\n", __func__, val);

	if (stream == 2)
		err = nu4k_send_command(main, I2C_NU4K_SET_ISP_EXPTIME, val & 0xFFFF, 0);
	else if (stream == 1)
		err = nu4k_send_command(main, I2C_NU4K_SET_EXPTIME, val & 0xFFFF, 0);
        return err;
}


static struct tegracam_ctrl_ops nu4k_cam_ctrl_ops = {
	.numctrls = ARRAY_SIZE(ctrl_cid_list),
	.ctrl_cid_list = ctrl_cid_list,
	.set_group_hold = nu4k_cam_set_group_hold,
	.set_gain = nu4k_cam_set_gain,
	.set_exposure = nu4k_cam_set_exposure,
};

static struct camera_common_pdata *nu4k_cam_parse_dt(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct device_node *node = dev->of_node;
	struct camera_common_pdata *board_priv_pdata;
	const struct of_device_id *match;

	if (!node)
		return NULL;

	match = of_match_device(nu4k_cam_of_match, dev);
	if (!match) {
		dev_err(dev, "Failed to find matching dt id\n");
		return NULL;
	}

	board_priv_pdata = devm_kzalloc(dev, sizeof(*board_priv_pdata), GFP_KERNEL);

	return board_priv_pdata;
}

static int nu4k_cam_set_mode(struct tegracam_device *tc_dev)
{
	struct nu4k_cam *priv = (struct nu4k_cam *)tegracam_get_privdata(tc_dev);

	pr_info("####%s ....\n", __func__);
	mutex_lock(&priv->lock);
	if (priv->removed) {
		mutex_unlock(&priv->lock);
		return -ENODEV;
	}
	mutex_unlock(&priv->lock);

	return 0;
}


static int run_remote_setup_path(struct nu4k_cam *priv)
{
	int err = 0;
	u32 sid = 0, pclk = 0;
	u8 ser = DEFAULT_SERIAL_ADDR >> 1;

	//Only main cam dev can do the config
	if (!NU4K_CAM_IS_MAIN_DEV(priv)) {
		return 0;
	}

	/* DES first: link enable / pipe map must be up before SER I2C works. */
	err = nu4k_cam_write_reg_bulk(priv, max96712_init_regs);
	if (err < 0) {
		printk("nu4k_cam_init_regs failed\n");
		return err;
	}

	/* Link A never changes its serializer address, so a second insmod
	 * used to replay 0x0010=0xF1 and kill the sensor PCLK. Stream id
	 * 0x005B=0x10 means this serializer was already programmed.
	 */
	err = iic_read_reg(priv, ser, 0x005B, &sid);
	if (!err && sid == 0x10) {
		iic_read_reg(priv, ser, 0x0112, &pclk);
		dev_info(&priv->i2c_client->dev,
			 "link A serializer already programmed, skip reset (pclk=0x%02x)\n",
			 pclk);
	} else {
		err = nu4k_cam_write_reg_bulk(priv, max9295a_init_regs);
		if (err < 0) {
			printk("camera serial init regs failed\n");
			return err;
		}
	}

	return err;

}

static u32 compute_pipe_enable(struct nu4k_cam *priv)
{
	u32 pev = 0;
	u32 link;

	if (!priv || priv->des_link > 3)
		return 0;
	link = priv->des_link;
	if (streaming_on[link][0])
		pev |= 0x1;
	if (streaming_on[link][1])
		pev |= 0x2;
	return pev;
}



/* DES stream->pipe map for one link: pipe 2L <- stream 0 (main eye),
 * pipe 2L+1 <- stream 2 (IR/depth eye). Registers 0x00F0..0x00F3.
 */
static u8 nu4k_pipe_map(u32 link)
{
	u8 nib = (link & 0x3) << 2;

	return nib | ((nib | 0x2) << 4);
}

static u8 compute_ser_pipe_enable(struct nu4k_cam *priv, u32 pev)
{
        u32 idx = 0, x = 0;
        u8  val = 0, fv = 0;

	(void)priv;
	val = (u8)pev;
        printk("OOOO: pev:%X, val:%x\n", pev, val);
        idx = 0;
        while (val) {
                if (val & 0x1) {
			/* M1 nu4k: the main eye (the one that answers
			 * START_STREAM) rides SER Pipe Z (bit6, stream 0),
			 * the IR/depth eye rides Pipe X (bit4, stream 2).
			 * The DES must pair pipe0 with stream 0 (0x00F0 =
			 * 0x20); feeding pipe0 from stream 2 yields truncated
			 * lines and VI err_data 512 on every frame.
			 */
                        x = (idx == 0) ? 6 : 4;
                        fv |= (0x1 << x);
                }
                idx++;
                val >>= 1;
        }
        fv |= 0x3;
        return fv;
}



static int gmsl_path_mipi_enable(struct nu4k_cam *priv,   bool enable, u32 pev )
{
	int ret = 0;
        u8  val = 0;

        if(enable){
#if 0		
                if(pev){
                        ret = iic_read_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x040B, &prv);
                        if(ret){
                                printk("%s read des reg 0x40B failed\n", __func__);
                        }
                        if((prv & 0x2) == 0){
                                ret = iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x040B, 0x02);
                                if (ret) {
                                        printk("\n\n\n\n###########enable mipi write DES 0x40B failed\n\n\n\n");
                                        return ret;
                                }
                        }
                }
#endif
		val = compute_ser_pipe_enable(priv, pev);
                printk("@@ %s enable:%d, dev %X set ser reg 0x2 value:%X\n", __func__, enable, priv->i2c_client->addr, val);
                ret = iic_write_reg(priv, nu4k_ser_addr(priv), 0x0002, val);
                if (ret) {
                        printk("enable mipi write SER 0x0002 failed\n");
                        return ret;
                }
        }else{
                val = compute_ser_pipe_enable(priv, pev);
                printk("@@ %s enable:%d, dev %X set ser reg 0x2 value:%X\n", __func__, enable, priv->i2c_client->addr, val);
                ret = iic_write_reg(priv, nu4k_ser_addr(priv), 0x0002, val);
                if (ret) {
                        printk("enable mipi write SER 0x0002 failed\n");
                        return ret;
                }
#if 0
                if(pev == 0){
                        ret = iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x040B, 0x00);
                        if (ret) {
                                printk("enable mipi write DES 0x40B failed\n");
                                return ret;
                        }
                }
#endif     
     	}

        return 0;

}

static void set_streaming_on_state(struct nu4k_cam *priv, u32 link,  u32 on)
{
	u32 idx;

	if (link > 3)
		return;
	idx = NU4K_CAM_IS_MAIN_DEV(priv) ? 0 : 1;
	printk("BB link:%u eye:%u on:%u\n", link, idx, on);
	if (on) {
		streaming_on[link][idx] = 1;
		stream_state[link][idx] = 0;
	} else {
		streaming_on[link][idx] = 0;
	}
}

/* Enable only the deser pipe of each eye that is actually streaming. */
static void nu4k_apply_pipe_mask(struct nu4k_cam *priv)
{
	u32 link, eye;
	u8 pipes = 0;

	if (!priv || priv->des_link > 3)
		return;
	for (link = 0; link < 4; link++) {
		for (eye = 0; eye < 2; eye++) {
			if (streaming_on[link][eye])
				pipes |= nu4k_eye_pipe_bit[link][eye];
		}
	}
	nu4k_active_pipes = pipes;
	iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, nu4k_active_pipes);
	printk("BB pipe mask link %c F4=0x%02x\n", 'A' + priv->des_link,
	       nu4k_active_pipes);
}

/* Keep MAX96712 0x0006 at GMSL2 + only locked links. Enabling empty links
 * (0xFF) injects CSI short-line errors (VI err_data=512) and corrupts frames.
 */
static void nu4k_apply_link_mask(struct nu4k_cam *priv)
{
	u8 mask = (u8)atomic_read(&link_lock_status) & 0x0F;

	if (!mask)
		mask = (priv && priv->des_link < 4) ? (1u << priv->des_link) : 0x01;
	iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x0006, 0xF0 | mask);
	printk("BB link mask 0x0006=0x%02x\n", 0xF0 | mask);
}


static int __maybe_unused set_des_pipe_enable(struct nu4k_cam *priv, u32 pev)
{
        int ret = 0;

        printk("AA link:%d  pipe_value is %X\n", priv->des_link,  pev);
        ret = iic_write_reg(main_dev_priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pev);
        if(ret){
                printk("%s set des reg 0xF4 val to %X failed\n", __func__, pev);
        }
        return ret;
}


static int do_des_mipi_tx_reset(struct nu4k_cam *priv)
{
        int err = 0;

        printk("####################################################\n\n\n");
        printk("-----------------------> do %s\n", __func__);
        printk("####################################################\n\n\n");
        err = nu4k_cam_write_reg_bulk(priv, max96712_post_stream_init);
        if (err < 0) {
                printk("camera serial init regs failed\n");
        }
        return err;
}


static int __maybe_unused need_send_cmd(struct nu4k_cam *priv, u32 pev)
{
        u8  val = 0;

	(void)priv;
	(void)pev;

        if((val == 0) && (main_dev_priv->nu4k_s_stream == 0))
                return 1;
        else
                return 0;
}

static void update_nu4k_s_stream_state(u32 state)
{
	main_dev_priv->nu4k_s_stream = state;
}

static void update_nu4k_dev_state(u32 state)
{
	main_dev_priv->ser_reseted = state;
}

static int get_start_mode(void)
{
	switch (nu4k_cam_mode) {
		case NU4K_CAM_MODE_DYN_CALIB:
			return START_MODE_DYN_CALIB;
		case NU4K_CAM_MODE_NO_DEPTH:
			return START_MODE_NO_DEPTH;
		case NU4K_CAM_MODE_NORMAL:
		default:
			return 0;
	}
}

#ifdef TRIGGER_MODE_EXTERNAL
int start_external_trigger(struct nu4k_cam *priv)
{
        int ret;

        //1: Send command to NU4k to disable internal FSG trigger
        ret = nu4k_send_command(priv, I2C_NU4K_DIS_INTER_TRIGGER, 1, 0);
        if (ret){
            printk("nu4k sensor start streaming failed (%d)\n", ret);
            return ret;
        }
        //2: If trigger from external, should enable max9295D MFP0 out put
        ret = iic_write_reg(priv, DEFAULT_SERIAL_ADDR >> 1, 0x02BE, 0x84);
        if (ret < 0) {
            printk("enable mipi write SER 0x0002 failed\n");
            return ret;
        }
        return 0;
}
#endif

static int nu4k_cam_start_streaming(struct tegracam_device *tc_dev)
{
	struct nu4k_cam *priv = (struct nu4k_cam *)tegracam_get_privdata(tc_dev);
	struct device *dev = tc_dev->dev;
	int err;
	u32  pev = 0, prv = 0;
	u32 mode = get_start_mode();
	struct nu4k_cam *main;

	pr_info("####%s ....\n", __func__);
	mutex_lock(&priv->lock);
	if (priv->removed) {
		mutex_unlock(&priv->lock);
		dev_err(dev, "Device already removed, cannot start streaming\n");
		return -ENODEV;
	}
	
	mutex_unlock(&priv->lock);

	mutex_lock(&glock);
	main = nu4k_link_main(priv);
	if (main && main->ser_reseted && NU4K_CAM_IS_MAIN_DEV(priv))
	{
		printk("reconfig 9295D regs,because nu4k has been reseted\n");
		if (priv->des_link == 0) {
			err = nu4k_cam_write_reg_bulk(priv, max9295a_init_regs);
			if (err < 0) {
				printk("camera serial init regs failed\n");
				mutex_unlock(&glock);
				return err;
			}
		} else {
			nu4k_setup_extra_link(priv);
		}
		main->ser_reseted = 0;
	}
	prv = compute_pipe_enable(priv);
        set_streaming_on_state(priv, priv->des_link, 1);
	/* Narrow links before enabling pipes — empty links short-line CSI. */
	nu4k_apply_link_mask(priv);
        nu4k_apply_pipe_mask(priv);
	/* Re-assert the stream->pipe map. A stale 0x00F0=0x02 (written by
	 * earlier driver versions) survives a module reload and makes pipe0
	 * pull stream 2, which short-lines every frame (err_data 512). The
	 * write precedes the 0x08C9 reset below so the DES latches it.
	 */
	iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1,
		      0x00F0 + priv->des_link, nu4k_pipe_map(priv->des_link));
        pev = compute_pipe_enable(priv);
	gmsl_path_mipi_enable(priv, true, pev);
        mdelay(160);
#if 0	
	if(priv->i2c_client->addr == 0x16){
		mode = mode | (1 << 16);	//append VC id to NU4k
	}else{
		mode = mode | (0 << 16);
	}
#endif	
	if (NU4K_CAM_IS_MAIN_DEV(priv) && main) {
		printk("send s_stream cmd to nu4k link %c\n", 'A' + priv->des_link);
		err = nu4k_send_command(main, I2C_NU4K_START_STREAM, nu4k_cam_cfg, mode);
		if (err)
			dev_err(dev, "\n\n\n!!!!nu4k sensor start streaming failed (%d)\n\n\n", err);
		main->nu4k_s_stream = 1;
	}
	/* 0x08C9 alone leaves the next start locked at the deser and silent
	 * at the VI. The PHY DPLL sequence is what actually releases frames.
	 */
	do_des_mipi_tx_reset(priv);
	/* Re-assert the SER routing right before frames are expected. A
	 * stray 0x0311=0x3C (or a sensor-side reset) kills PCLK and leaves
	 * 0x08D0=0 → VI timeout; init alone is not enough to recover.
	 */
	iic_write_reg(priv, nu4k_ser_addr(priv), 0x0311, 0xC3);
	iic_write_reg(priv, nu4k_ser_addr(priv), 0x0308, 0x7C);
	/* post_stream_init does not touch 0x08A0; re-assert FORCE_CSI_OUT so
	 * a prior full re-init cannot leave MIPI clocks gated (0x08D0=0).
	 */
	iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x08A0, 0x84);
	/* Drop unlocked links — 0xFF causes VI short-line (err_data 512). */
	nu4k_apply_link_mask(priv);

#if 0
	if(priv->i2c_client->addr == 0x16){
		//run_remote_setup_path(priv);
		iic_read_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, &pev);
		printk("BB in %s  pipe_value is %X\n", __func__, pev);
		if(streaming_on[1] == 0){ // if 0x17 is stopped, disable pipe 1->disable bit1
		    pev = pev & (~0x2);
		}else{
	            pev = 0x3;
		}
		iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pev);
		mdelay(120);
		gmsl_path_mipi_enable(priv, true);
#ifdef TRIGGER_MODE_EXTERNAL
		start_external_trigger(priv);
#endif
		streaming_on[0] = 1;
		stream_state[0] = 0;
		err = nu4k_send_command(priv, I2C_NU4K_START_STREAM, nu4k_cam_cfg, get_start_mode());
		if (err)
			dev_err(dev, "nu4k sensor start streaming failed (%d)\n", err);

	}
	else
	{
		streaming_on[1] = 1;
		stream_state[1] = 0;
		if(streaming_on[0] == 1){
			pev = 0x3;
			iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pev);
			printk("both dev were enabled\n");
		}else{
			printk("0x16 is not enabled\n");
		}
	}
#endif
	no_tx_cnt = 0;
	tsl = ktime_get();
	gmsl_state = 0;
	start_loop_cnt = dbg_loop_cnt;
	mutex_unlock(&glock);
	dev_info(dev,"nu4k_cam start streaming(mode=0x%x) - enter dev:%X pev:%X\n", get_start_mode(), priv->i2c_client->addr, pev);
	return 0;
}

static int nu4k_cam_stop_streaming(struct tegracam_device *tc_dev)
{
	struct device *dev = tc_dev->dev;
	struct nu4k_cam *priv = (struct nu4k_cam *)tegracam_get_privdata(tc_dev);
	int err = 0;
	u32 pev = 0;
	u32 mode = get_start_mode();
	struct nu4k_cam *main;


	if (!priv) {
		dev_info(dev, "priv is NULL in stop_streaming\n");
		return 0;
	}

	mutex_lock(&priv->lock);
	if (priv->removed) {
		mutex_unlock(&priv->lock);
		dev_info(dev, "Device removed, skipping stop_streaming operations\n");
		return 0;
	}
	mutex_unlock(&priv->lock);

	mutex_lock(&glock);
        set_streaming_on_state(priv, priv->des_link, 0);
        nu4k_apply_pipe_mask(priv);
        pev = compute_pipe_enable(priv);
        gmsl_path_mipi_enable(priv, false, pev);
        //set_des_pipe_enable(priv, pev);
#if 0
	if(priv->i2c_client->addr == 0x16){
		mode = mode | (1 << 16);
	}else{
		mode = mode | (0 << 16);
	}
#endif
	main = nu4k_link_main(priv);
	if (NU4K_CAM_IS_MAIN_DEV(priv) && main) {
		err = nu4k_send_command(main, I2C_NU4K_STOP_STREAM, nu4k_cam_cfg, mode);
		if (err)
			dev_err(dev, "nu4k sensor stop streaming failed (%d)\n", err);
		main->nu4k_s_stream = 0;
	}
#if 0	
	else
	{
		iic_read_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, &pev);
		//printk("STOP-B 0x17 in %s  pipe_value is %X\n", __func__, pev);
		streaming_on[1] = 0;
		pev = pev & (~0x2);
		iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pev);
		//printk("STOP-A 0x17 in %s  pipe_value is %X\n", __func__, pev);
		//mutex_unlock(&priv->lock);
	}
#endif
	dev_info(dev, "nu4k_cam stop streaming\n");

	mutex_unlock(&glock);
	return 0;
}

static struct camera_common_sensor_ops nu4k_cam_common_ops = {
	.numfrmfmts = ARRAY_SIZE(nu4k_cam_frmfmt),
	.frmfmt_table = nu4k_cam_frmfmt,
	.power_on = nu4k_cam_power_on,
	.power_off = nu4k_cam_power_off,
	.parse_dt = nu4k_cam_parse_dt,
	.power_get = nu4k_cam_power_get,
	.power_put = nu4k_cam_power_put,
	.set_mode = nu4k_cam_set_mode,
	.start_streaming = nu4k_cam_start_streaming,
	.stop_streaming = nu4k_cam_stop_streaming,
};

static int nu4k_cam_open(struct v4l2_subdev *sd, struct v4l2_subdev_fh *fh)
{
	struct i2c_client *client = v4l2_get_subdevdata(sd);

	dev_dbg(&client->dev, "%s:\n", __func__);

	return 0;
}

static const struct v4l2_subdev_internal_ops nu4k_cam_subdev_internal_ops = {
	.open = nu4k_cam_open,
};

static int nu4k_cam_board_setup(struct nu4k_cam *priv)
{
	struct device *dev = &priv->i2c_client->dev;
	struct device_node *node = dev->of_node;
	const char *str_value;
	int err;

	err = of_property_read_u32(node, "reg", &priv->act_addr);
	if (err < 0) {
		dev_err(dev, "reg not found\n");
		goto error;
	}

	err = of_property_read_u32(node, "def-addr",
					&priv->def_addr);
	if (err < 0) {
		dev_err(dev, "def-addr not found\n");
		goto error;
	}

	err = of_property_read_string(node, "des-link", &str_value);
    if (err < 0) {
        dev_err(dev, "des-link property is not found\n");
        return -EINVAL;
    }
    dev_info(dev, "link is %s\n",str_value);
    printk("zzzz: def-addr:%X, act-addr:%X\n", priv->def_addr, priv->act_addr);

    priv->des_link = str_value[0]-'A';

	/*
	 * POC（Power over Coax）供电使能。
	 *
	 * DT 里的 poc-gpios 之前完全没有被使用 —— 驱动从不拉高它，相机侧
	 * 一直没上电，表现为 GMSL 链路锁不上（des 0x1a bit3=0）、串行器
	 * 0x40~0x4f 全部 I/O error。
	 *
	 * 只在 link A 主眼（def-addr==0x16）申请一次：B/C/D 的主眼
	 * def-addr 同样是 0x16，重复 request 会得到 -EBUSY。
	 */
	if (NU4K_CAM_IS_MAIN_DEV(priv) && priv->des_link == 0) {
		priv->poc_gpio = of_get_named_gpio(node, "poc-gpios", 0);
		if ((int)priv->poc_gpio >= 0) {
			err = devm_gpio_request(dev, priv->poc_gpio, "nu4k-poc");
			if (err < 0) {
				dev_err(dev, "request poc-gpios %u failed: %d\n",
					priv->poc_gpio, err);
			} else {
				gpio_direction_output(priv->poc_gpio, 1);
				/* POC 上电到相机稳定需要时间 */
				msleep(100);
				dev_info(dev, "POC enabled (gpio %u -> high)\n",
					 priv->poc_gpio);
			}
		} else {
			dev_info(dev, "no poc-gpios, skip POC power\n");
		}
	}

	return 0;

error:
	dev_err(dev, "board setup failed\n");
	if(err == 0) err = -EINVAL;
	return err;
}

/* Bypass regmap cache for volatile status reads */
static int iic_read_reg_nocache(struct nu4k_cam *priv, u8 slave_addr,
	u16 addr, u32 *val)
{
	int err;

	regcache_cache_bypass(priv->s_data->regmap, true);
	err = iic_read_reg(priv, slave_addr, addr, val);
	regcache_cache_bypass(priv->s_data->regmap, false);

	return err;
}

static u16 deser_dbg_regs[] = {
	0x5, 0x6, 0xa, 0xb, 0xc, 0xd, 0x1a, 0xF4, 0x11f2, 0x8a0, 0x8a2, 0x8d0, 0x8d1, 0x8d2, 0x8d3, 0x90a, 0x108, 0x11A, 0x148C, 0x1498, 0x40e, 0x40f,
	0x319, 0x31A, 0x31B, 0x400, 0x40A, 0x40B, 0x26, 0x28, 0x2A, 0x2C, 0x2E, 0x30, 0x35, 0x36, 0x45, 0x47, 0x4A,
};

static u16 ser_dbg_regs[] = {
	0x001B, 0x001D, 0x001F, 0x0102, 0x0112, 0x2BE, 0x0314, 0x0339, 0x033A, 0x033B, 0x033C, 0x033D, 0x033E, 0x0341, 0x0342, 0x0343, 0x0344,
};



static void __maybe_unused GMSL_do_reconfig(struct nu4k_cam *priv, u8 reason)
{
	int err;
	u8  pipe_enable = 0x3;//default
	ktime_t tsc;
	s64 delta = 0;

	tsc = ktime_get();
	delta = ktime_ms_delta(tsc, tsl);
	printk("XXXXXXXXXXXXxx   delta_ms :%lld, tsc:%lld, tsl:%lld, reason:%X\n", delta, tsc, tsl, reason);
	if(tsl != 0 && (/* (reason == 0x1 || reason == 0x2) ||*/ (delta >= 1500))){
		//mutex_lock(&priv->lock);
#if 1
		run_remote_setup_path(priv);
		/* NU4k maybe didn't stop streaming, so stop it first */	
		err = nu4k_send_command(priv, I2C_NU4K_STOP_STREAM, nu4k_cam_cfg, get_start_mode());
		if (err)
			printk("nu4k sensor start streaming failed in %s (%d)\n", __func__,err);
		
		if(streaming_on[priv->des_link][1] == 0){
		    pipe_enable = pipe_enable & (~0x2);	
		    iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pipe_enable);
		}else if(streaming_on[priv->des_link][0] == 0){
		    pipe_enable = pipe_enable & (~0x1);	
		    iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pipe_enable);
		}
		else{
		    iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pipe_enable);
		}
		mdelay(120);
#else
                pipe_enable = compute_pipe_enable();
                iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x00F4, pipe_enable);
                mdelay(120);
#endif
		gmsl_path_mipi_enable(priv, true, pipe_enable);
		//mutex_unlock(&priv->lock);
		err = nu4k_send_command(priv, I2C_NU4K_START_STREAM, nu4k_cam_cfg, get_start_mode());
		if (err)
			printk("nu4k sensor start streaming failed in %s (%d)\n", __func__,err);
		
		
		do_des_mipi_tx_reset(priv);

		tsl = ktime_get();
		
		printk("\n\n\n\n @@@@@@@@@@@ reset GMSL parh due to %X so[0]:%d, so[1]:%d pipe_enable:%X\n\n\n\n", gmsl_state,
				 streaming_on[priv->des_link][0], streaming_on[priv->des_link][1], pipe_enable);
		
		no_tx_cnt = 0;
		start_loop_cnt = dbg_loop_cnt;
		gmsl_state = 0;
		policy = 0;
	}

	return;
}



static void dump_deser_regs(struct nu4k_cam *priv, u16 deser_addr)
{
	int i, err;
	u32 val = 0;
	u16 reg_addr;
	u32 des_no_tx = 0;
	pr_info("=========Deserializer(MAX96712) Regs(I2C Slave 0x%04x)========\n", deser_addr);
	for (i = 0; i < (sizeof(deser_dbg_regs)/sizeof(u16)); i++) {
		reg_addr = deser_dbg_regs[i];
		err = iic_read_reg_nocache(priv, deser_addr, reg_addr, &val);
		if(err)
			break;
		pr_info("\t->[0x%04x]: 0x%x\n", reg_addr, val);
		if(streaming_on[priv->des_link][0] == 0 && streaming_on[priv->des_link][1] == 0)
			continue;

		if((reg_addr == 0x108 && 0 == (val & 0x40) && streaming_on[priv->des_link][0] == 1) ||
		   (reg_addr == 0x11A && 0 == (val & 0x40) && streaming_on[priv->des_link][1] == 1) )
		{
			gmsl_state = REASON_NO_VLOCK;
			//GMSL_do_reconfig(priv, REASON_NO_VLOCK, reg_addr, val);
			//return;
		}
		
		

		if(reg_addr == 0x8D0 && val == 0){
			des_no_tx = 1;
		}
		if(reg_addr == 0x8D2 && val == 0 && des_no_tx){
			no_tx_cnt++;
			printk("############  lntcc:%d, dbg_lc:%d, SS[0]:%X, SS[1]:%X\n", lntcc, dbg_loop_cnt, stream_state[priv->des_link][0], stream_state[priv->des_link][1]);
			if(no_tx_cnt >= 2 && lntcc + 1 == dbg_loop_cnt){
				if(((streaming_on[priv->des_link][0] == 1) && ((stream_state[priv->des_link][0] & 0xFF) != 0)) ||
				   ((streaming_on[priv->des_link][1] == 1) && ((stream_state[priv->des_link][1] & 0xFF) != 0))  ){
			                /* arrive here, Misjudgment is unpossible with stream_state */
					//GMSL_do_reconfig(priv, REASON_NO_DES_TX, reg_addr, val);
					gmsl_state = REASON_NO_DES_TX;
					//return;
				}
			}
			lntcc = dbg_loop_cnt;
		}
		
		if(reg_addr == 0x00F4 && val == 0 && streaming_on[priv->des_link][1] == 1)
		{
			gmsl_state = REASON_NO_PIPE_EN;
			//GMSL_do_reconfig(priv, REASON_NO_DES_TX, 0x00F4, 0);
                        //return;
		}

	}
}


static void dump_ser_regs(struct nu4k_cam *priv, u16 ser_addr)
{
	int i, err;
	u32 val = 0;
	u16 reg_addr;
	pr_info("=========Serializer(MAX9295D) Regs(I2C Slave 0x%04x)========\n", ser_addr);
	for (i = 0; i < (sizeof(ser_dbg_regs)/sizeof(u16)); i++) {
		reg_addr = ser_dbg_regs[i];
		err = iic_read_reg_nocache(priv, ser_addr, reg_addr, &val);
		if(err)
			break;
		pr_info("\t->[0x%04x]: 0x%x\n", reg_addr, val);
		if((reg_addr == 0x102 && (val & 0x80) == 0 && streaming_on[priv->des_link][1] == 1) ||
		   (reg_addr == 0x112 && (val & 0x80) == 0 && streaming_on[priv->des_link][0] == 1) )
		{
			//GMSL_do_reconfig(priv, REASON_NO_PCLK, reg_addr, val);
			gmsl_state = REASON_NO_PCLK;
			//return;
		}
	}
}

static int serdes_chip_status(struct nu4k_cam *priv, u16 deser_addr)
{
	struct device *dev = &priv->i2c_client->dev;
	u32 val;
	int err;

	printk("zzz priv->des_link:%d, link_reg[%d]:%X\n", priv->des_link, priv->des_link, link_regs[priv->des_link]);
	err = iic_read_reg(priv, deser_addr, link_regs[priv->des_link], &val);
	if (err) {
		dev_err(dev, "read deserializer reg %d failed (%d)\n",
			link_regs[priv->des_link], err);
		return err;
	}

	if (!(val & 0x08)) {
		dev_err(dev, "link %c lock not detected\n", 'A' + priv->des_link);
		return -EIO;
	}

	return 0;
}

/* Select one GMSL link, program its serializer, then give that serializer
 * and the two eyes unique addresses so four modules can share the bus.
 * Link A is left at 0x40 / 0x16 / 0x17 by the existing init path.
 * Temporarily isolate this link while remapping SER@0x40, then restore
 * all four links (0xFF) so cameras on other links stay powered.
 */
static int nu4k_setup_extra_link(struct nu4k_cam *priv)
{
	u8 deser = DEFAULT_DESERIAL_ADDR >> 1;
	u8 ser = DEFAULT_SERIAL_ADDR >> 1;
	u8 bit;
	u8 ser8;
	int err;
	int cnt = 0;
	u32 link;

	if (!priv || priv->des_link == 0 || priv->des_link > 3)
		return 0;
	link = priv->des_link;
	bit = 1u << link;
	ser8 = nu4k_ser_addr(priv) << 1;

	/* Isolate this link only while programming default SER@0x40. */
	err = iic_write_reg(priv, deser, 0x0006, 0xF0 | bit);
	if (err)
		return err;
	iic_write_reg(priv, deser, 0x0018, bit);
	msleep(100);

	do {
		err = serdes_chip_status(priv, deser);
		if (!err)
			break;
		msleep(50);
		cnt++;
	} while (cnt < 20);
	if (err) {
		dev_warn(&priv->i2c_client->dev,
			 "link %c not locked, skip serializer init\n",
			 'A' + link);
		nu4k_apply_link_mask(priv);
		return 0;
	}

	err = nu4k_cam_write_reg_bulk(priv, max9295a_init_regs);
	if (err) {
		u32 alive = 0;

		/* Address 0x0000 survives rmmod while camera power stays up. */
		if (!iic_read_reg(priv, ser8 >> 1, 0x000D, &alive)) {
			dev_info(&priv->i2c_client->dev,
				 "link %c serializer already at 0x%02x\n",
				 'A' + link, ser8 >> 1);
			atomic_or(bit, &link_lock_status);
			goto out;
		}
		dev_err(&priv->i2c_client->dev,
			"link %c serializer init failed\n", 'A' + link);
		goto out;
	}

	iic_write_reg(priv, ser, 0x0042, nu4k_bus_addr[link][0] << 1);
	iic_write_reg(priv, ser, 0x0043, 0x16 << 1);
	iic_write_reg(priv, ser, 0x0044, nu4k_bus_addr[link][1] << 1);
	iic_write_reg(priv, ser, 0x0045, 0x17 << 1);
	iic_write_reg(priv, ser, 0x0000, ser8);
	atomic_or(bit, &link_lock_status);
	dev_info(&priv->i2c_client->dev,
		 "link %c serializer 0x%02x eyes 0x%02x/0x%02x\n",
		 'A' + link, ser8 >> 1,
		 nu4k_bus_addr[link][0], nu4k_bus_addr[link][1]);
out:
	/* Keep A/B/C/D all enabled after remapping. */
	/* Restore locked-link mask only — never 0xFF (empty links break CSI). */
	nu4k_apply_link_mask(priv);
	return 0;
}

static int gmsl_path_setup(struct nu4k_cam *priv)
{
	struct device *dev = &priv->i2c_client->dev;
	int err, cnt = 0;
	u8 deser = DEFAULT_DESERIAL_ADDR >> 1;

#if 0
	err = iic_write_reg(priv, deser, 0x0001, 0xE0);
	if (err) {
		dev_err(dev, "write deserializer reg 0x31A failed (%d)\n", err);
		return err;
	}
#endif
	err = iic_write_reg(priv, deser, 0x31A, 0x28);
	if (err) {
		dev_err(dev, "write deserializer reg 0x31A failed (%d)\n", err);
		return err;
	}
#if 0	
	err = iic_write_reg(priv, deser, 0x319, 0x80);
	if (err) {
		dev_err(dev, "write deserializer reg 0x319 failed (%d)\n", err);
		return err;
	}
#endif	
	/* enable POC MFP high*/
	err = iic_write_reg(priv, deser, 0x319, 0x90);
	if (err) {
		dev_err(dev, "write deserializer reg 0x319 failed (%d)\n", err);
		return err;
	}

	/*
	 * Enable all four GMSL links before waiting for lock / programming SER.
	 * Without this DES often stays at 0xF0 and no SER (e.g. @0x40) appears.
	 */
	err = iic_write_reg(priv, deser, 0x0006, 0xFF);
	if (err) {
		dev_err(dev, "enable DES links A-D (0x0006=0xFF) failed (%d)\n", err);
		return err;
	}
	err = iic_write_reg(priv, deser, 0x0018, 0x0F);
	if (err)
		dev_warn(dev, "links A-D oneshot reset failed (%d)\n", err);
	msleep(100);

	/* wait NU4k salve device ready, or, send command will failed , min is 1.6s*/
	do{
		err = serdes_chip_status(priv, deser);
		if(0 == err)
			break;
		mdelay(100);
		cnt++;

	}while(cnt < 100);
	printk("#################### v wait for %d times of 0.1s for GMSL link LOCK\n",cnt);
	
	return 0;
}


static int gmsl_path_destory(struct nu4k_cam *priv)
{
	struct device *dev = &priv->i2c_client->dev;
	int err;
	
	/* low to disable POC*/
	err = iic_write_reg(priv, DEFAULT_DESERIAL_ADDR >> 1, 0x319, 0x81);
	if (err) {
		dev_err(dev, "write deserializer reg 0x319 failed (%d)\n", err);
		return err;
	}
	
	return 0;
}


static int __maybe_unused gmsl_deser_reg_setting(struct nu4k_cam *priv)
{
	int err;
	u32 value;
	u32 val;
	struct device *dev = &priv->i2c_client->dev;
	int bus_nr = priv->i2c_client->adapter->nr;
	u16 deser_addr = DEFAULT_DESERIAL_ADDR >> 1;
	u16 serializer_addr = DEFAULT_SERIAL_ADDR >> 1;
	u16 serializer_map_addr = (DEFAULT_SERIAL_ADDR +
		(2 * (priv->des_link + 1)));

	printk("busnr:%d bif[%d]=%d, dest_link:%u\n", bus_nr, bus_nr, bus_init_flags[bus_nr], priv->des_link);
	if (!bus_init_flags[bus_nr]) {
		err = nu4k_cam_write_reg_bulk(priv, max96712_init_regs);
		if (err < 0) {
			dev_err(dev, "nu4k_cam_init_regs failed\n");
			return err;
		}
		err = nu4k_cam_write_reg_bulk(priv, max96712_mipi_clock_speed_regs);
		if (err < 0) {
			dev_err(dev, "nu4k_cam_write_reg_bulk failed\n");
			return err;
		}
		bus_init_flags[bus_nr] = true;
		atomic_set(&link_lock_status, 0);
	}

	err = iic_read_reg(priv, deser_addr, 0x0006, &value);
	if (err) {
		dev_err(dev, "read deserializer reg 0x0006 failed (%d)\n", err);
		return err;
	}

	value = (value & 0xF0) | (1 << priv->des_link);
	printk("###Change 0x6 to %x\n", value);
	err = iic_write_reg(priv, deser_addr, 0x0006, value);
	if (err) {
		dev_err(dev, "write deserializer reg 0x0006 failed (%d)\n", err);
		return err;
	}
	msleep(150);

	err = serdes_chip_status(priv, deser_addr);
	if (err)
		goto err_put;
#if 1
	err = iic_read_reg(priv, serializer_map_addr >> 1, 0x0000, &val);
	if (!err) {
		dev_info(dev, "The serializer performs a reset operation\n");
		err = iic_write_reg(priv, serializer_map_addr >> 1, 0x0010, 0xf1);
		if (err)
			dev_warn(dev, "serializer reset write failed (%d)\n", err);
		else
			msleep(80);
	} else {
		dev_info(dev, "The serializer does not perform a reset operation\n");
	}
#endif	
	err = nu4k_cam_write_reg_bulk(priv, max9295a_init_regs);
	if (err < 0) {
		dev_err(dev, "camera serial init regs failed\n");
		goto err_put;
	}

	iic_read_reg(priv, serializer_addr, 0x0D, &value);
	printk("read 9295d DEV_ID:%02X\n", value);
#if 0	
	/* address mapping */
	err = iic_write_reg(priv, serializer_addr, 0x0042, priv->act_addr << 1);
	if (err)
		goto err_put;
	err = iic_write_reg(priv, serializer_addr, 0x0043, priv->def_addr << 1);
	if (err)
		goto err_put;
	err = iic_write_reg(priv, serializer_addr, 0x0000,
			    serializer_map_addr);
	if (err)
		goto err_put;
#endif

	atomic_or((1 << priv->des_link), &link_lock_status);
	dev_info(dev, "link_lock_status %d\n", atomic_read(&link_lock_status));

	/* value currently holds SER DEV_ID — do NOT reuse it for 0x0006.
	 * High nibble must stay 0xF0 (GMSL2); only OR locked link bits.
	 */
	msleep(30);
	nu4k_apply_link_mask(priv);
	msleep(100);
	return 0;

err_put:
	nu4k_apply_link_mask(priv);
	return err;
}

static void check_GMSL_link_stat(struct nu4k_cam *priv)
{

	switch(gmsl_state){
		case REASON_NO_PCLK:
		case REASON_NO_VLOCK:
		case REASON_NO_DES_TX:
			policy = POLICY_GMSL_NEED_RECONFIG;
			break;
		default:
			break;
	}
	/* some times, every thing seems OK, but at least one video device can not get frame any more, so we trust the upper layer */
	if(start_loop_cnt + 1 < dbg_loop_cnt){
		if( ((streaming_on[priv->des_link][0] == 1) && ((stream_state[priv->des_link][0] & 0xFF) != 0)) ||
		    ((streaming_on[priv->des_link][1] == 1) && ((stream_state[priv->des_link][1] & 0xFF) != 0))  ){
			/* first maybe we should check GP is OK , if GP is OK, we should reset GMSL path to fix this issue */
			policy = POLICY_GMSL_NEED_RECONFIG;
		}
	}
	printk("->>>>>> SLC:%d, DLC:%d, gmsl_state:%X, Ploicy:%X\n", start_loop_cnt, dbg_loop_cnt, gmsl_state, policy);

	if(policy){
		if(POLICY_GMSL_NEED_RECONFIG == policy){
			//GMSL_do_reconfig(priv, gmsl_state);
		}

	}
}
//Debug thread
static int nu4k_cam_debug_thread(void *data)
{
    struct nu4k_cam *priv = (struct nu4k_cam *)data;
    ktime_t tsc;
    s64 delta = 0;



    pr_info("nu4k_cam: debug thread started\n");
    dbg_loop_cnt = 0;
    
    while (!kthread_should_stop()) {
        if (priv->debug_enable) {
            tsc = ktime_get();
            delta = ktime_ms_delta(tsc, tsl);
	    if(delta > 1500){
		    pr_info("nu4k_cam(%X): debug enabled! streaming_on[%d, %d]\n", priv->i2c_client->addr, streaming_on[priv->des_link][0], streaming_on[priv->des_link][1]);
		    mutex_lock(&glock);
		    if(gmsl_state == 0)
			dump_ser_regs(priv, DEFAULT_SERIAL_ADDR >> 1);
		    if(gmsl_state == 0)
			dump_deser_regs(priv, DEFAULT_DESERIAL_ADDR >> 1);
		    check_GMSL_link_stat(priv);
		    dbg_loop_cnt++;
		    mutex_unlock(&glock);
		    gmsl_state = 0;
		    if (nu4k_cam_hw_reg_dump) {
			debug_access_hw_regs(priv);
		    }
	    }
        }
        
        msleep_interruptible(priv->dbg_thr_idle_time);
    }
    
    pr_info("nu4k_cam: debug thread stopped\n");
    return 0;
}

//Proc fs entry
static int nu4k_debug_proc_show(struct seq_file *m, void *v)
{
	struct nu4k_cam *dev = m->private;

	seq_printf(m, "nu4k_cam debug status: %d\n", dev->debug_enable);
	seq_printf(m, "Write 1 to enable debug messages\n");
	seq_printf(m, "Write 0 to disable debug messages\n");

	return 0;
}

static int nu4k_debug_proc_open(struct inode *inode, struct file *file)
{
	/* Kernel ≥5.17: PDE_DATA → pde_data */
	return single_open(file, nu4k_debug_proc_show, pde_data(inode));
}

static ssize_t nu4k_debug_proc_write(struct file *file, const char __user *buf,
		size_t count, loff_t *ppos)
{
	struct seq_file *m = file->private_data;
	struct nu4k_cam *dev = m->private;
	char buffer[2];
	int value;

	if (copy_from_user(buffer, buf, 1))
		return -EFAULT;

	buffer[1] = '\0';

	if (kstrtoint(buffer, 10, &value))
		return -EINVAL;

	if (value == 0 || value == 1) {
		dev->debug_enable = value;
		pr_info("nu4k_cam: debug mode %s\n",
				value ? "enabled" : "disabled");
	} else {
		pr_warn("nu4k_cam: invalid debug value %d (must be 0 or 1)\n", value);
		return -EINVAL;
	}

	return count;
}

static const struct proc_ops nu4k_debug_proc_fops = {
	.proc_open    = nu4k_debug_proc_open,
	.proc_read    = seq_read,
	.proc_write   = nu4k_debug_proc_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int nu4k_cam_create_proc_fs(struct nu4k_cam *priv)
{
	int ret = 0;
	struct proc_dir_entry *proc_entry;

	if (!NU4K_CAM_IS_MAIN_DEV(priv) || priv->des_link != 0)
		return 0;

	priv->proc_dir = proc_mkdir("nu4k_cam", NULL);
	if (!priv->proc_dir) {
		pr_err("nu4k_cam: failed to create proc directory\n");
		ret = -ENOMEM;
		goto error;
	}

	proc_entry = proc_create_data("debug_on", 0666, priv->proc_dir,
			&nu4k_debug_proc_fops, priv);
	if (!proc_entry) {
		pr_err("nu4k_cam: failed to create debug_on proc entry\n");
		ret = -ENOMEM;
		goto cleanup_proc_dir;
	}

	return ret;
cleanup_proc_dir:
	proc_remove(priv->proc_dir);
error:
	return ret;
}

static void nu4k_cam_remove_proc_fs(struct nu4k_cam *priv)
{
	if (!NU4K_CAM_IS_MAIN_DEV(priv) || priv->des_link != 0)
		return;

	if (priv && priv->proc_dir) {
		remove_proc_entry("debug_on", priv->proc_dir);
		proc_remove(priv->proc_dir);
	}
}

static int nu4k_cam_create_dbg_thread(struct nu4k_cam *priv)
{
	int ret = 0;
	if (!NU4K_CAM_IS_MAIN_DEV(priv) || priv->des_link != 0)
		return 0;
	priv->debug_thread = kthread_create(nu4k_cam_debug_thread, priv, "nu4k_cam_dbg_thr");
	if (IS_ERR(priv->debug_thread)) {
		ret = PTR_ERR(priv->debug_thread);
		priv->debug_thread = NULL;
		return ret;
	}

	wake_up_process(priv->debug_thread);
	return ret;
}

static void nu4k_cam_remove_dbg_thread(struct nu4k_cam *priv)
{
	if (!NU4K_CAM_IS_MAIN_DEV(priv) || priv->des_link != 0)
		return;
	if (priv && priv->debug_thread) {
		pr_info("nu4k_cam: stopping debug thread...\n");
		kthread_stop(priv->debug_thread);
		priv->debug_thread = NULL;
	}
}

static int nu4k_cam_misc_open(struct inode *inode, struct file *filp)
{
	struct miscdevice *misc_dev = filp->private_data;
	struct nu4k_cam *cam;

	if (!misc_dev) {
		pr_err("Misc device not found\n");
		return -ENODEV;
	}

	// 从 miscdevice 获取包含它的结构
	cam = container_of(misc_dev, struct nu4k_cam, miscdev);

	// 保存到 file->private_data
	filp->private_data = cam;

	clk_prepare_enable(cam->clk);

	return 0;
}

static int nu4k_cam_misc_release(struct inode *inode, struct file *filp)
{
	// 清理工作
	filp->private_data = NULL;
	return 0;
}
static long nu4k_cam_misc_fs_ioctl(struct file *file, uint32_t cmd, unsigned long arg)
{
	u32 id = 0;
	printk("%s: cmd= 0x%x arg=0x%lx\n", __func__, cmd, arg);
	switch (cmd) {
		case NU4K_CAM_FS_IOCTL_CHANGE_MODE:
			if (arg >= NU4K_CAM_MODE_MAX)
				nu4k_cam_mode = NU4K_CAM_MODE_NORMAL;
			else
				nu4k_cam_mode = arg;
		break;
		case NU4K_CAM_FS_IOCTL_SET_STRM_CFG:
			nu4k_cam_cfg = arg;
			break;
		case NU4K_CAM_FS_IOCTL_SET_STRM_STAT:
			id = 0xFF & (arg >> 8);
			printk("VC %d CS didn't get  %lX frames\n", id, arg);
			if(id == 1){
				stream_state[0][0] = arg;
			}else if(id == 0){
				stream_state[0][1] = arg;
			}
			break;
		case NU4K_CAM_FS_IOCTL_HW_REG_DUMP:
			nu4k_cam_hw_reg_dump = arg;
		break;
		default:
			printk("un supported cmd:%X\n", cmd);
			break;
	}
	return 0;
}

static ssize_t nu4k_cam_misc_write(struct file *file, const char __user *buf,
			     size_t size, loff_t *ppos)
{
	struct nu4k_cam *cam_dev = file->private_data;
	struct i2c_client *client;
	unsigned char			*kbuf;
	int ret;
	i2c_packet_t *pip = NULL;

	if (!cam_dev) {
		printk("Device not initialized\n");
		return -ENODEV;
	}

	// 获取 I2C 客户端
	client = cam_dev->i2c_client;
	if (!client) {
		printk("I2C client not available\n");
		return -ENODEV;
	}

	if(client->addr != 0x16) {
		printk("to set i2c client to 0x16\n");
		return -ENODEV;
	}

	if(cam_dev->buf == NULL) {
		printk("cam_dev->buf is null\n");
		return 0;
	}

	mutex_lock(&cam_dev->lock);
	kbuf = cam_dev->buf;
	if (copy_from_user(kbuf, buf, size)) {
		printk("copy from user error\n");
		mutex_unlock(&cam_dev->lock);
		return -EFAULT;
	}

	if(size > 2)	
		fs_clear_ack(client);
	ret = fs_reg_write(client, kbuf, size);
	pip = (i2c_packet_t *)kbuf;
	if(ret == 0 && pip->cmd_info.cmd == I2C_NU4K_NU4K_DEV_RST){
		update_nu4k_s_stream_state(0);
		update_nu4k_dev_state(1);
	}
	mutex_unlock(&cam_dev->lock);
	if(ret != 0)
		return ret;

	return size;
}

static ssize_t nu4k_cam_misc_read(struct file *file, char __user *buf, size_t size,
			    loff_t *ppos)
{
	struct nu4k_cam *cam_dev = file->private_data;
	struct i2c_client *client;
	int ret;
	char *kbuf;
	u16 offset;
	u16 actual_count;

	if (!cam_dev) {
		printk("Device not initialized\n");
		return -ENODEV;
	}

	// 获取 I2C 客户端
	client = cam_dev->i2c_client;
	if (!client) {
		printk("I2C client not available\n");
		return -ENODEV;
	}

	if(client->addr != 0x16) {
		printk("to set i2c client to 0x16\n");
		return -ENODEV;
	}

	/* Decode offset (high16) + count (low16). High16 == 0 keeps the legacy
	 * default of reading at STATUS_REG (0x0001). */
	offset       = (size >> 16) & 0xFFFF;
	actual_count = size & 0xFFFF;
	if (offset == 0)
		offset = 0x0001;
	if (actual_count == 0)
		return -EINVAL;

	kbuf = kmalloc(actual_count, GFP_KERNEL);
	if (!kbuf)
		return -ENOMEM;

	mutex_lock(&cam_dev->lock);
	ret = fs_reg_read(client, kbuf, actual_count, offset);
	if (!ret) {
		if (copy_to_user(buf, kbuf, actual_count)) {
			mutex_unlock(&cam_dev->lock);
			kfree(kbuf);
			return -EFAULT;
		}
	} else {
		printk("read from i2c error\n");
		mutex_unlock(&cam_dev->lock);
		kfree(kbuf);
		return -EIO;
	}
	mutex_unlock(&cam_dev->lock);
	kfree(kbuf);
	return actual_count;
}

static const struct file_operations nu4k_cam_misc_fops = {
	.owner = THIS_MODULE,
	.open = nu4k_cam_misc_open,
	.read = nu4k_cam_misc_read,
	.release = nu4k_cam_misc_release,
	.write = nu4k_cam_misc_write,
	.unlocked_ioctl = nu4k_cam_misc_fs_ioctl,
};


static int nu4k_cam_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct device_node *node = dev->of_node;
	struct tegracam_device *tc_dev;
	struct nu4k_cam *priv;
	int err;

	printk("#######NU4K CAM probe...####\n");
	dev_info(dev, "probing v4l2 sensor @0x%x.\n",client->addr);

	if (!IS_ENABLED(CONFIG_OF) || !node)
		return -EINVAL;

	init_crc32c_table();

	priv = kzalloc(sizeof(struct nu4k_cam), GFP_KERNEL);
	if (!priv) {
			dev_err(dev, "unable to allocate memory!\n");
			return -ENOMEM;
	}

	kref_init(&priv->refcount);
	mutex_init(&priv->lock);
	mutex_init(&glock);
	priv->dev = dev;
	priv->removed = false;
	priv->dbg_thr_idle_time = dbg_thr_idle_time;

	tc_dev = kzalloc(sizeof(struct tegracam_device), GFP_KERNEL);
	if (!tc_dev) {
		kfree(priv);
		return -ENOMEM;
	}

	priv->i2c_client = tc_dev->client = client;

	priv->buffer_size = 8192;

	priv->buf = kmalloc(8192,GFP_KERNEL);
	if(!priv->buf) {
		printk("kmalloc for fs buf error\n");
		kfree(tc_dev);
		kfree(priv);
		return -ENOMEM;
	}

	i2c_set_clientdata(client, priv);

	err = nu4k_cam_board_setup(priv);
	if (err) {
		dev_err(dev, "board setup failed\n");
		kfree(priv->buf);
		kfree(tc_dev);
		kfree(priv);
		return err;
	}

	priv->miscdev.minor = MISC_DYNAMIC_MINOR;
	priv->miscdev.name = "nu4k_ir_dev";
	priv->miscdev.fops = &nu4k_cam_misc_fops;
	priv->miscdev.mode = 0666;
	priv->miscdev.parent = &client->dev;

	if (NU4K_CAM_IS_MAIN_DEV(priv) && priv->des_link == 0) {
		err = misc_register(&priv->miscdev);
		if (err) {
			dev_err(priv->dev,
					"NU4K_IR ERROR: could not register nu4k_cam device\n");
			kfree(priv->buf);
			kfree(tc_dev);
			priv->buf = NULL;
			kfree(priv);
			return err;
		}
		priv->mdev_valid = 1;
	}

	tc_dev->dev = dev;
	strncpy(tc_dev->name, "nu4k_cam", sizeof(tc_dev->name));
	tc_dev->dev_regmap_config = &sensor_regmap_config;
	tc_dev->sensor_ops = &nu4k_cam_common_ops;
	tc_dev->v4l2sd_internal_ops = &nu4k_cam_subdev_internal_ops;
	tc_dev->tcctrl_ops = &nu4k_cam_ctrl_ops;

	if (priv->des_link < 4)
		snprintf(tc_dev->name, sizeof(tc_dev->name), "nu4k_%c%u",
			 'a' + priv->des_link,
			 NU4K_CAM_IS_MAIN_DEV(priv) ? 0 : 1);

	err = tegracam_device_register(tc_dev);
	if (err) {
		dev_err(dev, "tegra camera driver registration failed\n");
		if (priv->mdev_valid)
			misc_deregister(&priv->miscdev);
		kfree(priv->buf);
		kfree(tc_dev);
		kfree(priv);
		return err;
	}

	priv->tc_dev = tc_dev;
	priv->s_data = tc_dev->s_data;
	priv->subdev = &tc_dev->s_data->subdev;
	tegracam_set_privdata(tc_dev, (void *)priv);

	dev_info(dev, "####NU4K camera I2C dev addr: 0x%x at I2C BUS%d\n", priv->i2c_client->addr, priv->i2c_client->adapter->nr);
	if (NU4K_CAM_IS_MAIN_DEV(priv) && priv->des_link < 4)
		link_main_priv[priv->des_link] = priv;
	if (NU4K_CAM_IS_MAIN_DEV(priv) && priv->des_link == 0) {
		main_dev_priv = priv;
		gmsl_path_setup(priv);
		dump_deser_regs(priv, DEFAULT_DESERIAL_ADDR >> 1);
		run_remote_setup_path(priv);
		{
			u32 ser_id = 0;

			/* Absent link A must not look "up", or ctrl init
			 * fails the probe and its video node is never created.
			 */
			if (!iic_read_reg(priv, DEFAULT_SERIAL_ADDR >> 1,
					  0x000D, &ser_id))
				atomic_or(1, &link_lock_status);
			else
				dev_info(dev, "link A not present, register video node anyway\n");
		}
	} else if (NU4K_CAM_IS_MAIN_DEV(priv)) {
		nu4k_setup_extra_link(priv);
	}
#if 0
	mutex_lock(&priv->lock);
	err = gmsl_deser_reg_setting(priv);
	if (err) {
	        dump_deser_regs(priv, DEFAULT_DESERIAL_ADDR >> 1);
		dev_err(dev, "gmsl_deser_reg_setting failed\n");
		goto err_put;
	}

	mutex_unlock(&priv->lock);
#endif
	//Create proc fs
	err = nu4k_cam_create_proc_fs(priv);
	if (err) {
		dev_err(dev, "failed to create proc fs for nu4k_cam!\n");
		if (priv->mdev_valid)
			misc_deregister(&priv->miscdev);
		priv->mdev_valid = 0;
		goto err_put;
	}
	priv->debug_enable = 1;
	err = nu4k_cam_create_dbg_thread(priv);
	if (err) {
		dev_err(dev, "failed to create debug thread for nu4k_cam\n");
		if (priv->mdev_valid)
			misc_deregister(&priv->miscdev);
		priv->mdev_valid = 0;
		nu4k_cam_remove_proc_fs(priv);
		goto err_put;
	}

	err = tegracam_v4l2subdev_register(tc_dev, true);
	if (err) {
		dev_err(dev, "tegra camera subdev registration failed\n");
		if (priv->mdev_valid)
			misc_deregister(&priv->miscdev);
		priv->mdev_valid = 0;
                nu4k_cam_remove_proc_fs(priv);
                nu4k_cam_remove_dbg_thread(priv);
		//nu4k_cam_put(priv);
		goto err_put;
	}
	dev_info(&client->dev, "Detected nu4k_cam sensor @0x%x link %c def 0x%x\n",
		 client->addr, 'A' + priv->des_link, priv->def_addr);
	return 0;

err_put:
	tegracam_device_unregister(tc_dev);
	nu4k_cam_put(priv);
	return err;

}

static void nu4k_cam_remove(struct i2c_client *client)
{
    struct camera_common_data *s_data = to_camera_common_data(&client->dev);
    struct nu4k_cam *priv = NULL;
    struct tegracam_device *tc_dev = NULL;

    if (!s_data) {
        dev_info(&client->dev, "s_data is NULL in remove\n");
        return;
    }

    priv = (struct nu4k_cam *)s_data->priv;
    if (!priv) {
        dev_info(&client->dev, "priv is NULL in remove\n");
        return;
    }

    gmsl_path_destory(priv);
    nu4k_cam_remove_proc_fs(priv);
    nu4k_cam_remove_dbg_thread(priv);

    tc_dev = priv->tc_dev;

    dev_info(&client->dev, "xinming, nu4k_cam_remove sensor @0x%x\n", client->addr);
    mutex_lock(&priv->lock);
    priv->removed = true;
    mutex_unlock(&priv->lock);

    if (priv->des_link == 0 && NU4K_CAM_IS_MAIN_DEV(priv) && priv->mdev_valid == 1)
	misc_deregister(&priv->miscdev);
    kfree(priv->buf);
    priv->buf = NULL;
    
    if (priv->s_data && priv->s_data->power && priv->s_data->power->state == SWITCH_ON) {
        dev_info(&client->dev, "Ensuring stream is stopped and IVC operations complete\n");
        nu4k_cam_stop_streaming(tc_dev);
        msleep(200);
    }

    if (tc_dev) {
        tegracam_v4l2subdev_unregister(tc_dev);
        tegracam_device_unregister(tc_dev);
    }

    nu4k_cam_put(priv);
}

static const struct i2c_device_id nu4k_cam_id[] = {
	{ "nu4k_cam", 0 },
	{ }
};

MODULE_DEVICE_TABLE(i2c, nu4k_cam_id);

static struct i2c_driver nu4k_cam_i2c_driver = {
	.driver = {
		.name = "nu4k_cam",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(nu4k_cam_of_match),
	},
	.probe = nu4k_cam_probe,
	.remove = nu4k_cam_remove,
	.id_table = nu4k_cam_id,
};

static int __init nu4k_cam_init(void)
{
    struct device_node *np = of_find_compatible_node(NULL, NULL, "xinming,nu4k_cam");
    printk("#####NU4K CAM Init........\n");
    pr_info("Node found: %p\n", np);
    if (np) pr_info("Node full name: %s\n", np->full_name);

    return i2c_add_driver(&nu4k_cam_i2c_driver);
}

static void __exit nu4k_cam_exit(void)
{
	i2c_del_driver(&nu4k_cam_i2c_driver);
}

late_initcall(nu4k_cam_init);
module_exit(nu4k_cam_exit);

MODULE_DESCRIPTION("Media Controller driver for nu4k_cam");
MODULE_AUTHOR("xinming-inc.com");
MODULE_LICENSE("GPL v2");
