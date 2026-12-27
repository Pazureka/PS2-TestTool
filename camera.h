#ifndef CAMERA_H
#define CAMERA_H
extern int cam_w, cam_h, cam_fps, cam_kb, cam_bad;
void camera_init(void);
void camera_show(int on);
void camera_led(int on);
void camera_update(void);
void camera_draw(int x, int y, int w, int h);
#endif
