#include "linux/spinlock_types.h"
#include "linux/wait.h"
#include "linux/workqueue.h"
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/string.h>      // 提供 memcpy, memset, memcmp
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/device.h>       // 包含 class 相关
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/timer.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <linux/input.h>
#define MPU6050_WHO_AM_I 0x75 //读取设备id
#define MPU_PWR_MGMT1 0x6B //控制睡眠唤醒 0x00唤醒 0x40休眠 0x80是重启复位
#define ACCEL_XOUT_H 0x3B //加速轴x轴的高8位
#define ACCEL_YOUT_H 0x3D
#define ACCEL_ZOUT_H 0x3F
#define GYRO_XOUT_H 0x43 //陀螺仪的高8位
#define GYRO_YOUT_H 0x45
#define GYRO_ZOUT_H 0x47
//timer中不可以sleep，i2c_transfer中有rk3x_i2c_xfer会崩溃
struct mpu6050_dev{
  struct i2c_client *mpu6050_client;
  struct input_dev *mpu6050_inpit_dev;
  struct timer_list mpu6050_timer_list;
  struct delayed_work  mpu6050_work;
  struct workqueue_struct *mpu6050_wq;
  s16 ax;
  s16 ay;
  s16 az;
};


//读之前要确定读取的寄存器,告诉副设备需要读哪一个寄存器
int mpu6050_read_reg(u8 reg_aaddr ,struct i2c_client *client,s16 *val)
{
  int ret;
  u8 buf[2];
  struct i2c_msg msgs[2] = {
     {
      .addr = client->addr,
      .flags = 0,//写操作
      .len = 1,
      .buf = &reg_aaddr,
    },
    {
      .addr = client->addr,
      .flags = I2C_M_RD,//读操作
      .len = 2,
      .buf = buf,
    },
  };
  ret = i2c_transfer(client->adapter, msgs, 2);
  if (ret != 2)
    return -EIO;
  *val = (buf[0] << 8) | buf[1];
  return 0;
}


//len是字节数
//协议决定第一个字节是写入的地址
int mpu6050_write_reg(u8 reg_addr,u8 data,struct i2c_client *client)
{
  int ret;
  u8 buf[256];
  struct i2c_msg msgs[] = {
    [0] = {
      .addr = client->addr,
      .flags = 0,//写操作
      .len = 2,
      .buf = buf,
    },
    };
  buf[0] = reg_addr;
  buf[1] = data;
  ret = i2c_transfer(client->adapter, msgs, 1);
  if (ret != 1)
    return -EIO;
  return 0;
}


static void mpu_work(struct work_struct *work)
{
  int ret;
  struct mpu6050_dev *mympu_dev = container_of(work, struct mpu6050_dev, mpu6050_work.work);
  //读取寄存器数据
  ret = mpu6050_read_reg(ACCEL_XOUT_H,mympu_dev->mpu6050_client,&mympu_dev->ax);
  if(ret < 0)
  {
    printk("read accel x error\n");
  }
  ret = mpu6050_read_reg(ACCEL_YOUT_H,mympu_dev->mpu6050_client,&mympu_dev->ay);
  if(ret < 0)
  {
    printk("read accel y error\n");
  }
  ret = mpu6050_read_reg(ACCEL_ZOUT_H,mympu_dev->mpu6050_client,&mympu_dev->az);
  if(ret < 0)
  {
    printk("read accel z error\n");
  }
  //input上报
  input_event(mympu_dev->mpu6050_inpit_dev, EV_ABS, ABS_X, mympu_dev->ax);
  input_event(mympu_dev->mpu6050_inpit_dev, EV_ABS, ABS_Y, mympu_dev->ay);
  input_event(mympu_dev->mpu6050_inpit_dev, EV_ABS, ABS_Z, mympu_dev->az);
  input_event(mympu_dev->mpu6050_inpit_dev, EV_SYN, SYN_REPORT, 0);

  queue_delayed_work(mympu_dev->mpu6050_wq,&mympu_dev->mpu6050_work,msecs_to_jiffies(100));
}

int mpu6050_probe(struct i2c_client *client) {
  int ret = 0;
  struct mpu6050_dev *mympu_dev;
  mympu_dev = devm_kzalloc(&client->dev,sizeof(*mympu_dev),GFP_KERNEL);
  i2c_set_clientdata(client, mympu_dev);
  mympu_dev->mpu6050_client = client;
  printk("this is mpu6050_probe addr=0x%x\n", client->addr);
  //复位
  mpu6050_write_reg(MPU_PWR_MGMT1,0x80,client);
  msleep(100);
  //唤醒
  mpu6050_write_reg(MPU_PWR_MGMT1,0x00,client);
  msleep(20);
  //输入子系统
  //初始化input结构体
  mympu_dev->mpu6050_inpit_dev = devm_input_allocate_device(&client->dev);
if (!mympu_dev->mpu6050_inpit_dev) {
    dev_err(&client->dev, "input_allocate_device error\n");
    return -ENOMEM;
}
  //设置设备名称
  mympu_dev->mpu6050_inpit_dev->name = "mpu6050_dev";
  //设置支持事件类型
  //设置为绝对坐位事件,加速度计和陀螺仪都是使用这个
  __set_bit(EV_ABS,mympu_dev->mpu6050_inpit_dev->evbit);
  //input_set_abs_params中包含设置了__set_bit(ABS_X,mympu_dev->mpu6050_inpit_dev->absbit);
  input_set_abs_params(mympu_dev->mpu6050_inpit_dev, ABS_X, -32768, 32767, 0, 0);
  input_set_abs_params(mympu_dev->mpu6050_inpit_dev, ABS_Y, -32768, 32767, 0, 0);
  input_set_abs_params(mympu_dev->mpu6050_inpit_dev, ABS_Z, -32768, 32767, 0, 0);
  ret = input_register_device(mympu_dev->mpu6050_inpit_dev);
  if (ret < 0) {
      printk("input_register_device errorx\n");
      return -1;
  }
  //工作队列
  mympu_dev->mpu6050_wq = create_singlethread_workqueue("mpu6050_wq");
  if (!mympu_dev->mpu6050_wq)
    return -ENOMEM;
  INIT_DELAYED_WORK(&mympu_dev->mpu6050_work, mpu_work);

queue_delayed_work(mympu_dev->mpu6050_wq,&mympu_dev->mpu6050_work,msecs_to_jiffies(100));
  return 0;
}
int mpu6050_remove(struct i2c_client *client) {
  struct mpu6050_dev *mympu_dev = i2c_get_clientdata(client);
  printk("this is mpu6050_remove\n");
  cancel_delayed_work_sync(&mympu_dev->mpu6050_work);
  destroy_workqueue(mympu_dev->mpu6050_wq);
  return 0;
}
const struct of_device_id mpu6050_of_table[] = {{.compatible = "myMPU6050"},
                                                {}};
MODULE_DEVICE_TABLE(of, mpu6050_of_table);
struct i2c_driver mpu_i2c_driver = {
    .probe_new = mpu6050_probe,
    .remove = mpu6050_remove,
    .driver =
        {
            .name = "mympu6050",
            .owner = THIS_MODULE,
            .of_match_table = mpu6050_of_table,
        },
};


static int __init my_mpu6050_init(void) {
  int ret;
  printk("this is my_mpu6050_init\n");
  ret = i2c_add_driver(&mpu_i2c_driver);
  if (ret < 0) {
    printk("i2c_add_driver error\n");
    return ret;
  }
  return 0;
}


static void my_mpu6050_exit(void) {
  printk("this is my_mpu6050_exit\n");
  i2c_del_driver(&mpu_i2c_driver);
}

module_init(my_mpu6050_init);
module_exit(my_mpu6050_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ding");
MODULE_VERSION("v1.0");