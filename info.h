#ifndef INFO_H
#define INFO_H
#include "iop-sys/sysinfo.h"
extern SysInfo sys;
extern int sys_ok, slim_console;
void info_init(void);
void info_collect(void);
void progress(const char *title, const char *what);
void info_update(void);
void info_draw(int page);
#define INFO_PAGES 4
extern const char *info_title[INFO_PAGES];
#endif
