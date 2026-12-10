# 配置参考

配置文件为 INI 文本，默认路径 `config/app.ini`，可通过 `-c/--config` 指定。

## 1. 语法

```ini
# 整行注释（# 或 ;）
[section]
key = value          # 行尾注释需要前面有空白
quoted = "a # b"     # 引号内的 # 不会截断
```

- 节名、键名区分大小写，值中的枚举（`tcp`、`mmap`、`big` 等）不区分大小写；
- 整数支持十进制和 `0x` 十六进制；
- 布尔值：`true/false`、`yes/no`、`on/off`、`1/0`；
- 允许重复键：`get()` 取最后一个，`[sensor.init]` 按文件顺序执行全部条目；
- 配置错误会打印具体节、键和行号，应用启动失败。

## 2. `[app]`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `log_level` | `info` | `debug` / `info` / `warn` / `error` |
| `crc` | `true` | 响应帧是否填写 CRC16 |
| `allow_raw_registers` | `false` | 是否允许 `0x0004/0x0005` 直接读写映射寄存器 |

生产环境建议关闭 `allow_raw_registers`，避免上位机越界访问外设。

## 3. `[transport]`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `type` | `tcp` | `tcp` 或 `serial` |
| `bind` | `0.0.0.0` | TCP 监听地址，`*` 表示所有地址 |
| `port` | `8888` | TCP 端口，1–65535 |
| `device` | `/dev/ttyS3` | 串口设备（`type = serial`） |
| `baud` | `115200` | 串口波特率：9600–921600 中支持的档位 |

TCP 同一时间只接受一个控制客户端；客户端断开后可以重新连接。串口使用 8N1、无流控。

## 4. `[fpga]`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `backend` | `mock` | `mmap`（`/dev/mem`）或 `mock`（内存数组） |
| `device` | `/dev/mem` | 映射设备 |
| `base` | `0x40000000` | 映射起始物理地址，必须页对齐 |
| `size` | `0x10000` | 映射长度，1 字节–1 GiB（mock 上限 16 MiB） |

`backend = mock` 时 `base` 被忽略，寄存器读写落在进程内内存数组，便于无硬件联调。

## 5. `[reg.NAME]`

每个命名寄存器一个节，`NAME` 即寄存器名（区分大小写），供 `[param.*]` 和
`[behavior]` 引用。

| 键 | 默认值 | 说明 |
|----|--------|------|
| `offset` | 必填 | 相对 `[fpga] base` 的字节偏移 |
| `width` | `4` | 1/2/4 字节或 8/16/32 位；`offset` 必须按实际字节宽度对齐 |
| `access` | `rw` | `rw` 或 `ro`（只读寄存器写操作返回错误） |

示例：

```ini
[reg.STREAM_EN]
offset = 0x0000
width = 32
access = rw
```

## 6. `[sensor]`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `enabled` | `true` | 为 false 时跳过传感器初始化，sensor 参数返回不支持 |
| `required` | `true` | 初始化失败时是否终止进程；false 时仅告警并继续 |
| `apply_defaults` | `false` | 启动时是否把 `[param.*] default` 写入硬件 |
| `backend` | `i2c` | `i2c`（`/dev/i2c-N`）或 `mock`（内存寄存器表） |
| `device` | `/dev/i2c-1` | I2C 适配器设备节点 |
| `address` | `0x36` | 7 位 I2C 地址（0–0x7F） |
| `reg_width` | `2` | 寄存器地址字节数：1 或 2，线上大端 |
| `data_width` | `1` | 寄存器数据字节数：1/2/4 |
| `data_endian` | `big` | 多字节数据字节序：`big` 或 `little` |
| `stream_reg` | 无 | 可选，数据流控制寄存器 |
| `stream_on` | `1` | 开流写入值 |
| `stream_off` | `0` | 关流写入值 |
| `trigger_reg` | 无 | 可选，软触发寄存器 |
| `trigger_value` | `1` | 软触发写入值 |

I2C 地址与数据均通过 `I2C_RDWR` 组合消息读写（写寄存器地址 + 重复起始读数据），
不依赖 `I2C_SLAVE` ioctl。寄存器地址固定大端发送。

## 7. `[sensor.init]`

按文件顺序执行的上电初始化序列。键为操作名，可重复：

| 操作 | 格式 | 说明 |
|------|------|------|
| `w` / `write` | `w = 0xREG 0xVALUE` | 写寄存器；value 必须能放进 `data_width` |
| `delay` | `delay = 10` | 延时毫秒数，0–600000 |
| `poll` | `poll = 0xREG 0xMASK 0xEXPECTED 500` | 每 2 ms 读取，直到 `(value & MASK) == (EXPECTED & MASK)`，超时失败 |

示例：

```ini
[sensor.init]
w = 0x0100 0x01
delay = 10
w = 0x0100 0x00
poll = 0x300A 0xFF 0x00 500
```

任何一步失败都会使 `initialize()` 失败；`[sensor] required = true` 时进程退出，
否则应用继续运行但传感器相关命令返回执行失败。

## 8. `[param.0xNNNN]`

每个参数一个节，节名后缀是协议参数 ID（支持 `0x`）。`target` 决定路由：

### 8.1 `target = sensor`（默认）

| 键 | 默认值 | 说明 |
|----|--------|------|
| `reg` | 必填 | 传感器寄存器地址 |
| `width` | `[sensor] data_width` | 数据字节数 1–4（支持 3 字节寄存器） |
| `reg_width` | `[sensor] reg_width` | 寄存器地址字节数 1/2 |
| `endian` | `[sensor] data_endian` | `big`/`little` |
| `mul` / `div` | `1` / `1` | 物理值换算系数，均须 1–1000000 |
| `min` / `max` | `0` / 数据宽度掩码 | 物理值范围 |
| `default` | `min` | 默认物理值（`apply_defaults` 开启时写入） |

### 8.2 `target = fpga`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `register` | 必填 | `[reg.NAME]` 中的寄存器名 |
| `mul` / `div` | `1` / `1` | 物理值换算 |
| `min` / `max` | `0` / 寄存器宽度掩码 | 物理值范围 |

示例：帧率寄存器单位为 0.01 fps：

```ini
[param.0x0003]
target = fpga
register = FRAME_RATE
mul = 100
div = 1
min = 1
max = 1000
```

物理值 30 → 原始值 3000；读回 3000 → 物理值 30。

未在配置中出现的参数 ID 返回 `Unsupported`。同一 ID 不能同时由 sensor 和 FPGA
提供，加载时会报错。

## 9. `[behavior]`

| 键 | 默认值 | 说明 |
|----|--------|------|
| `stream_register` | 空 | 数据流开关使用的 `[reg.NAME]`；为空则使用 `[sensor] stream_reg` |
| `trigger_register` | 空 | 软触发使用的 `[reg.NAME]`；为空则使用 `[sensor] trigger_reg` |

两个寄存器都未配置时，对应行为返回 `Unsupported`。数据流写入值来自请求（0/1），
软触发固定写 1。

## 10. 校验与错误处理

启动阶段会校验：

- 寄存器 `width` 只能为 1/2/4，偏移必须对齐且不能越界；
- 参数 ID 非 0，`min <= max`，`default` 在范围内；
- 传感器/数据宽度合法，初始化值能放进数据宽度；
- `[param.*] target` 只能为 `sensor` 或 `fpga`，FPGA 参数引用的寄存器必须存在；
- 传输类型、端口、波特率、地址范围。

任何校验失败都会打印 `[section] key: reason` 并以非 0 退出，便于 systemd 重启和
日志排查。
