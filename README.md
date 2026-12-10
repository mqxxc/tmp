# gzcam-app

面向 Linux ARM 板卡的传感器控制应用层：启动时配置并初始化图像传感器，运行时通过
`/dev/mem` 内存映射读写 FPGA/外设寄存器，接收上位机控制指令执行动作并返回结果。

通信协议沿用仓库中 `ProtocolApp` / `usbSDK` 已定义的 **0xAA66 帧 + TLV** 格式，
因此可以直接与现有上位机 SDK 对接；未实现 CRC 的旧上位机也能兼容（详见
[docs/protocol.md](docs/protocol.md)）。

## 功能

- **传感器配置与初始化**
  - I2C（`/dev/i2c-N`）寄存器读写，支持 1/2 字节寄存器地址、1/2/4 字节数据、大小端可选；
  - 按顺序执行初始化表：写寄存器、延时、轮询寄存器直到期望值/超时；
  - 参数读写支持物理量换算（`raw = physical * mul / div`）、范围检查和写后回读；
  - 可选在启动时把参数默认值写入硬件。
- **内存映射寄存器访问**
  - 基于 `/dev/mem` 的 `mmap`，页对齐、边界检查、对齐检查、读写屏障；
  - 配置驱动的命名寄存器表（`[reg.NAME]`），支持 8/16/32 位、只读/读写；
  - 可选调试命令直接按偏移读写寄存器（默认关闭）。
- **控制指令**
  - TCP 服务端（默认 `0.0.0.0:8888`）或串口（8N1）；
  - 帧重组：容忍粘包、拆包、链路噪声，自动重新同步；
  - 命令：GET 参数、SET 参数、BEHAVIOR 行为、可选 READ/WRITE REGISTER；
  - 响应携带原序列号、命令码、状态码和结果 TLV。
- **工程化**
  - 控制面单线程事件循环，无第三方运行时依赖；
  - 可移植核心层 + Linux 平台层，核心层可在开发机（含 Windows）单元测试；
  - CMake 交叉编译（aarch64 / armhf）、systemd 服务、上位机测试脚本。

## 目录结构

```
include/gzapp/        可移植核心接口（协议、配置、寄存器、传感器、命令）
src/core/             核心实现，无 POSIX 依赖
src/platform/         Linux 平台层：mmap、i2c-dev、TCP/串口、应用装配
config/app.ini        示例配置（默认 mock 后端，可直接在开发机运行）
tests/                主机单元测试
cmake/                aarch64 / armhf 交叉编译工具链文件
scripts/              构建、运行、systemd 单元
tools/gzcam_client.py 上位机协议测试客户端
docs/                 协议、配置、架构、移植文档
```

## 快速开始（开发机，无需硬件）

默认配置使用 `mock` 后端：FPGA 寄存器是内存数组，I2C 传感器是内存寄存器表，
因此可以在 x86 Linux 开发机上完整联调协议。

```bash
cmake -S . -B build -DGZAPP_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure

# 终端 1：启动应用（监听 8888）
./build/gzcam-app -c config/app.ini

# 终端 2：读取曝光参数、写帧率、开数据流
python3 tools/gzcam_client.py --host 127.0.0.1 get 0x0002
python3 tools/gzcam_client.py --host 127.0.0.1 set 0x0003 30
python3 tools/gzcam_client.py --host 127.0.0.1 behavior 0x0001 1
```

> 控制面有 47 个主机单元测试覆盖协议编解码、帧重组、配置解析、寄存器访问、
> 传感器换算和命令分发；Windows 下可用 MSVC 构建并运行同一套测试。

## 交叉编译（ARM Linux）

以 Ubuntu 为例：

```bash
sudo apt install g++-aarch64-linux-gnu cmake

cmake -S . -B build-aarch64 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DGZAPP_BUILD_TESTS=OFF
cmake --build build-aarch64 -j

# 或者使用脚本
./scripts/build.sh build-aarch64 cmake/aarch64-linux-gnu.cmake
```

32 位 ARM 使用 `cmake/arm-linux-gnueabihf.cmake`。工具链前缀可通过
`-DCROSS_COMPILE=/path/to/arm-none-linux-gnueabihf-` 覆盖。

产物：`build-aarch64/gzcam-app`。

## 部署

```bash
scp build-aarch64/gzcam-app root@<board>:/usr/bin/
scp config/app.ini root@<board>:/etc/gzcam/app.ini
scp scripts/gzcam-app.service root@<board>:/lib/systemd/system/
ssh root@<board> systemctl daemon-reload
ssh root@<board> systemctl enable --now gzcam-app
ssh root@<board> journalctl -u gzcam-app -f
```

也可以使用安装规则（`--prefix /usr` 时二进制到 `/usr/bin`，配置到 `/etc/gzcam`）：

```bash
cmake --install build-aarch64 --prefix /usr
```

`/dev/mem` 通常需要 root；若使用非 root 用户，需要 `CAP_SYS_RAWIO` 且内核
`CONFIG_STRICT_DEVMEM` 不能拦截目标地址。详见 [docs/porting.md](docs/porting.md)。

## 硬件适配（重要）

示例配置中的寄存器地址全部是占位值，**必须按实际硬件修改**：

1. **传感器 I2C**
   - `[sensor]`：`backend = i2c`、`device = /dev/i2c-N`、7 位地址、寄存器/数据宽度、字节序；
   - `[sensor.init]`：按数据手册填写上电初始化序列；
   - `[param.*]`：把协议参数 ID 映射到传感器寄存器，配置 `mul/div` 和范围。

2. **FPGA / 内存映射寄存器**
   - `[fpga]`：`backend = mmap`、`device = /dev/mem`、`base`、`size`；
   - `[reg.NAME]`：按 FPGA 寄存器手册填写 `offset/width/access`；
   - `[param.*] target = fpga`：把参数映射到命名寄存器；
   - `[behavior]`：指定数据流/软触发使用哪个寄存器。

3. **通信**
   - `[transport]`：`tcp` 或 `serial`；
   - 生产环境建议把 `allow_raw_registers` 设为 `false`。

配置字段说明见 [docs/configuration.md](docs/configuration.md)，移植步骤见
[docs/porting.md](docs/porting.md)。

## 协议摘要

```
偏移   长度   字段
0      2      同步码 0xAA66（线上字节：66 AA）
2      1      版本 0x01
3      1      报文类型：1 请求 / 2 响应
4      4      命令码
8      4      TLV 负载长度
12     2      序列号
14     1      状态码（响应）
15     1      标志位
16     112    保留（0）
128    N      TLV：tag(u32 LE) + length(u16 LE) + value
128+N  2      CRC16/CCITT-FALSE；0 表示未填写
```

命令：`0x0001 SET`、`0x0002 GET`、`0x0003 BEHAVIOR`、`0x0004/0x0005` 调试寄存器读写。
状态：`0` 成功、`1` 通用错误、`2` 不支持、`3` 参数错误、`4` 执行失败。

完整字段、示例和兼容性说明见 [docs/protocol.md](docs/protocol.md)。

## 设计说明

- **单线程控制面**：`poll()` 同时等待监听套接字/串口和客户端；命令顺序执行，避免
  寄存器读写竞争，时序可预测。
- **核心/平台分层**：协议、配置、寄存器模型、传感器模型和命令分发不依赖 Linux，
  便于在开发机测试；`/dev/mem`、I2C、socket 等只在平台层。
- **配置驱动**：传感器初始化表、寄存器表、参数映射、行为映射都在 INI 中，适配新硬件
  通常不需要改 C++ 代码。
- **安全边界**：原始寄存器命令默认关闭；TCP 无鉴权，应部署在受控网络或通过
  systemd/防火墙限制来源。
- **不包含图像数据面**：本应用只做控制面。图像/点云数据流由 FPGA/DMA 或独立采集
  进程处理；如需在本进程内推流，可在平台层增加数据通道。

## 测试

```bash
ctest --test-dir build --output-on-failure
# 或
./build/gzapp_tests
```

覆盖内容：CRC 已知向量、帧编解码/畸形帧、拆包粘包/噪声重同步、INI 解析、寄存器
边界/对齐/只读、传感器初始化与换算、命令成功/失败路径、原始寄存器读写。

## 文档

- [协议规范](docs/protocol.md)
- [配置参考](docs/configuration.md)
- [架构说明](docs/architecture.md)
- [移植指南](docs/porting.md)
