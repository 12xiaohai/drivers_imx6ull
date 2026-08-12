#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/platform_device.h>

static struct input_dev *g_input_dev;
static int g_irq;

static irqreturn_t input_dev_demo_isr(int irq, void *dev_id) {
  struct input_dev *input_dev = (struct input_dev *)dev_id;
  input_sync(input_dev);
  return IRQ_HANDLED;
}

static int input_dev_demo_probe(struct platform_device *pdev) {
  struct device *dev = &pdev->dev;
  int irq_num, error;

  dev_info(dev, "Probing input_dev_demo device\n");

  /* 检查设备树节点 */
  if (!dev->of_node) {
    dev_err(dev, "No device tree node found\n");
    return -ENODEV;
  }

  /* 分配 input_dev */
  g_input_dev = devm_input_allocate_device(dev);
  if (!g_input_dev) {
    dev_err(dev, "Failed to allocate input device\n");
    return -ENOMEM;
  }

  /* 设置 input_dev */
  g_input_dev->name = "input_dev_demo";
  g_input_dev->phys = "input_dev_demo";
  g_input_dev->dev.parent = dev;

  /* 设置事件类型 */
  __set_bit(EV_KEY, g_input_dev->evbit);
  __set_bit(EV_ABS, g_input_dev->evbit);
  __set_bit(BTN_TOUCH, g_input_dev->keybit);
  __set_bit(ABS_MT_POSITION_X, g_input_dev->absbit);
  __set_bit(ABS_MT_POSITION_Y, g_input_dev->absbit);
  input_set_abs_params(g_input_dev, ABS_MT_POSITION_X, 0, 0xffff, 0, 0);
  input_set_abs_params(g_input_dev, ABS_MT_POSITION_Y, 0, 0xffff, 0, 0);

  /* 注册 input_dev */
  error = input_register_device(g_input_dev);
  if (error) {
    dev_err(dev, "Failed to register input device\n");
    return error;
  }

  /* 获取中断号 */
  irq_num = platform_get_irq(pdev, 0);
  if (irq_num < 0) {
    dev_err(dev, "Failed to get IRQ: %d\n", irq_num);
    return irq_num;
  }
  dev_info(dev, "Using IRQ number: %d\n", irq_num);

  /* 申请中断 */
  error = request_irq(irq_num, input_dev_demo_isr, IRQF_TRIGGER_RISING,
                      "input_dev_demo_irq", g_input_dev);
  if (error) {
    dev_err(dev, "Failed to request IRQ\n");
    return error;
  }

  g_irq = irq_num;
  return 0;
}

static int input_dev_demo_remove(struct platform_device *pdev) {
  free_irq(g_irq, g_input_dev);
  input_unregister_device(g_input_dev);
  return 0;
}

static const struct of_device_id input_dev_demo_of_match[] = {
    {.compatible = "xiaohai,input_dev_demo"},
    {},
};

MODULE_DEVICE_TABLE(of, input_dev_demo_of_match);

static struct platform_driver input_dev_demo_driver = {
    .probe = input_dev_demo_probe,
    .remove = input_dev_demo_remove,
    .driver =
        {
            .name = "input_dev_demo",
            .of_match_table = input_dev_demo_of_match,
        },
};

module_platform_driver(input_dev_demo_driver);
MODULE_LICENSE("GPL");