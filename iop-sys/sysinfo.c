#include "irx_imports.h"
#include "sysinfo.h"
IRX_ID("sysinfo", 1, 0);

#define REG16(a)  (*(volatile u16 *)(a))

static SysInfo out __attribute__((aligned(16)));
static u8 in[64] __attribute__((aligned(16)));

static void *rpc(int cmd, void *data, int size)
{
    asm volatile("mfc0 %0, $15" : "=r"(out.iop_id));
    out.iop_mem = QueryMemSize();
    out.dev9 = REG16(0xBF80146E);
    return &out;
}

static void rpc_thread(void *arg)
{
    static SifRpcDataQueue_t queue;
    static SifRpcServerData_t server;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, SYSINFO_RPC_ID, rpc, in, NULL, NULL, &queue);
    sceSifRpcLoop(&queue);
}

int _start(int argc, char *argv[])
{
    iop_thread_t t;
    int id;
    t.attr = TH_C; t.option = 0; t.thread = rpc_thread; t.stacksize = 0x800; t.priority = 43;
    id = CreateThread(&t);
    if (id < 0 || StartThread(id, NULL) < 0) return MODULE_NO_RESIDENT_END;
    return MODULE_RESIDENT_END;
}
