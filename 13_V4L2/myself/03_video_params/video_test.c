#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/types.h> /* for videodev2.h */
#include <linux/videodev2.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <syslog.h>
#include <unistd.h>

/* ./video_test </dev/videoX> */

int main(int argc, char **argv) {
  int fd;
  static struct v4l2_fmtdesc fmtdesc;
  static struct v4l2_frmsizeenum fsenum;
  int fmt_index = 0;
  int frame_index = 0;

  if (argc != 2) {
    printf("Usage: %s </dev/videoX>, print format detail for video devices\n",
           argv[0]);
    return -1;
  }

  /* open */
  fd = open(argv[1], O_RDWR);
  if (fd < 0) {
    printf("can not open %s \n", argv[1]);
  }
  while (1) {
    /* 枚举格式 */
    fmtdesc.index = fmt_index;
    fmtdesc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(fd, VIDIOC_ENUM_FMT, &fmtdesc) != 0) {
      break;
    }
    frame_index = 0;
    while (1) {
      /* 枚举这种格式所支持的帧大小 */
      fsenum.index = frame_index;
      fsenum.pixel_format = fmtdesc.pixelformat;
      if (ioctl(fd, VIDIOC_ENUM_FRAMESIZES, &fsenum) == 0) {
        printf("format %s,%d,framesize %d: %d x %d\n", fmtdesc.description,
               fmtdesc.pixelformat, frame_index, fsenum.discrete.width,
               fsenum.discrete.height);
      } else {
        break;
      }
      frame_index++;
    }
    fmt_index++;
  }

  return 0;
}
