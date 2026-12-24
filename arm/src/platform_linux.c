/*
 * platform_linux.c
 *
 * 裸机 -> Linux 平台层实现：
 *   1. /dev/mem 映射（MMIO 寄存器 + DDR 数据区）；
 *   2. Xilinx xil_io.h / xil_cache.h 兼容接口；
 *   3. AF_PACKET 原始以太网帧发送（替代 lwIP linkoutput）。
 *
 * 所有 mmap 都使用 open("/dev/mem", O_RDWR | O_SYNC) 得到的 fd，
 * 因此映射是非缓存（设备）属性：CPU 读写直接落到总线/DDR，
 * PL 端 DMA 看到的数据与 CPU 一致，不需要 cache flush/invalidate。
 */
#define _GNU_SOURCE

#include "platform_linux.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* /dev/mem 基础映射                                                    */
/* ------------------------------------------------------------------ */

static int  g_mem_fd = -1;
static long g_page_size = 0;

static int ensure_page_size(void)
{
    if (g_page_size <= 0) {
        long ps = sysconf(_SC_PAGESIZE);
        g_page_size = (ps > 0) ? ps : 4096;
    }
    return 0;
}

int platform_init(void)
{
    if (g_mem_fd >= 0)
        return 0;

    ensure_page_size();

    g_mem_fd = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
    if (g_mem_fd < 0) {
        fprintf(stderr,
                "platform: open /dev/mem failed: %s\n"
                "          run as root (or grant CAP_SYS_RAWIO)\n",
                strerror(errno));
        return -1;
    }
    return 0;
}

void platform_deinit(void)
{
    if (g_mem_fd >= 0) {
        close(g_mem_fd);
        g_mem_fd = -1;
    }
}

/*
 * 映射 [phys, phys+size)，返回指向 phys 本身的指针。
 * 映射以页为单位对齐；失败返回 NULL。
 */
static void *map_phys_raw(uintptr_t phys, size_t size)
{
    uintptr_t offset;
    uintptr_t base;
    size_t    len;
    void     *m;

    if (size == 0)
        return NULL;
    if (platform_init() != 0)
        return NULL;

    ensure_page_size();
    offset = phys & (uintptr_t)(g_page_size - 1);   /* 页内偏移 */
    base   = phys - offset;
    len    = (size_t)offset + size;
    len    = (len + (size_t)g_page_size - 1) & ~((size_t)g_page_size - 1);

    m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED,
             g_mem_fd, (off_t)base);
    if (m == MAP_FAILED) {
        fprintf(stderr,
                "platform: mmap phys=0x%08llx size=0x%zx failed: %s\n"
                "          (check /dev/mem permissions and CONFIG_STRICT_DEVMEM)\n",
                (unsigned long long)phys, size, strerror(errno));
        return NULL;
    }
    return (void *)((u8 *)m + offset);
}

void *phys_map(uintptr_t phys, size_t size)
{
    return map_phys_raw(phys, size);
}

void phys_unmap(void *ptr, size_t size)
{
    uintptr_t offset;
    size_t    len;

    if (ptr == NULL || size == 0)
        return;

    ensure_page_size();
    offset = (uintptr_t)ptr & (uintptr_t)(g_page_size - 1);
    len    = (size_t)offset + size;
    len    = (len + (size_t)g_page_size - 1) & ~((size_t)g_page_size - 1);
    __sync_synchronize();          /* 确保之前的 DMA 共享写入已提交 */
    munmap((u8 *)ptr - offset, len);
}

/* ------------------------------------------------------------------ */
/* Xilinx xil_io.h 兼容接口：物理地址 -> 1MB 窗口缓存                    */
/* ------------------------------------------------------------------ */

#ifndef XIL_WINDOW_SIZE
#define XIL_WINDOW_SIZE (1024u * 1024u)
#endif
#define XIL_MAX_WINDOWS 8

typedef struct {
    uintptr_t base;      /* 窗口物理起始地址（1MB 对齐） */
    size_t    size;      /* 窗口长度 */
    u8       *virt;      /* 对应的用户态地址 */
    unsigned long age;   /* LRU 计数 */
} xil_window_t;

static xil_window_t    g_windows[XIL_MAX_WINDOWS];
static unsigned long   g_window_clock = 0;

static u8 *xil_lookup(uintptr_t addr, size_t size)
{
    int      i;
    int      slot = -1;
    size_t   best_age = 0;
    uintptr_t base;
    void     *virt;

    if (size == 0)
        return NULL;
    if (platform_init() != 0)
        exit(1);

    /* 1. 已缓存的窗口是否覆盖该访问 */
    for (i = 0; i < XIL_MAX_WINDOWS; i++) {
        if (g_windows[i].virt != NULL &&
            addr >= g_windows[i].base &&
            addr + size <= g_windows[i].base + g_windows[i].size) {
            g_windows[i].age = ++g_window_clock;
            return g_windows[i].virt + (addr - g_windows[i].base);
        }
    }

    /* 2. 找一个空槽，否则淘汰最久未使用的窗口 */
    for (i = 0; i < XIL_MAX_WINDOWS; i++) {
        if (g_windows[i].virt == NULL) {
            slot = i;
            break;
        }
        if (slot < 0 || g_windows[i].age < best_age) {
            slot = i;
            best_age = g_windows[i].age;
        }
    }
    if (slot < 0)
        slot = 0;

    if (g_windows[slot].virt != NULL) {
        munmap(g_windows[slot].virt, g_windows[slot].size);
        g_windows[slot].virt = NULL;
    }

    base = addr & ~(uintptr_t)(XIL_WINDOW_SIZE - 1);
    if (addr + size > base + XIL_WINDOW_SIZE) {
        fprintf(stderr,
                "platform: access 0x%08llx+%zu crosses the 1MB window\n",
                (unsigned long long)addr, size);
        exit(1);
    }

    virt = map_phys_raw(base, XIL_WINDOW_SIZE);
    if (virt == NULL) {
        fprintf(stderr,
                "platform: cannot map physical 0x%08llx (size 1MB)\n",
                (unsigned long long)base);
        exit(1);
    }

    g_windows[slot].base = base;
    g_windows[slot].size = XIL_WINDOW_SIZE;
    g_windows[slot].virt = (u8 *)virt;
    g_windows[slot].age  = ++g_window_clock;

    return (u8 *)virt + (addr - base);
}

void Xil_Out32(UINTPTR addr, u32 value)
{
    volatile u32 *p = (volatile u32 *)xil_lookup(addr, sizeof(u32));

    __sync_synchronize();
    *p = value;
    __sync_synchronize();
}

u32 Xil_In32(UINTPTR addr)
{
    volatile u32 *p = (volatile u32 *)xil_lookup(addr, sizeof(u32));
    u32 value;

    __sync_synchronize();
    value = *p;
    __sync_synchronize();
    return value;
}

void Xil_Out16(UINTPTR addr, u16 value)
{
    volatile u16 *p = (volatile u16 *)xil_lookup(addr, sizeof(u16));

    __sync_synchronize();
    *p = value;
    __sync_synchronize();
}

u16 Xil_In16(UINTPTR addr)
{
    volatile u16 *p = (volatile u16 *)xil_lookup(addr, sizeof(u16));
    u16 value;

    __sync_synchronize();
    value = *p;
    __sync_synchronize();
    return value;
}

/*
 * 映射本身是非缓存的（O_SYNC），CPU 与 PL 之间不需要 cache 维护。
 * 保留这些函数是为了让原裸机源码可以不加修改地调用；
 * 这里只做一次内存屏障，保证之前的写入对 PL 可见。
 */
void Xil_DCacheFlushRange(UINTPTR addr, u32 len)
{
    (void)addr;
    (void)len;
    __sync_synchronize();
}

void Xil_DCacheFlush(void)
{
    __sync_synchronize();
}

void Xil_DCacheInvalidate(void)
{
    __sync_synchronize();
}

/* ------------------------------------------------------------------ */
/* 原始以太网帧发送：Linux AF_PACKET                                   */
/* ------------------------------------------------------------------ */

static int  g_eth_fd = -1;
static int  g_eth_ifindex = 0;
static char g_eth_ifname[IFNAMSIZ] = "eth0";

int raw_eth_set_ifname(const char *ifname)
{
    if (ifname == NULL || ifname[0] == '\0' || strlen(ifname) >= IFNAMSIZ)
        return -1;

    if (strcmp(g_eth_ifname, ifname) == 0)
        return 0;

    if (g_eth_fd >= 0) {
        close(g_eth_fd);
        g_eth_fd = -1;
        g_eth_ifindex = 0;
    }
    snprintf(g_eth_ifname, sizeof(g_eth_ifname), "%s", ifname);
    return 0;
}

int raw_eth_init(const char *ifname)
{
    int fd;
    struct ifreq ifr;

    if (ifname != NULL && raw_eth_set_ifname(ifname) != 0) {
        fprintf(stderr, "raw_eth: invalid interface name\n");
        return -1;
    }
    if (g_eth_fd >= 0)
        return 0;

    fd = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
    if (fd < 0) {
        fprintf(stderr,
                "raw_eth: socket(AF_PACKET, SOCK_RAW) failed: %s\n"
                "         (need root or CAP_NET_RAW)\n",
                strerror(errno));
        return -1;
    }

    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", g_eth_ifname);
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0) {
        fprintf(stderr, "raw_eth: interface '%s' not found: %s\n",
                g_eth_ifname, strerror(errno));
        close(fd);
        return -1;
    }

    g_eth_fd = fd;
    g_eth_ifindex = ifr.ifr_ifindex;
    fprintf(stderr, "raw_eth: using interface %s (ifindex %d)\n",
            g_eth_ifname, g_eth_ifindex);
    return 0;
}

int raw_eth_send(const void *frame, size_t len)
{
    struct sockaddr_ll sll;
    ssize_t n;

    if (frame == NULL || len < 14)
        return -1;

    if (g_eth_fd < 0 && raw_eth_init(NULL) != 0)
        return -1;

    memset(&sll, 0, sizeof(sll));
    sll.sll_family   = AF_PACKET;
    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_ifindex  = g_eth_ifindex;
    sll.sll_halen    = 6;
    memcpy(sll.sll_addr, frame, 6);   /* 帧头前 6 字节为目的 MAC */

    do {
        n = sendto(g_eth_fd, frame, len, 0,
                   (struct sockaddr *)&sll, sizeof(sll));
    } while (n < 0 && errno == EINTR);

    if (n < 0) {
        fprintf(stderr, "raw_eth: sendto(%zu bytes) failed: %s\n",
                len, strerror(errno));
        return -1;
    }
    if ((size_t)n != len) {
        fprintf(stderr, "raw_eth: short send %zd/%zu bytes\n", n, len);
        return -1;
    }
    return 0;
}
