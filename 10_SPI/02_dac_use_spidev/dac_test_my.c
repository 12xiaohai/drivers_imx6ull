#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

#define SPI_DEVICE "/dev/spidev0.0"
#define MAX_BRIGHTNESS 1023

int fd;
int running = 1;

void signal_handler(int sig) {
  running = 0;
  printf("\n正在退出程序...\n");
}

int set_dac_value(unsigned int dac_value) {
  unsigned int val = dac_value;
  struct spi_ioc_transfer xfer[1];
  unsigned char tx_buf[2];
  unsigned char rx_buf[2];

  if (dac_value > MAX_BRIGHTNESS) {
    printf("错误：DAC值超出范围 (0-%d)\n", MAX_BRIGHTNESS);
    return -1;
  }

  val <<= 2;
  val &= 0xFFC;

  tx_buf[0] = (val >> 8) & 0xFF;
  tx_buf[1] = val & 0xFF;

  memset(xfer, 0, sizeof xfer);
  xfer[0].tx_buf = (unsigned long)tx_buf;
  xfer[0].rx_buf = (unsigned long)rx_buf;
  xfer[0].len = 2;

  int status = ioctl(fd, SPI_IOC_MESSAGE(1), xfer);
  if (status < 0) {
    printf("SPI传输失败\n");
    return -1;
  }

  return 0;
}

// 简化的呼吸灯效果（不使用sin函数）
void breathing_effect(int duration_ms) {
  printf("呼吸灯效果启动... (Ctrl+C退出)\n");

  int steps = duration_ms / 20;
  int half_steps = steps / 2;

  while (running) {
    // 上升阶段
    for (int i = 0; running && i <= half_steps; i++) {
      int brightness = (i * MAX_BRIGHTNESS) / half_steps;
      set_dac_value(brightness);
      printf("亮度: %d/%d\r", brightness, MAX_BRIGHTNESS);
      fflush(stdout);
      usleep(20000);
    }

    // 下降阶段
    for (int i = half_steps; running && i >= 0; i--) {
      int brightness = (i * MAX_BRIGHTNESS) / half_steps;
      set_dac_value(brightness);
      printf("亮度: %d/%d\r", brightness, MAX_BRIGHTNESS);
      fflush(stdout);
      usleep(20000);
    }
  }
}

// 渐变效果
void fade_effect(int start, int end, int duration_ms) {
  printf("渐变: %d -> %d\n", start, end);

  int steps = duration_ms / 10;
  for (int i = 0; running && i <= steps; i++) {
    int brightness = start + (end - start) * i / steps;

    if (set_dac_value(brightness) == 0) {
      printf("亮度: %d/%d\r", brightness, MAX_BRIGHTNESS);
      fflush(stdout);
    }
    usleep(10000);
  }
  printf("\n");
}

// 手动控制模式
void manual_control() {
  printf("手动控制模式 - 输入亮度值 (0-1023), 'q'退出\n");

  char input[10];
  while (running) {
    printf("亮度 > ");
    if (fgets(input, sizeof(input), stdin) == NULL)
      break;

    if (input[0] == 'q' || input[0] == 'Q')
      break;

    int brightness = atoi(input);
    if (brightness < 0)
      brightness = 0;
    if (brightness > MAX_BRIGHTNESS)
      brightness = MAX_BRIGHTNESS;

    if (set_dac_value(brightness) == 0) {
      printf("设置亮度: %d\n", brightness);
    }
  }
}

// 演示模式
void demo_mode() {
  printf("=== LED亮度演示 ===\n");

  // 渐亮
  fade_effect(0, MAX_BRIGHTNESS, 2000);
  usleep(1000000);

  // 渐暗
  fade_effect(MAX_BRIGHTNESS, 0, 2000);
  usleep(1000000);

  // 呼吸灯效果
  breathing_effect(3000);

  // 返回低亮度
  set_dac_value(100);
  printf("演示结束，保持低亮度\n");
}

int main(int argc, char **argv) {
  signal(SIGINT, signal_handler);
  signal(SIGTERM, signal_handler);

  fd = open(SPI_DEVICE, O_RDWR);
  if (fd < 0) {
    printf("无法打开SPI设备 %s\n", SPI_DEVICE);
    return 1;
  }

  printf("TLC5615 LED亮度控制器已启动\n");
  printf("设备: %s\n", SPI_DEVICE);
  printf("最大亮度: %d\n", MAX_BRIGHTNESS);
  printf("按Ctrl+C退出程序\n\n");

  if (argc == 2) {
    // 命令行参数模式
    int brightness = atoi(argv[1]);
    if (brightness < 0)
      brightness = 0;
    if (brightness > MAX_BRIGHTNESS)
      brightness = MAX_BRIGHTNESS;

    if (set_dac_value(brightness) == 0) {
      printf("设置固定亮度: %d\n", brightness);
      printf("按Ctrl+C退出\n");

      while (running) {
        sleep(1);
      }
    }
  } else {
    // 交互模式
    printf("选择模式:\n");
    printf("1. 演示模式\n");
    printf("2. 手动控制\n");
    printf("3. 呼吸灯\n");
    printf("选择: ");

    char choice;
    scanf(" %c", &choice);

    switch (choice) {
    case '1':
      demo_mode();
      break;
    case '2':
      manual_control();
      break;
    case '3':
      breathing_effect(4000);
      break;
    default:
      printf("使用默认演示模式\n");
      demo_mode();
      break;
    }
  }

  // 程序退出前关闭LED
  set_dac_value(0);
  printf("LED已关闭\n");

  close(fd);
  return 0;
}