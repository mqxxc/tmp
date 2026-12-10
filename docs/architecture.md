# 架构说明

## 1. 总览

```
                 TCP / Serial (0xAA66 + TLV + CRC)
上位机  ─────────────────────────────────────────────┐
                                                      ▼
                                          ┌─────────────────────┐
                                          │ FrameChannel        │  TCP/串口、帧重组
                                          │ (platform)          │
                                          └──────────┬──────────┘
                                                     │ 完整帧
                                          ┌──────────▼──────────┐
                                          │ CommandDispatcher   │  GET/SET/BEHAVIOR/
                                          │ (core)              │  READ/WRITE_REGISTER
                                          └──────┬───────┬──────┘
                                                 │       │
                              ┌──────────────────▼─┐   ┌─▼──────────────────┐
                              │ ParameterService   │   │ BehaviorService    │
                              │ (core)             │   │ (core)             │
                              └───────┬────────┬───┘   └───────┬────────────┘
                                      │        │               │
                         ┌────────────▼──┐  ┌──▼───────────┐  ┌▼──────────────┐
                         │ SensorController│ │ RegisterMap │  │ Sensor/Registers│
                         │ (core)         │  │ (core)      │  │ (same)          │
                         └───────┬────────┘  └──┬───────────┘  └───────────────┘
                                 │              │
                     ┌───────────▼──┐   ┌───────▼───────────┐
                     │ II2cBus      │   │ IRegisterBackend  │
                     │ Linux/Mock   │   │ Mmap/Memory       │
                     └──────────────┘   └───────────────────┘
```

控制面是一条同步流水线：接收字节 → 帧重组 → 解码 → 分发 → 执行 → 编码响应 → 发送。
没有后台工作线程，因此寄存器访问和传感器 I2C 事务天然串行，不会互相打断。

## 2. 分层

### 2.1 可移植核心（`src/core`，无 POSIX 依赖）

| 模块 | 职责 |
|------|------|
| `protocol` | 128 字节帧头、TLV、CRC16 编解码；严格长度/CRC 校验 |
| `FrameDecoder` | 从字节流中找同步码、处理拆包/粘包/噪声、重新同步 |
| `Config` | INI 解析，保留重复键顺序（初始化表需要） |
| `register` | 后端接口、内存后端、命名寄存器表、原始字节访问 |
| `sensor` | 传感器配置模型、I2C 抽象、初始化序列、参数换算 |
| `service` | 参数路由（sensor/FPGA）、范围检查、行为执行 |
| `command` | 命令分发、响应构造、状态码映射 |
| `log` | 线程安全日志、十六进制转储 |

核心层可以在 x86 Linux、Windows/MSVC、MinGW 上编译和单元测试。

### 2.2 Linux/ARM 平台层（`src/platform`）

| 模块 | 职责 |
|------|------|
| `MmapRegisterBackend` | 打开 `/dev/mem`，页对齐 `mmap`，volatile 读写 + 内存屏障，边界/对齐检查 |
| `LinuxI2cBus` | `i2c-dev` + `I2C_RDWR` 组合消息，寄存器地址大端，数据大小端可选 |
| `TcpFrameChannel` | 非阻塞监听/接入、单客户端、收包、发送响应、断线重连 |
| `SerialFrameChannel` | termios 8N1、非阻塞读、超时写 |
| `Application` | 读配置、装配硬件与服务、启动传输、主循环、信号退出 |
| `main` | 命令行参数、SIGINT/SIGTERM、SIGPIPE 忽略 |

## 3. 启动流程

1. `main` 解析 `-c/--config`，安装信号处理；
2. `Application::init` 读取 INI，设置日志级别、CRC/原始寄存器开关；
3. `setupFpga`：创建 `mmap` 或 mock 后端，加载 `[reg.*]` 命名寄存器；
4. `setupSensor`：加载 `[sensor]`、`[sensor.init]`、sensor 参数；打开 I2C 并执行初始化表；
5. `setupServices`：构建参数路由、行为服务、可选原始寄存器访问、命令分发器；
6. `setupTransport`：创建 TCP/串口通道并开始监听；
7. `run`：`poll()` 等待事件，处理帧，直到收到 SIGINT/SIGTERM。

传感器初始化失败时：

- `[sensor] required = true`：启动失败，systemd 会按 `Restart=` 重启；
- `required = false`：记录告警，传感器对象销毁，相关参数返回“执行失败/不支持”。

## 4. 命令处理流程

1. `FrameChannel` 收到字节，送入 `FrameDecoder`；
2. 找到同步码 `66 AA 01 <type>`，读取 `payload_len`，凑齐 `128 + len + 2`；
3. `protocol::decode` 校验版本、类型、长度、CRC/TLV 边界；
4. `CommandDispatcher::dispatch` 按命令码分发；
5. `ParameterService` 查路由：
   - sensor 参数：读/写 I2C 寄存器，`raw ↔ physical` 换算；
   - FPGA 参数：读/写命名寄存器，范围检查 + 写后回读；
6. `BehaviorService` 写数据流/触发寄存器，或调用传感器流/触发寄存器；
7. 响应帧复用请求的 `seq` 和 `cmd`，设置 `msg_type = response`、`status` 和结果 TLV；
8. `protocol::encode` 生成响应（可带 CRC），通道发送。

失败时：

- 参数未知/未配置 → `Unsupported`；
- 长度、格式、范围错误 → `ParameterError`；
- I2C/寄存器/执行失败 → `ExecutionFailed`；
- 帧本身非法（同步、版本、CRC、TLV 越界）→ 丢弃并记录告警，不回复。

## 5. 并发与实时性

- 单线程事件循环，`poll` 超时 200 ms，便于快速响应退出信号；
- 命令串行执行，避免多线程同时读写同一寄存器；
- I2C 轮询初始化步骤每 2 ms 采样一次；
- 一次 TCP 读最多 4 KiB，解码器按需扩容；响应发送带 1 s 超时，避免慢客户端阻塞；
- 如果后续需要高频触发/图像流，建议把数据面放到独立进程或内核驱动，控制面保持轻量。

## 6. 内存映射与 I/O 顺序

`MmapRegisterBackend` 的访问规则：

1. 校验偏移/宽度是否在映射范围内；
2. 校验偏移按宽度对齐（32 位寄存器不能半字访问）；
3. 访问前后执行 `std::atomic_thread_fence(std::memory_order_seq_cst)`，
   在 ARM 上生成 `dmb`，保证寄存器写不会被编译器/CPU 重排到屏障之后；
4. 使用 `volatile` 指针访问，防止编译器合并或删除 MMIO 读写。

注意：

- `/dev/mem` 需要 root 或 `CAP_SYS_RAWIO`；
- 内核 `CONFIG_STRICT_DEVMEM` 可能拒绝访问非保留内存区域；
- 更安全的替代方案是 UIO/VFIO 或专用内核驱动，本项目保留后端接口便于替换。

## 7. 扩展点

| 需求 | 扩展方式 |
|------|----------|
| 新传感器总线（SPI/FPGA I2C 桥） | 实现 `II2cBus`，在 `setupSensor` 中按 `backend` 创建 |
| 新寄存器后端（UIO、`/dev/gpiomem`） | 实现 `IRegisterBackend`，替换 `MmapRegisterBackend` |
| 新传输（UDP、Unix socket、USB） | 实现 `FrameChannel`，复用 `FrameDecoder`/`CommandDispatcher` |
| 新参数 | 在 `[param.*]` 配置；特殊逻辑可扩展 `ParameterService` |
| 新行为 | 在 `BehaviorService::execute` 增加 ID 分支，或在配置中映射寄存器 |
| 图像/点云数据面 | 独立线程/进程 + DMA，控制面只负责启停和参数 |

## 8. 错误处理原则

- 启动期：配置/硬件错误立即失败并打印具体原因，交给 systemd 重启；
- 运行期：单帧错误只丢弃该帧，不退出进程；链路错误（listen 失败、串口异常）退出；
- 所有失败路径都带上下文（参数 ID、寄存器名、I2C 地址、初始化步骤序号）；
- 响应状态码优先使用协议已有的 0–4，避免上位机增加分支。
