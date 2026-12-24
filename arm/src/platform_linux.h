/*
 * platform_linux.h
 *
 * Linux 用户态平台层，用于替代原来裸机程序里的 Xilinx BSP：
 *   - xil_io.h      -> Xil_Out32 / Xil_In32 / Xil_Out16（基于 /dev/mem 映射）
 *   - xil_cache.h   -> Xil_DCacheFlush*（本平台映射为 O_SYNC 非缓存，天然一致）
 *   - sleep.h       -> 直接使用 POSIX sleep()/usleep()
 *   - lwIP 的 raw MAC 发送 -> Linux AF_PACKET raw socket
 *
 * 适用目标：Zynq-7000 上的 Linux（32 位 armhf，Cortex-A9），
 * 需要 root 权限（或 CAP_SYS_RAWIO + CAP_NET_RAW）。
 */
#ifndef PLATFORM_LINUX_H
#define PLATFORM_LINUX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 原裸机工程 xil_types.h 中的类型别名 */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t  s32;
typedef uintptr_t UINTPTR;

/* 打开 /dev/mem。可重复调用；失败返回 -1 并打印原因。 */
int  platform_init(void);
void platform_deinit(void);

/*
 * 显式映射一段物理地址（用于 DDR 大块数据，如帧缓存、FAC 系数表）。
 * 返回可直接读写的指针；失败返回 NULL。
 * 映射使用 O_SYNC（非缓存/设备属性），PL 与 CPU 看到的数据天然一致，
 * 因此不再需要 Xil_DCacheFlush* 来刷新 cache。
 * 访问完成后必须调用 phys_unmap(ptr, size) 释放。
 */
void *phys_map(uintptr_t phys, size_t size);
void  phys_unmap(void *ptr, size_t size);

/*
 * 与 Xilinx xil_io.h 同名同语义的接口，参数仍然是**物理地址**，
 * 由本层按 1MB 窗口自动映射 /dev/mem 后访问。
 */
void Xil_Out32(UINTPTR addr, u32 value);
u32  Xil_In32(UINTPTR addr);
void Xil_Out16(UINTPTR addr, u16 value);
u16  Xil_In16(UINTPTR addr);

/* 原 xil_cache.h 接口。映射为非缓存，所以这里为空操作，保留仅为兼容源码。 */
void Xil_DCacheFlushRange(UINTPTR addr, u32 len);
void Xil_DCacheFlush(void);
void Xil_DCacheInvalidate(void);

/*
 * 原始以太网帧发送，替代裸机里 lwIP 的 netif->linkoutput。
 * 使用 AF_PACKET/SOCK_RAW，帧内容需包含完整以太网头（目的 MAC + 源 MAC + EtherType）。
 * 默认网卡名 eth0，可用 raw_eth_set_ifname() 或 raw_eth_init() 修改。
 * raw_eth_send() 在尚未初始化时会自动初始化。
 */
int raw_eth_set_ifname(const char *ifname);
int raw_eth_init(const char *ifname);
int raw_eth_send(const void *frame, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_LINUX_H */
