#ifndef USBINPUT_H
#define USBINPUT_H

#define USBINPUT_RPC_ID   0x50545354
#define USBINPUT_STATUS   1
#define USBINPUT_CAM_RUN  2
#define USBINPUT_CAM_LED  3
#define USBINPUT_CAM_GET  4

#define CAM_SETUPS        3
#define CAM_MAX_JPEG      (48 * 1024)

typedef struct {
    int present, ready;
    unsigned int reports;
    unsigned char data[8];
} UsbGun;

typedef struct {
    int present, ready, running;
    int product;
    int sensor;
    int error;
    unsigned int frames, dropped, seq;
    int setup;
    unsigned int packets, bytes;
    unsigned int heads, ends, not_jpeg;
    int result;
    unsigned char first[16];
} UsbCam;

typedef struct { UsbGun gun[2]; UsbCam cam; int pad[2]; } UsbStatus;
typedef struct { int size; unsigned int seq; int pad[2]; } UsbFrame;
#endif
