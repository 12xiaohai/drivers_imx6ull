#include "asm/io.h"
#include "linux/gpio/consumer.h"
#include "linux/printk.h"
#include "linux/sched.h"
#include "linux/stddef.h"
#include "video/of_display_timing.h"
#include <asm/div64.h>
#include <asm/mach/map.h>
#include <linux/clk.h>
#include <linux/cpufreq.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/fb.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/string.h>

struct fb_info *my_info;
dma_addr_t phy_addr;
static u32 pseudo_palette[16];
static struct gpio_desc *bl_gpio;
static struct clk *clk_pix;
static struct clk *clk_axi;
struct device_node *display_np;
struct display_timings *timings = NULL;

static inline unsigned int chan_to_field(unsigned int chan,
                                         struct fb_bitfield *bf) {
  chan &= 0xffff;
  chan >>= 16 - bf->length;
  return chan << bf->offset;
}

/* from pxafb.c */
static int mylcd_setcolreg(unsigned regno, unsigned red, unsigned green,
                           unsigned blue, unsigned transp,
                           struct fb_info *info) {

  unsigned int val;

  /* dprintk("setcol: regno=%d, rgb=%d,%d,%d\n",
             regno, red, green, blue); */

  switch (info->fix.visual) {
  case FB_VISUAL_TRUECOLOR:
    /* true-colour, use pseudo-palette */

    if (regno < 16) {
      u32 *pal = info->pseudo_palette;

      val = chan_to_field(red, &info->var.red);
      val |= chan_to_field(green, &info->var.green);
      val |= chan_to_field(blue, &info->var.blue);

      pal[regno] = val;
    }
    break;

  default:
    return 1; /* unknown type */
  }

  return 0;
}

static struct fb_ops myfb_ops = {
    .owner = THIS_MODULE,
    .fb_setcolreg = mylcd_setcolreg,
    .fb_fillrect = cfb_fillrect,
    .fb_copyarea = cfb_copyarea,
    .fb_imageblit = cfb_imageblit,
};

struct lcd_regs {
  volatile u32 fb_base_phys;
  volatile u32 fb_xres;
  volatile u32 fb_yres;
  volatile u32 fb_bpp;
};

static volatile struct lcd_regs *my_lcd_regs;

static int mylcd_probe(struct platform_device *pdev) {
  int ret;
  int width;
  int bits_per_pixel;

  display_np = of_parse_phandle(pdev->dev.of_node, "display", 0);
  /* get common info */
  ret = of_property_read_u32(display_np, "bus-width", &width);
  ret = of_property_read_u32(display_np, "bits-per-pixel",
                             &bits_per_pixel);
  /* get timing */
  timings = of_get_display_timings(display_np);

  display_np = of_parse_phandle(pdev->dev.of_node, "display", 0);
  /* get common info */
  ret = of_property_read_u32(display_np, "bus-width", &width);
  ret = of_property_read_u32(display_np, "bits-per-pixel", &bits_per_pixel);
  /* get timing and save in struct of timings */
  timings = of_get_display_timings(display_np);
  /* get gpio from device tree */
  bl_gpio = gpiod_get(&pdev->dev, "backlight", 0);
  /* config bl_gpio as output */
  gpiod_direction_output(bl_gpio, 1);
  /* get clk from device tree */
  clk_pix = devm_clk_get(&pdev->dev, "pix");
  clk_axi = devm_clk_get(&pdev->dev, "axi");
  /* set clk rate */
  clk_set_rate(clk_pix, 50000000);
  /* enable clk */
  clk_prepare_enable(clk_axi);
  clk_prepare_enable(clk_pix);

  /* 1.1. 分配fb_info */
  my_info = framebuffer_alloc(0, NULL);

  /* 1.2. 设置fb_info */
  /* a. 设置可变参数 */
  my_info->var.xres_virtual = my_info->var.xres =
      1024; /* 单缓冲模式，虚拟分辨率与物理分辨率相等 */
  my_info->var.yres_virtual = my_info->var.yres = 600;

  my_info->var.bits_per_pixel = 16; /* rgb 565 */

  my_info->var.red.offset = 11;
  my_info->var.red.length = 5;

  my_info->var.green.offset = 5;
  my_info->var.green.length = 6;

  my_info->var.blue.offset = 0;
  my_info->var.blue.length = 5;

  /* b. 设置固定参数 */
  strlcpy(my_info->fix.id, "xiaohai-lcd",
          sizeof(my_info->fix.id)); /* 设置fb的标识字符串 */

  my_info->fix.smem_len = my_info->var.xres * my_info->var.yres *
                          my_info->var.bits_per_pixel / 8; /* fb的内存总长度 */

  my_info->fix.line_length =
      my_info->var.xres * my_info->var.bits_per_pixel / 8; /* fb的内存行长度 */

  if (my_info->var.bits_per_pixel == 24) {
    my_info->fix.smem_len = my_info->var.xres * my_info->var.yres * 4;
    my_info->fix.line_length = my_info->var.xres * 4;
  }

  my_info->screen_base = dma_alloc_wc(NULL, my_info->fix.smem_len, &phy_addr,
                                      GFP_KERNEL); /* fb的虚拟地址 */
  my_info->fix.smem_start = phy_addr;              /* fb的物理地址 */

  my_info->fix.type = FB_TYPE_PACKED_PIXELS; /* 设置fb内存的像素存储格式 */
  my_info->fix.visual = FB_VISUAL_TRUECOLOR; /* 设置fb颜色视觉类型 */

  /* c. 设置fbops */
  my_info->fbops = &myfb_ops;
  my_info->pseudo_palette = pseudo_palette;

  /* 1.3. 注册fb_info */
  register_framebuffer(my_info);

  /* 1.4. 硬件操作 */
  my_lcd_regs = ioremap(0x021C8000, sizeof(struct lcd_regs));
  my_lcd_regs->fb_base_phys = phy_addr;
  my_lcd_regs->fb_bpp = 16;
  my_lcd_regs->fb_xres = 500;
  my_lcd_regs->fb_yres = 300;

  return 0;
}

static int mylcd_remove(struct platform_device *pdev) {

  /* 2.1. 注销fb_info */
  unregister_framebuffer(my_info);
  /* 2.2. 释放fb_info */
  framebuffer_release(my_info);
  /* 2.3. 释放fb虚拟地址 */
  dma_free_wc(NULL, my_info->fix.smem_len, my_info->screen_base, phy_addr);
  iounmap(my_lcd_regs);

  return 0;
}

static const struct of_device_id mylcd_of_match[] = {
    {
        .compatible = "xiaohai,lcd_drv",
    },
    {},
};

static struct platform_driver mylcd_driver = {
    .driver =
        {
            .name = "mylcd",
            .of_match_table = mylcd_of_match,
        },
    .probe = mylcd_probe,
    .remove = mylcd_remove,
};

/* 1. 入口函数 */
static int __init lcd_drv_init(void) {
  int ret;
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  ret = platform_driver_register(&mylcd_driver);
  if (ret)
    return ret;
  return 0;
}

/* 2. 出口函数 */
static void __exit lcd_drv_exit(void) {
  printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
  platform_driver_unregister(&mylcd_driver);
}

module_init(lcd_drv_init);
module_exit(lcd_drv_exit);

MODULE_AUTHOR("xiaohai");
MODULE_LICENSE("GPL");
