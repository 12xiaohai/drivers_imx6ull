#include "linux/err.h"
#include "linux/export.h"
#include "linux/kdev_t.h"
#include "linux/stddef.h"
#include <linux/module.h>

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/gpio/consumer.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kmod.h>
#include <linux/major.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/stat.h>
#include <linux/tty.h>

static struct gpio_desc *led_gpio;
static int major = 0;
static struct class *led_class;

static ssize_t led_drv_read(struct file *file, char __user *buf, size_t size,
                            loff_t *offset) {
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  return 0;
}

static ssize_t led_drv_write(struct file *file, const char __user *buf,
                             size_t size, loff_t *offset) {
  int err;
  char status; /* logic value */

  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  err = copy_from_user(&status, buf, 1);

  gpiod_set_value(led_gpio, status);

  return 1;
}

static int led_drv_open(struct inode *node, struct file *file) {

  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

  gpiod_direction_output(led_gpio, 0);

  return 0;
}

static int led_drv_close(struct inode *node, struct file *file) {
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  return 0;
}

const struct file_operations led_drv = {
    .owner = THIS_MODULE,
    .open = led_drv_open,
    .read = led_drv_read,
    .write = led_drv_write,
    .release = led_drv_close,
};

int chip_demo_gpio_probe(struct platform_device *pdev) {
  printk("%s %s line %d", __FILE__, __FUNCTION__, __LINE__);
  led_gpio = gpiod_get(&pdev->dev, "led", 0);
  if (IS_ERR(led_gpio)) {
    dev_err(&pdev->dev, "Failed to get GPIO for led\n");
    return PTR_ERR(led_gpio);
  }
  major = register_chrdev(0, "xiaohai_led", &led_drv);
  led_class = class_create(THIS_MODULE, "xiaohai_led_class");
  if (IS_ERR(led_class)) {
    printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
    unregister_chrdev(major, "xiaohai_led");
    gpiod_put(led_gpio);
    return PTR_ERR(led_class);
  }
  device_create(led_class, NULL, MKDEV(major, 0), NULL, "xiaohai_led");
  return 0;
};

int chip_demo_gpio_remove(struct platform_device *pdev) {
  device_destroy(led_class, MKDEV(major, 0));
  class_destroy(led_class);
  unregister_chrdev(major, "xiaohai_led");
  gpiod_put(led_gpio);
  return 0;
};

static const struct of_device_id xiaohai_leds[] = {
    {.compatible = "xiaohai,leddrv"},
    {},
};

/* 1. 定义platform_driver */
static struct platform_driver chip_demo_gpio_driver = {
    .probe = chip_demo_gpio_probe,
    .remove = chip_demo_gpio_remove,
    .driver =
        {
            .name = "xiaohai_led",
            .of_match_table = xiaohai_leds,
        },
};

static int __init led_init(void) {
  int err;

  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

  err = platform_driver_register(&chip_demo_gpio_driver);

  return err;
}

static void __exit led_exit(void) {
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

  platform_driver_unregister(&chip_demo_gpio_driver);
}

module_init(led_init);
module_exit(led_exit);

MODULE_LICENSE("GPL");
