/* Game-free MCSERV regression test. Run with bash recomp/tools/mc_test.sh. */
#undef NDEBUG
#include <assert.h>
#include "cpu.h"

/* Use a small EE buffer in place of the fixed guest mapping. */
static u8 ram[0x8000];
#undef MEMBASE
#define MEMBASE ((uintptr_t)ram)
#include "iop_mc.c"

void rt_log(const char *fmt, ...) { (void)fmt; }
void rt_fatal(Ctx *c, const char *fmt, ...) { (void)c; fprintf(stderr, "%s\n", fmt); abort(); }

static u8 args[0x414], reply[16];
static int rpc(u32 fn) {
    RpcCall rc = { .fno = fn, .send = args, .send_size = sizeof args, .recv = reply, .recv_size = sizeof reply };
    mc_call(&rc);
    memset(args, 0, sizeof args);
    return (s32)rd32(reply);
}
static int path_rpc(u32 fn, const char *path, u32 flags) {
    wr32(args + 8, flags);
    wr32(args + 12, 1);
    wr32(args + 16, 0x2000);
    strcpy((char *)args + 20, path);
    return rpc(fn);
}
static int rename_slot(const char *path, const char *leaf) {
    strcpy((char *)ram + 0x2020, leaf);
    return path_rpc(0x0e, path, 0x10);
}
static int transfer(u32 fn, int fd) {
    wr32(args, fd);
    wr32(args + 12, 12288);
    wr32(args + 24, 0x3000);
    int n = rpc(fn);
    wr32(args, fd);
    assert(rpc(3) == 0);
    return n;
}
static void check_info(u32 port, int result) {
    memset(ram + 0x1000, 0xcc, 0x98);
    wr32(args + 4, port);
    wr32(args + 28, 0x1000);
    assert(rpc(1) == result);
    assert(rd32(ram + 0x1000) == (port ? 0 : 2));
    assert(rd32(ram + 0x1004) == (port ? 0 : 8000));
    assert(rd32(ram + 0x1090) == (port ? 0 : 1));
    assert(rd32(ram + 0x1008) == 0xcccccccc && rd32(ram + 0x1094) == 0xcccccccc);
}
int main(int argc, char **argv) {
    assert(argc == 3 && getenv("ROR_MC_DIR"));
    char blank[64], temp[64], final[64];
    snprintf(blank, sizeof blank, "/%s/dt00________", argv[1]);
    snprintf(temp, sizeof temp, "/%s/dt0010000041", argv[1]);
    snprintf(final, sizeof final, "/%s/dt0000000041", argv[1]);
    assert(rpc(0xfe) == 0);
    check_info(1, -10);
    check_info(0, -1);
    check_info(0, 0);
    wr32(args + 28, RAM_SIZE - 0x90);
    assert(rpc(1) < 0);
    if (!strcmp(argv[2], "write")) {
        assert(rpc(0x10) == 0);
        check_info(0, 0);
        assert(path_rpc(2, argv[1], 0x40) == 0);
        int fd = path_rpc(2, blank, 0x203);
        assert(fd >= 0 && transfer(6, fd) == 12288);
        assert(rename_slot(blank, "../outside") < 0);
        assert(rename_slot(blank, "..\\outside") < 0);
        assert(rename_slot(blank, "") < 0);
        memset(ram + 0x2020, 'x', 32);
        assert(path_rpc(0x0e, blank, 0x10) < 0);
        assert(path_rpc(0x0e, blank, 0) == 0);
        wr32(args + 8, 0x10);
        wr32(args + 16, RAM_SIZE - 32);
        strcpy((char *)args + 20, blank);
        assert(rpc(0x0e) < 0);
        assert(rename_slot(blank, "dt0010000041") == 0);
        assert(path_rpc(2, blank, 1) == -4);
        fd = path_rpc(2, temp, 3);  /* update the renamed slot without creating it */
        memset(ram + 0x3000, 0x6a, 12288);
        assert(fd >= 0 && transfer(6, fd) == 12288);
        assert(rename_slot(temp, "dt0000000041") == 0);
        assert(rename_slot(temp, "missing") == -4);
    } else {
        assert(path_rpc(0x0d, final, 0) == 1);
        assert(!strcmp((char *)ram + 0x2020, "dt0000000041"));
        assert(path_rpc(2, temp, 1) == -4 && path_rpc(2, blank, 1) == -4);
        int fd = path_rpc(2, temp, 0x203);
        assert(fd >= 0 && transfer(6, fd) == 12288);
        assert(rename_slot(temp, "dt0000000041") < 0); /* preserve an occupied slot */
        assert(path_rpc(0x0d, temp, 0) == 1);
        fd = path_rpc(2, final, 1);
        assert(fd >= 0 && transfer(5, fd) == 12288);
        for (int i = 0; i < 12288; i++) assert(ram[0x3000 + i] == 0x6a);
    }
    return 0;
}
