// SPDX-License-Identifier: GPL-2.0-only
// SPDX-FileCopyrightText: Copyright (c) 2017-2023, NVIDIA CORPORATION & AFFILIATES.  All rights reserved.

#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/mm.h>
#include <linux/sched.h>
#include <linux/init.h>
#include <linux/cdev.h>
#include <asm/io.h>
#include <asm/uaccess.h>
#include <linux/timer.h>
#include <asm/atomic.h>
#include <linux/slab.h>
#include <linux/device.h>
#include <linux/mailbox_client.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/tegra-aon.h>
#include <linux/delay.h>

#define TX_BLOCK_PERIOD	100
#define IVC_FRAME_SIZE	64

struct tegra_aon_ivc_echo_data {
	struct mbox_client cl;
	struct mbox_chan *mbox;
	char rx_data[IVC_FRAME_SIZE];
};

static dev_t ndev;
static struct cdev cdev;
static struct class *ivcchar_class;
static struct tegra_aon_ivc_echo_data *drvdata;
static wait_queue_head_t inq;
bool gmsl_cfg_rx_data_done = false;


static ssize_t tegra_aon_ivc_echo_show(struct device *dev,
        struct device_attribute *attr, char *buf)
{
    drvdata = dev_get_drvdata(dev);
	memcpy(buf, drvdata->rx_data, IVC_FRAME_SIZE);

	return IVC_FRAME_SIZE;
}

static ssize_t tegra_aon_ivc_echo_tx(struct device *dev,
        struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct tegra_aon_mbox_msg msg;
    int ret;
    drvdata = dev_get_drvdata(dev);

	if (count > IVC_FRAME_SIZE) {
        dev_err(dev, "Message is greater than the frame size %d\n",
							IVC_FRAME_SIZE);
        return -EINVAL;
    }

    msg.length = count;
    msg.data = (void *)buf;
    ret = mbox_send_message(drvdata->mbox, (void *)&msg);
    if (ret < 0)
        dev_err(dev, "mbox_send_message failed %d\n", ret);

    return count;
}

static const DEVICE_ATTR(data_channel, S_IRUGO | S_IWUSR,
                tegra_aon_ivc_echo_show, tegra_aon_ivc_echo_tx);

static ssize_t gmsl_cfg_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
    while (!gmsl_cfg_rx_data_done)
    {
        if (filp->f_flags & O_NONBLOCK)
            return -EAGAIN;
        if(wait_event_interruptible(inq,gmsl_cfg_rx_data_done) != 0)
            return -ERESTARTSYS;

    }

    if(copy_to_user(buf, drvdata->rx_data, IVC_FRAME_SIZE))
    {
        printk(KERN_ERR "copy_to_user fail\n");
        return -EINVAL;
    }
    gmsl_cfg_rx_data_done = false;
    return IVC_FRAME_SIZE;
}
static ssize_t gmsl_cfg_write(struct file *fp, const char __user *buf,
                    size_t count, loff_t *offset)
{
    struct tegra_aon_mbox_msg msg;
    int ret;
    char tmp[64];
    if (count > IVC_FRAME_SIZE) {
        printk(KERN_ERR "Message is greater than the frame size %d\n",IVC_FRAME_SIZE);
        return -EINVAL;
    }
    msg.length = count;
    msg.data = tmp;
    ret = copy_from_user(msg.data, buf, count);
    if(ret){
        printk(KERN_ERR "copy_from_user fail, %d\n", ret);
        return -EACCES;
    }
    ret = mbox_send_message(drvdata->mbox, (void *)&msg);
    if (ret < 0)
        printk(KERN_ERR "mbox_send_message failed %d\n", ret);

    return count;
}

static const struct file_operations gmsl_cfg_fops =
{
    .owner = THIS_MODULE,
    .read = gmsl_cfg_read,
    .write = gmsl_cfg_write,
};

static void tegra_aon_ivc_echo_rx(struct mbox_client *cl, void *data)
{
    struct tegra_aon_mbox_msg *msg = data;
    udelay(30);
    drvdata = container_of(cl,
                    struct tegra_aon_ivc_echo_data,
                    cl);
    memcpy(drvdata->rx_data, msg->data, IVC_FRAME_SIZE);
    gmsl_cfg_rx_data_done = true;
    wake_up(&inq);
}

static int tegra_aon_ivc_gmsl_cfg_probe(struct platform_device *pdev)
{
	int ret;
	int err;
    struct device *dev = &pdev->dev;

    drvdata = devm_kzalloc(dev, sizeof(*drvdata), GFP_KERNEL);
    if (!drvdata)
        return -ENOMEM;
    dev_set_drvdata(dev, drvdata);
    drvdata->cl.dev = dev;
    drvdata->cl.tx_block = true;
    drvdata->cl.tx_tout = TX_BLOCK_PERIOD;
    drvdata->cl.knows_txdone = false;
    drvdata->cl.rx_callback = tegra_aon_ivc_echo_rx;
    drvdata->mbox = mbox_request_channel(&drvdata->cl, 0);
    if (IS_ERR(drvdata->mbox)) {
        ret = PTR_ERR(drvdata->mbox);
        if (ret != -EPROBE_DEFER)
            dev_err(dev, "mbox_request_channel failed. Error %d\n",
                                    ret);
        return ret;
    }

	ret = device_create_file(dev, &dev_attr_data_channel);
	if (ret) {
		dev_err(dev, "Failed to create device file. Error %d\n", ret);
		mbox_free_channel(drvdata->mbox);
		return ret;
	}
	

    err = alloc_chrdev_region(&ndev, 0, 1, "ivc_gmsl_cfg_channel");
    if(err < 0)
        return err;
    printk("%s: major=%d, minor=%d\n", __func__, MAJOR(ndev), MINOR(ndev));

    ivcchar_class = class_create("ivc_calss_gmsl_cfg");
    if (IS_ERR(ivcchar_class)) {
        pr_alert("cyt ivcchar: failed to create class\n");
        err = PTR_ERR(ivcchar_class);
        goto init_err_class;
    }
    device_create(ivcchar_class, NULL, ndev, NULL, "ivc_gmsl_cfg_channel");

    cdev_init(&cdev, &gmsl_cfg_fops);
    cdev.owner = THIS_MODULE;
    err = cdev_add(&cdev, ndev, 1);
    init_waitqueue_head(&inq);
    if(err < 0)
        return err;

    return 0;
init_err_class:
    unregister_chrdev_region(ndev, 1);
    return err;

	return 0;
}

static int tegra_aon_ivc_gmsl_cfg_remove(struct platform_device *pdev)
{
    struct tegra_aon_ivc_echo_data *drvdata = dev_get_drvdata(&pdev->dev);

    device_remove_file(&pdev->dev, &dev_attr_data_channel);
    mbox_free_channel(drvdata->mbox);
	
	cdev_del(&cdev);
    device_destroy(ivcchar_class,ndev);
    class_destroy(ivcchar_class);
    unregister_chrdev_region(ndev, 1);

    return 0;
}

static const struct of_device_id tegra_aon_ivc_gmsl_cfg_match[] = {
    { .compatible = "nvidia,tegra186-aon-ivc-gmsl-cfg", },
    { },
};
MODULE_DEVICE_TABLE(of, tegra_aon_ivc_gmsl_cfg_match);

static struct platform_driver tegra_aon_ivc_gmsl_cfg_driver = {
    .probe = tegra_aon_ivc_gmsl_cfg_probe,
    .remove = tegra_aon_ivc_gmsl_cfg_remove,
    .driver = {
        .name = "tegra-aon-ivc-gmsl-cfg",
        .of_match_table = tegra_aon_ivc_gmsl_cfg_match,
    },
};
module_platform_driver(tegra_aon_ivc_gmsl_cfg_driver);
MODULE_LICENSE("GPL v2");
