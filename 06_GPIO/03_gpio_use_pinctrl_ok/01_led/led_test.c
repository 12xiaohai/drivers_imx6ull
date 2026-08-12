#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

int fd;
char status;

int main(int argc, char **argv) {
  if (argc != 3) {
    printf("Usage: %s <dev> <on | off>\n", argv[0]);
    return -1;
  }
  fd = open(argv[1], O_RDWR);
  if (fd == -1) {
    printf("can not open file %s\n", argv[0]);
    return -1;
  }
  if (0 == strcmp(argv[2], "on")) {
    status = 1;
    write(fd, &status, 1);
  }
  else {
    status = 0;
    write(fd, &status, 1);
  }
  close(fd);
  return 0;
}