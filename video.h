#ifndef VIDEO_H
#define VIDEO_H
extern int video_running;
void video_input(unsigned fresh, unsigned repeat);
void video_list(void);
void video_draw(void);
#endif
