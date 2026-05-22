#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <linux/input.h>
int main() {
  int fd;
  int ret = 0;
  struct input_event event;
  fd = open("/dev/input/event5", O_RDWR);
  if(fd < 0 )
  {
    printf("open error\n");
    return -1;
  }
  while (1) {
    ret = read(fd, &event, sizeof(struct input_event));
    if(ret < 0 )
  {
    printf("read error\n");
    return -1;
  }
  if(event.type == EV_ABS){
    if(event.code == ABS_X)
    {
        printf("ABS_X vlue is %d\n",event.value);
    }
  }
  }
  return ret;
}