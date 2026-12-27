#ifndef SYSINFO_H
#define SYSINFO_H
#define SYSINFO_RPC_ID  0x50545359
#define SYSINFO_READ    1
typedef struct {
    unsigned int iop_id;
    unsigned int iop_mem;
    unsigned int dev9;
} SysInfo;
#endif
