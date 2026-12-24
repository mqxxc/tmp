# gzcam_arm —— 裸机 main.c 的 Linux/ARM 版本

把 `D:\main.c`（Zynq 裸机 + lwIP + Xilinx BSP）翻译成运行在 Linux 用户态的 ARM 程序，
业务逻辑（寄存器表、传感器上电/配置/开流/训练、帧率/曝光/窗口设置、数据上传流程）保持不变。

目标工具链：

```
gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabihf
（Linux x86_64 主机上的 32 位 ARM hard-float 交叉编译器）
```

## 1. 文件组成

| 文件 | 说明 |
|------|------|
| `src/main.c` | 由 `D:\main.c` 翻译来的业务代码 |
| `src/platform_linux.h/.c` | Linux 平台层：`/dev/mem` 映射、`Xil_*` 兼容接口、AF_PACKET 原始以太网发送 |
| `Makefile` | 交叉编译规则 |
| `build.sh` | 构建脚本封装（自动传 `CROSS_COMPILE`） |
| `include/` | 放置原工程的非 BSP 头文件，例如 `fac_coeff_q8_16.h` |

## 2. 原裸机接口 → Linux 对应关系

| 裸机（Xilinx BSP / lwIP） | Linux 版本 | 说明 |
|---------------------------|------------|------|
| `Xil_Out32(addr,val)` / `Xil_In32(addr)` / `Xil_Out16(addr,val)` | 同名函数，见 `platform_linux.c` | 传入的仍是物理地址；内部按 1MB 窗口自动 `mmap("/dev/mem")`，`volatile` 访问 + 内存屏障 |
| 直接解引用物理地址 `(u8*)addr`、`(u32*)addr`、`memcpy((void*)0x0F000000,...)` | `phys_map(addr,len)` / `phys_unmap()` | 映射 DDR 物理区；必须成对调用 |
| `Xil_DCacheFlush` / `Xil_DCacheInvalidate` / `Xil_DCacheFlushRange` | 空操作 | 映射使用 `O_SYNC`，非缓存/写合并属性，CPU 与 PL 天然一致 |
| `sleep()` / `usleep()` | POSIX `sleep()` / `usleep()` | 语义一致 |
| `xil_printf(...)` | `printf(...)` | `main()` 中把 stdout 设为无缓冲 |
| `init_platform()` | `platform_init()` | 打开 `/dev/mem`，失败直接退出 |
| lwIP `lwip_init()` + `xemac_add()` + `netif` | `network_init_system(ifname)` / 延迟初始化 `raw_eth_send()` | AF_PACKET raw socket |
| `pbuf_alloc` + `pbuf_free` + `netif->linkoutput` | `malloc`/`free` + `raw_eth_send()` | 帧字节流与原来完全一致（目的/源 MAC、EtherType 0x8888、`frame_hdr` + 1024B 数据） |
| `while(1)` | `while(!g_stop)` | 增加 SIGINT/SIGTERM 优雅退出 |
| `ws2812b.h` | 删除 include | 原文件里只在注释掉的测试代码中使用 |
| `fac_coeff_q8_16.h` | 可选包含 | 见下文第 4 节 |

## 3. 编译

该工具链是 **Linux x86_64 主机**上的可执行文件，请在 Linux 或 WSL 中编译：

```bash
cd arm_app
CROSS_COMPILE=/opt/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf- \
    make
# 或者：
CROSS_COMPILE=/opt/gcc-linaro-7.5.0-2019.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf- \
    ./build.sh
```

产物：`build/gzcam_arm`（默认 `-static` 静态链接，可直接拷贝到板子）。
也可以用 `make STATIC=0` 生成动态链接版本；`make clean` 清理。

默认目标参数为 Zynq-7000 的 Cortex-A9（`-mcpu=cortex-a9 -mfloat-abi=hard`）。
若是其他 ARM 板卡，覆盖 `ARCH_FLAGS`：

```bash
make ARCH_FLAGS="-march=armv7-a -mfloat-abi=hard -mfpu=vfpv3-d16"
```

## 4. 必须补上的文件：`fac_coeff_q8_16.h`

原 `main.c` 用 `#include "fac_coeff_q8_16.h"` 引入畸变校正系数表，
但该文件不在仓库里。请把原 Xilinx 工程里的 `fac_coeff_q8_16.h` 拷到
`arm_app/include/`（或 `arm_app/src/`）。

- 文件存在时：`fac_load_to_ddr()` 会把系数表写入 DDR `0x0F000000`；
- 文件不存在时：程序仍能编译运行，但会打印
  `fac_load_to_ddr: fac_coeff_q8_16.h NOT found, coefficients were NOT loaded!`，
  PL 端畸变校正将没有有效系数。

## 5. 运行

```bash
sudo ./build/gzcam_arm                # 默认使用 eth0 做 raw MAC 上传
sudo ./build/gzcam_arm -i eth1        # 指定网卡
./build/gzcam_arm -h                  # 帮助
```

运行所需权限与内核条件：

- 读写 `/dev/mem`：root，或 `CAP_SYS_RAWIO`（访问 PL/FPGA 寄存器与 DDR）；
- 原始以太网发送：root，或 `CAP_NET_RAW`；
- 内核配置 `CONFIG_DEVMEM=y`；
- 若内核启用了 `CONFIG_STRICT_DEVMEM=y`，映射普通 System RAM 会被拒绝：
  需要把被 PL 使用的 DDR 区域在设备树 `reserved-memory` 中保留，或内核参数加
  `iomem=relaxed`（有安全风险，仅调试用）。

### 重要：DDR 地址必须从 Linux 内核手里“抠出来”

裸机程序直接使用固定 DDR 区间：

| 物理地址 | 用途 |
|----------|------|
| `0x0F000000` | 畸变校正系数表（约 228KB） |
| `0x10000000` 起 | `test_img()` / 帧缓存（`send_frame_data`、`send_frame_data2` 用） |
| `0x30000000` 起 | 上传缓冲区（`DDR_BASE_ADDR`） |
| `0x43C00000` / `0x43D00000` | PL 寄存器（RB1 / USB） |

Linux 启动后这些低端 DDR 地址很可能已被内核/页缓存占用，用户态直接往那里写会破坏系统。
上板前必须在设备树里把对应区间声明为 `reserved-memory`（`no-map`），
或者修改为使用 `udmabuf` / 专用内核驱动分配的物理连续缓冲区。
寄存器区（`0x43C00000` 等）属于 I/O 资源，通常不受此影响。

## 6. 行为差异与注意事项

1. **网络初始化位置**：原裸机 `lwip_init_system()` 在 `main()` 中是注释掉的，
   翻译后同样保留为注释（`network_init_system(ifname)`）；真正发送时
   `raw_eth_send()` 会自动初始化 socket。当前 `main()` 的发送/上传调用仍和原程序一样
   处于注释状态，只保留帧计数打印循环。
2. **缓存一致性**：映射为非缓存/写合并属性，因此不需要、也不再执行 cache flush。
   代价是大块上传比缓存拷贝慢；如果以后要做高速上传，可以改为缓存映射 + 显式
   `dcache flush` 系统调用，但要自己保证 PL/CPU 顺序。
3. **`read_usb_test()` 越界修复**：原代码用 `rcnt` 直接索引 `usb_read_dat[256]`，
   若 `USB_RCNT > 256` 会写坏栈。翻译版把 `rcnt` 限制到 256，并打印提示。
4. **`send_fixed_1024()` 每帧映射/解除映射 1KB**：功能正确，但每帧一次 `mmap/munmap`
   开销偏大；若上传成为热点，可改为一次性映射整个区间。
5. **以太网帧**：发送走 AF_PACKET，内核不会再改帧头；源 MAC 仍是 `BOARD_MAC`
   (`00:0a:35:00:01:02`)，目的 MAC 为广播、EtherType `0x8888`，上位机接收方式不变。
   需要网卡已 up；接收方向没有实现（原程序同样没有主动接收）。
6. **PL 逻辑必须先加载**：Linux 下不再有 `init_platform()` 去初始化 PS 外设/时钟，
   FPGA bitstream 需由启动流程（U-Boot/FPGA manager/驱动）提前加载好。
7. **`ws2812b.h`**：原文件只在注释块里用到这个头，翻译版已移除 include；
   若要在 Linux 上实现 WS2812B，需要改成 sysfs/libgpiod 或 PL 寄存器方式。

## 7. 上板验证顺序

1. 先确认 `/dev/mem` 可读、PL 寄存器可访问（可用 `devmem 0x43C00008 32` 对照）；
2. 确认设备树已保留所需 DDR 区域；
3. 运行程序，观察日志：`GMAX2518 power on` → 配置 → `training done` → `frame tirg :1`
   循环；
4. 检查 PL 帧计数寄存器 `0x43C00020` 是否递增，传感器是否正常出流；
5. 需要跑上传时，再取消 `main()` 中 `network_init_system(ifname)`、
   `send_frame_data()/send_frame_data2()` 相关注释，并用 `-i` 指定实际网卡。
