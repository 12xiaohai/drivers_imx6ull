#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/*
 */
int main(int argc, char **argv) {
  int fd;
  char buf[6];
  int len;

  /* 2. 打开文件 */
  fd = open("/dev/ap3216c", O_RDWR);
  if (fd == -1) {
    printf("can not open file /dev/hello\n");
    return -1;
  }

  len = read(fd, buf, 6);
  printf("APP read : ");
  for (len = 0; len < 6; len++)
    /* 
	 * 将整数格式化为 ​​2 位小写十六进制​​，不足时补零。
     */
    printf("%02x ", buf[len]);	
  printf("\n");

  close(fd);

  return 0;
}
