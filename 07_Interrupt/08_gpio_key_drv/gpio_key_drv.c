/*
 * 文件名：gpio_key_drv.c
 * 描述：加入定时器功能的按键驱动
 * 作者：xiaohai
 * 邮箱：t927456729@gmail.com
 * 版本：1.0
 * 日期：2025-08-19
 */

#include "asm/gpio.h"
#include "linux/blkdev.h"
#include "linux/device.h"
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio_keys.h>
#include <linux/init.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/poll.h>
#include <linux/proc_fs.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/sysctl.h>
#include <linux/timer.h>
#include <linux/workqueue.h>

/* 定义gpio_key结构体 用于存储GPIO的相关信息 */
struct gpio_key {
  int gpio;                 /* GPIO编号 */
  struct gpio_desc *gpiod;  /* GPIO描述符 */
  int irq;                  /* 中断号 */
  enum of_gpio_flags flags; /* GPIO标志位 */
  struct timer_list timer;  /* 定时器 */
};

struct gpio_key *gpio_keys; //创建一个存储GPIO信息的结构体对象
struct class *gpio_key_class; //创建一个类对象用于自动创建设备节点
int major = 0;                // 主设备号

/* 环形缓冲区 */
#define BUF_LEN 128
static int g_keys[BUF_LEN];
static int r, w;

struct fasync_struct *button_fasync;

#define NEXT_POS(x) ((x + 1) % BUF_LEN)

static bool is_key_buf_empty(void) { return (r == w); }

static bool is_key_buf_full(void) { return (r == NEXT_POS(w)); }

static void put_key(int key) {
  if (!is_key_buf_full()) {
    g_keys[w] = key;
    w = NEXT_POS(w);
  }
}

static int get_key(void) {
  int key = 0;
  if (!is_key_buf_empty()) {
    key = g_keys[r];
    r = NEXT_POS(r); // 环形缓冲区读指针后移
  }
  return key;
}

static DECLARE_WAIT_QUEUE_HEAD(gpio_key_wait); // 定义等待队列头

static void key_timer_expire(unsigned long data) {
  /* data ==> gpio */
  struct gpio_key *gpio_key = (struct gpio_key *)data;
  int val;
  int key;

  val = gpiod_get_value((struct gpio_desc *)gpio_key->gpiod);

  printk("key_timer_expire key %d %d\n", gpio_key->gpio, val);
  key = (gpio_key->gpio << 4) | val;
  put_key(key);
  wake_up_interruptible(&gpio_key_wait);
  kill_fasync(&button_fasync, SIGIO, POLL_IN);
}

/* 8、实现file_operation结构体中的各类函数 */
ssize_t gpio_key_read(struct file *file, char __user *buffer, size_t size,
                      loff_t *offset) {
  int key;
  int err;
  printk("%s %s line %d\n", __FILE__, __func__, __LINE__);
  /* 处理非阻塞读取 */
  if (is_key_buf_empty() && (file->f_flags & O_NONBLOCK)) {
    return -EAGAIN; // 非阻塞读取时 缓冲区为空 直接返回-1
  }
  /* 进入等待状态，等待缓冲区有数据 */
  wait_event_interruptible(gpio_key_wait,
                           !is_key_buf_empty()); // 阻塞等待按键事件
  /* 从缓冲区获取按键值 */
  key = get_key();
  err = copy_to_user(buffer, &key, 4);
  return 4;
};

static unsigned int gpio_key_drv_poll(struct file *fp, poll_table *wait) {
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  poll_wait(fp, &gpio_key_wait, wait);
  return is_key_buf_empty() ? 0 : POLLIN | POLLRDNORM;
}

static int gpio_key_drv_fasync(int fd, struct file *file, int on) {
  if (fasync_helper(fd, file, on, &button_fasync) >= 0)
    return 0;
  else
    return -EIO;
}

/* 7、定义文件操作结构体 */
struct file_operations gpio_key_fops = {
    .owner = THIS_MODULE,
    .read = gpio_key_read,
    .poll = gpio_key_drv_poll,
    .fasync = gpio_key_drv_fasync,
};

/* 6、实现中断处理函数 */
irqreturn_t gpio_key_irq_100ask(int irq, void *dev_id) {
  struct gpio_key *gpio_key = dev_id;
  printk("gpio_key_isr key %d irq happened\n", gpio_key->gpio);
  mod_timer(&gpio_key->timer, jiffies + msecs_to_jiffies(20)); // 20ms后到期
  return IRQ_HANDLED;
};

/* 4、实现platform_driver的probe函数 完成设备的初始化*/
int gpio_key_probe(struct platform_device *pdev) {
  int count;
  int i;
  enum of_gpio_flags flags;
  int err;
  struct device_node *node = pdev->dev.of_node; // 初始化设备节点
  printk("%s %s line %d\n", __FILE__, __func__, __LINE__);
  // 获取gpio数量，获取完数量之后呢？分配内存，用于存储GPIO的相关信息，例如GPIO编号，中断号等
  count = of_gpio_count(node);
  // 把获取的gpio数量乘以结构体大小，分配内存，并且大小都为0，后续可以通过gpio_keys[i]来访问和操作这块内存的数据
  gpio_keys = kzalloc(sizeof(struct gpio_key) * count, GFP_KERNEL);
  /* 遍历设备树中的每个GPIO节点 */
  for (i = 0; i < count; i++) {
    // 从设备树节点中获取gpio的编号
    gpio_keys[i].gpio = of_get_gpio_flags(node, i, &flags);
    if (gpio_keys[i].gpio < 0) {
      printk("%s %s line %d, of_get_gpio_flags fail\n", __FILE__, __FUNCTION__,
             __LINE__);
      return -1;
    }

    // 保存gpio描述符到gpio_keys数组中
    gpio_keys[i].gpiod = gpio_to_desc(gpio_keys[i].gpio);
    // 将gpio编号转换为中断号并保存到gpio_keys数组中的irq变量中
    gpio_keys[i].irq = gpio_to_irq(gpio_keys[i].gpio);
    // 保存gpio标志位到gpio_keys数组中
    gpio_keys[i].flags = flags & OF_GPIO_ACTIVE_LOW;
    // 设置定时器
    setup_timer(&gpio_keys[i].timer, key_timer_expire,
                (unsigned long)&gpio_keys[i]);
    // 定时器到期时间设置为最大避免添加定时器后就会超时
    gpio_keys[i].timer.expires = ~0;
    add_timer(&gpio_keys[i].timer); // 添加定时器
  };

  for (i = 0; i < count; i++) {
    //申请中断资源，作用是将指定的中断号与对应的中断处理函数关联起来当中断号对应的硬件中断发生时，内核就会调用注册的中断处理函数
    err = request_irq(
        gpio_keys[i].irq, gpio_key_irq_100ask,
        IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING, "100ask_gpio_key",
        &gpio_keys
            [i]); //当发生中断irq时内核会调用gpio_key_irq_100ask函数,并把参数传递给&gpio_keys[i]
  }

  // 注册字符设备驱动
  major = register_chrdev(0, "100ask_gpio_key", &gpio_key_fops);
  // 自动创建设备节点
  gpio_key_class = class_create(THIS_MODULE, "100ask_gpio_key_class");
  device_create(gpio_key_class, NULL, MKDEV(major, 0), NULL, "100ask_gpio_key");
  return 0;
};

/* 5、实现platform_driver的remove函数 */
int gpio_key_remove(struct platform_device *pdev) {
  int count;
  int i;
  struct device_node *node = pdev->dev.of_node;
  device_destroy(gpio_key_class, MKDEV(major, 0));
  class_destroy(gpio_key_class);
  unregister_chrdev(major, "100ask_gpio_key");
  count = of_gpio_count(node); // 从设备树节点中获取gpio的数量
  for (i = 0; i < count; i++) {
    free_irq(gpio_keys[i].irq, &gpio_keys[i]);
    del_timer(&gpio_keys[i].timer);
  }
  return 0;
};

/* 定义button_of_match 用于匹配设备树中的compatible属性 即设备节点*/
static const struct of_device_id button_of_match[] = {
    {.compatible = "100ask,gpio_key"},
    {},
};

/* 1、定义platform_driver 结构体*/
static struct platform_driver gpio_key_driver = {
    .probe = gpio_key_probe,
    .remove = gpio_key_remove,
    .driver =
        {
            .name = "gpio_key",
            .of_match_table = button_of_match,
        },
};

/* 2、在入口函数注册platform_driver */
static int __init gpio_key_init(void) {
  printk("%s %s line %d\n", __FILE__, __func__, __LINE__);
  return platform_driver_register(&gpio_key_driver);
}

/* 3、在出口函数注销platform_driver */
static void __exit gpio_key_exit(void) {
  printk("%s %s line %d\n", __FILE__, __func__, __LINE__);
  platform_driver_unregister(&gpio_key_driver);
}

/* 4、定义module_init和module_exit */
module_init(gpio_key_init);
module_exit(gpio_key_exit);
MODULE_LICENSE("GPL");