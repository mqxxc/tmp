# 移植指南

本文说明如何把示例工程适配到实际 ARM 板卡、传感器和 FPGA。所有硬件相关的
寄存器地址都必须以芯片手册/板卡原理图为准。

## 1. 确认系统环境

在目标板上检查：

```bash
uname -m                    # armv7l 或 aarch64
ls /dev/i2c-*               # I2C 适配器
ls -l /dev/mem              # 内存映射设备
cat /proc/iomem             # 物理地址空间（部分内核需要 root）
zcat /proc/config.gz | grep -E 'DEVMEM|I2C|STRICT'   # 若内核提供 config.gz
```

需要的内核能力：

- `CONFIG_I2C`、`CONFIG_I2C_CHARDEV`：提供 `/dev/i2c-N`；
- `CONFIG_DEVMEM`：提供 `/dev/mem`；
- 若 `CONFIG_STRICT_DEVMEM=y`，只能访问内核认为“保留”的区域；必要时调整内核
  参数 `iomem=relaxed`（有安全风险，生产环境优先使用 UIO/专用驱动）；
- 访问 `/dev/mem` 通常需要 root，或 `CAP_SYS_RAWIO` 能力。

如果传感器需要复位/电源 GPIO，或 FPGA 需要先加载 bitstream，这些板级动作当前不在
应用内实现。可以在启动脚本/设备树中完成，或在 `Application::setupSensor` 之前扩展
平台层（sysfs GPIO、libgpiod、FPGA manager 等）。

## 2. 适配传感器

### 2.1 找到总线与地址

```bash
i2cdetect -y 1              # 查看 0x36 等地址是否响应
```

确认：

- 传感器挂在哪个 `/dev/i2c-N`；
- 7 位地址；
- 寄存器地址是 1 字节还是 2 字节；
- 数据是 8/16/24 位，大小端如何；
- 上电、复位、时钟、MIPI 等初始化时序。

### 2.2 验证单寄存器读写

先不启动应用，用命令行确认总线通：

```bash
i2cget -y 1 0x36 0x300A w   # 16 位寄存器地址，16 位数据
i2cset -y 1 0x36 0x0100 0x01
```

不同传感器的寄存器地址宽度/字节序不同，`i2cget/i2cset` 的参数需按手册调整。

### 2.3 填写初始化表

把厂商提供的初始化序列转换成 `[sensor.init]`：

```ini
[sensor.init]
w = 0x0100 0x01
delay = 10
w = 0x0100 0x00
poll = 0x300A 0xFF 0x00 500
```

建议：

- 先保留最小序列（软复位、时钟、PLL、输出格式），确认能读到正确的芯片 ID；
- 用 `poll` 等待 PLL/锁相/启动完成，超时不要设得太短；
- 初始化表按顺序执行，重复键不会被合并；
- 若传感器需要 16 位数据大端，设置 `data_endian = big`。

### 2.4 参数映射

把协议参数映射到实际寄存器：

```ini
[param.0x0002]          # 曝光
target = sensor
reg = 0x3500
width = 2               # 字节
mul = 1
div = 1
min = 16
max = 65535
```

如果曝光寄存器单位是“行”，而协议希望微秒，可通过 `mul/div` 换算：

```
raw = us * mul / div
us  = raw * div / mul
```

注意整数运算会截断，必要时在上位机侧做补偿。写操作后会回读并返回实际生效值。

## 3. 适配 FPGA / 内存映射寄存器

### 3.1 确认地址空间

从 SoC/FPGA 手册或设备树确认：

- FPGA AXI 映射的物理基地址（例如 `0x40000000`）；
- 地址窗口长度（例如 `0x10000`）；
- 每个寄存器的偏移、位宽、读写属性、复位值。

在板上验证：

```bash
devmem2 0x40000000 w        # 或 busybox devmem 0x40000000
```

如果 `devmem2` 能读而应用不能，通常是权限或 `CONFIG_STRICT_DEVMEM` 的问题。

### 3.2 配置寄存器表

```ini
[fpga]
backend = mmap
device = /dev/mem
base = 0x40000000
size = 0x10000

[reg.STREAM_EN]
offset = 0x0000
width = 32              # 也接受 4（字节）
access = rw
```

注意：

- `offset` 是相对 `base` 的偏移，不是绝对物理地址；
- `width` 按实际访问宽度填写；偏移必须按字节宽度对齐；
- 32 位寄存器不要用 8 位方式访问（部分总线会报对齐错误）；
- 只读寄存器写操作会返回 `ExecutionFailed`。

### 3.3 参数/行为映射

```ini
[param.0x0003]
target = fpga
register = FRAME_RATE
mul = 100
div = 1
min = 1
max = 1000

[behavior]
stream_register = STREAM_EN
trigger_register = SOFT_TRIGGER
```

若数据流/触发由传感器寄存器控制，删除 `[behavior]` 中的对应键，并配置
`[sensor] stream_reg` / `trigger_reg`。

## 4. 选择控制链路

### TCP（默认）

```ini
[transport]
type = tcp
bind = 0.0.0.0
port = 8888
```

- 单客户端；断开后允许重连；
- 建议用防火墙/受控网络限制来源；
- 若设备有多个网口，`bind` 指定具体地址可避免监听错误网口。

### 串口

```ini
[transport]
type = serial
device = /dev/ttyS3
baud = 115200
```

- 8N1、无流控；
- 确认设备树中 UART 引脚复用正确，`/dev/ttyS3` 存在且没有被 console 占用；
- 长距离/强干扰环境建议加隔离和校验（协议本身有 CRC，但重传需要上位机实现）。

## 5. 交叉编译与部署

```bash
cmake -S . -B build-aarch64 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DGZAPP_BUILD_TESTS=OFF
cmake --build build-aarch64 -j
file build-aarch64/gzcam-app        # 确认 ARM aarch64
```

32 位 ARM 使用 `cmake/arm-linux-gnueabihf.cmake`。如果工具链前缀不同，传入
`-DCROSS_COMPILE=...`。

部署：

```bash
install -m 0755 build-aarch64/gzcam-app /usr/bin/gzcam-app
install -d /etc/gzcam
install -m 0644 config/app.ini /etc/gzcam/app.ini
install -m 0644 scripts/gzcam-app.service /lib/systemd/system/
systemctl daemon-reload
systemctl enable --now gzcam-app
journalctl -u gzcam-app -f
```

## 6. 上板验证顺序

建议按以下顺序逐步排除问题：

1. **只看日志**：`log_level = debug`，确认配置解析、寄存器表、传感器初始化步骤数；
2. **传感器**：把 `[sensor] backend = mock` 先跑通进程，再换 `i2c`；
3. **寄存器**：`fpga backend = mock` 验证协议，再换 `mmap`；
4. **读取**：`tools/gzcam_client.py get 0x0002`，确认返回物理值合理；
5. **写入**：`set` 一个安全参数（如帧率），观察寄存器回读和硬件行为；
6. **行为**：`behavior 0x0001 1` 开流，确认 FPGA/传感器实际响应；
7. **异常**：拔掉链路、制造 I2C 错误，确认进程不崩溃、日志可定位。

调试命令：

```bash
python3 tools/gzcam_client.py --host 127.0.0.1 get 0x0002
python3 tools/gzcam_client.py --host 127.0.0.1 set 0x0003 30
python3 tools/gzcam_client.py --host 127.0.0.1 behavior 0x0002 0
python3 tools/gzcam_client.py --host 127.0.0.1 rawread 0x0020 4
```

原始寄存器命令需要 `[app] allow_raw_registers = true`，验证完请关闭。

## 7. 常见问题

| 现象 | 排查方向 |
|------|----------|
| 启动报 `open /dev/mem: Permission denied` | 用 root 或授予 `CAP_SYS_RAWIO` |
| 启动报 `mmap /dev/mem: Operation not permitted` | `CONFIG_STRICT_DEVMEM` 或地址未保留 |
| `i2c open ... Permission denied` | 用户不在 `i2c` 组，或设备节点权限不足 |
| `I2C_RDWR: Remote I/O error` | 地址错误、传感器未上电、总线无上拉 |
| 读到全 0/全 FF | 寄存器地址宽度或字节序不对；先读芯片 ID |
| 写参数成功但硬件无变化 | 检查写后回读值、寄存器是否只读、是否需要更新/触发位 |
| 收不到响应 | 检查端口、防火墙、CRC、上位机是否按 `payload_len` 收包 |
| 帧被丢弃并出现 `dropping malformed frame` | 看日志中的十六进制转储，确认同步码/长度/CRC |

## 8. 性能与实时性

- 控制命令为同步 I2C/MMIO 操作，典型延迟在几十微秒到几毫秒；
- 高频软触发（>1 kHz）建议由 FPGA 产生，应用只配置频率和开关；
- 图像/点云数据不要走本控制链路，使用独立 DMA/网络通道；
- 若需要多客户端并发控制，建议增加会话/权限层，而不是简单放开多线程。

## 9. 安全建议

- 生产配置关闭 `allow_raw_registers`；
- 控制端口不要暴露到公网；必要时用 VPN/防火墙/串口隔离；
- 以最小权限运行：创建 `gzcam` 用户，加入 `i2c` 组，仅授予 `CAP_SYS_RAWIO`；
- 保留 systemd 的 `Restart=on-failure` 和日志，便于现场恢复；
- 对关键寄存器写入做范围限制（`min/max`），不要直接透传任意值。
