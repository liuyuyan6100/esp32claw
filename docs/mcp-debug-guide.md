# MCP 调试指南（mcp_esp32-bridge）

> 个人调试经验文档。用于记录如何通过 MCP（Model Context Protocol）直接操作 ESP32 进行固件调试，避免沙箱（RunCommand）的中间层延迟。

## 1. 概述

`mcp_esp32-bridge` 是一个 MCP server，提供 22 个工具直接操作 ESP32 设备：编译、烧录、串口通信、日志收集、板型管理。所有操作通过 MCP 协议直连，无沙箱层。

**核心原则**：
- 优先使用 MCP 工具，禁止使用 RunCommand 沙箱
- 通过 `send_and_collect` 获取设备实际响应，不盲猜
- 编译/烧录后必须验证日志，工具返回的 `ok:true` 不代表实际成功

## 2. 工具清单

### 2.1 编译构建（3 个）

| 工具 | 用途 | 关键参数 |
|------|------|----------|
| `build` | `idf.py build` 编译固件 | `board`（可选，指定板型会先 select_board） |
| `clean_build` | `idf.py fullclean` 全量清理 | 无参数 |
| `flash` | `idf.py -p <port> flash` 烧录 | `port`（默认 COM6）, `board`（可选） |

### 2.2 串口通信（5 个）

| 工具 | 用途 | 关键参数 |
|------|------|----------|
| `list_serial_ports` | 列出所有可用串口 | 无 |
| `open_serial` | 打开串口，启动后台读取线程 | `port`（必填）, `baud`（默认 115200） |
| `close_serial` | 关闭串口 | 无（flash 会自动释放/重连） |
| `send_command` | 异步发送命令，不等待响应 | `cmd`, `hex_mode`（默认 false） |
| `send_and_collect` | **核心工具**：发送命令 + 等待收集响应 | `cmd`, `wait_seconds`（0.1~10，默认 2）, `hex_mode` |

### 2.3 日志系统（7 个）

| 工具 | 用途 | 关键参数 |
|------|------|----------|
| `get_status` | 获取完整状态快照（串口/日志/WS 客户端） | 无 |
| `get_logs` | 获取历史日志（最近 N 行，可关键字过滤） | `lines`（默认 100）, `keyword` |
| `get_logs_since` | 增量获取：返回序列号 > seq 的所有新日志 | `seq`（默认 0） |
| `get_last_seq` | 获取当前日志缓冲最新序列号和总行数 | 无 |
| `clear_logs` | 清空日志缓冲（谨慎） | 无 |
| `dump_logs` | 内存日志导出为文件快照 | `lines`, `path`（可选） |
| `list_log_sessions` | 列出所有落盘会话文件 | 无 |
| `rotate_log_session` | 轮转会话：关闭当前文件，开新会话 | 无 |

### 2.4 板型/IDF 配置（6 个）

| 工具 | 用途 | 关键参数 |
|------|------|----------|
| `list_boards` | 列出项目支持的所有板型 | 无 |
| `select_board` | 选择目标板型（`idf.py bmgr -b <board>`） | `board` |
| `list_idf_projects` | 扫描可用的 ESP-IDF 项目 | 无 |
| `list_idf_versions` | 扫描已安装的 ESP-IDF 版本（默认 C:\esp\） | 无 |
| `get_idf_config` | 获取当前 ESP-IDF 配置 | 无 |
| `set_idf_config` | 更新配置（运行时 + 持久化 .env） | `project_dir`, `export_script`, `boards_dir`, `board` |

## 3. 典型调试流程

### 3.1 环境 readiness 检查

```python
# 1. 确认 MCP 服务可用
get_status()
# 期望: status=connected, port=COM6, log_lines>0

# 2. 确认 IDF 配置正确
get_idf_config()
# 期望: idf_initialized=true, board=lckfb_szpi_esp32s3
```

### 3.2 标准编译-烧录-测试流程

```python
# Step 1: 全量编译（首次或切换板型后）
clean_build()              # 清理 build/ 目录
build()                    # 全量编译

# Step 2: 验证编译日志（重要！工具返回 ok:true 不代表成功）
# 用 get_logs 查看末尾是否出现 "Project build complete"
get_logs(lines=20)
# 关键字检查：grep "FAILED:|error:|Project build complete"

# Step 3: 烧录
flash()

# Step 4: 等待设备重启（5 秒）
# 用空命令等待启动完成
send_and_collect(cmd="help", wait_seconds=3)

# Step 5: 测试目标命令
send_and_collect(cmd="lcd yingwu", wait_seconds=5)
# 检查 collected_lines 中的设备响应
```

### 3.3 增量编译

代码小改动后无需 clean_build，直接 `build()` 即可。ninja 会自动增量编译。

```python
# 修改单个文件后
build()                    # 增量编译（[11/12] 表示只编译了变化部分）
flash()                    # 烧录
```

### 3.4 增量日志监控

长时间调试时，避免重复读取历史日志：

```python
# 开始监控前
last_seq = get_last_seq()  # 记录当前位置

# 触发操作（如发送命令）
send_and_collect(cmd="lcd diag", wait_seconds=3)

# 只读取新产生的日志
new_logs = get_logs_since(seq=last_seq["last_seq"])
# 处理 new_logs.lines...
```

### 3.5 分阶段调试

```python
# 切换调试阶段时轮转会话，便于事后按阶段回看
rotate_log_session()
# 之后产生的日志写入新文件
```

## 4. 关键经验

### 4.1 工具返回值不可全信

`build` 和 `flash` 工具返回 `{"ok": true, "output": "编译完成"}` 不代表实际成功。必须用 `get_logs` 验证：

- **编译成功标志**：日志末尾出现 `Project build complete. To flash, run:`
- **烧录成功标志**：日志末尾出现 `Hard resetting via RTS pin...`
- **失败关键字**：`FAILED:`, `error:`, `No serial data received`

### 4.2 clean_build 与 build 的关系

- `clean_build`：执行 `idf.py fullclean`，删除整个 build/ 目录
- `build`：执行 `idf.py build`，ninja 自动判断增量/全量
- 修改 `CMakeLists.txt`、新增/删除源文件、切换板型 → 必须 `clean_build`
- 修改 .c/.h 文件内容 → 直接 `build` 即可

### 4.3 send_and_collect 的 wait_seconds

- 默认 2 秒太短，LCD/SPI 操作建议 5~8 秒
- 范围 0.1~10，超过 10 会被截断
- 日志量大时调小，设备响应慢时调大

### 4.4 flash 自动管理串口

`flash` 工具会自动：
1. 调用 `SerialManager.acquire_for_flash` 释放串口
2. 烧录完成后自动重连
3. 设备重启后日志会进入新的日志缓冲

**不需要手动 `close_serial`**。

### 4.5 日志缓冲限制

- 内存环形缓冲最多 10000 行（可在 .env 的 `LOG_MAX_LINES` 调整）
- 长时间运行后老日志会被覆盖，重要日志用 `dump_logs` 落盘
- `dump_logs` 是某一时刻的内存快照，会话文件是持续追加的实时流

### 4.6 中文编码问题

设备日志中的中文（如 `连接到系统上的设备没有发挥任何作用`）在串口读取时可能出现编码问题。`send_and_collect` 返回的 `collected_lines` 包含 `\r\n` 换行符。

## 5. 实战案例：LCD 显示调试

### 5.1 背景

ESP-Claw 项目中 ST7789 LCD 屏幕不显示。硬件诊断 `lcd diag` 显示所有信号正常，但 `lcd fill white` 后屏幕无变化。

### 5.2 集成立创官方代码对比

集成立创官方 `D:\code\espclaw\lichuang-dev\06-lcd` 的鹦鹉图片显示代码，直接对比是否能显示相同图片：

```c
// cmd_lcd.c 顶部
#include "D:/code/espclaw/lichuang-dev/06-lcd/main/yingwu.h"

// lcd yingwu 命令实现
if (strcmp(sub, "yingwu") == 0) {
    esp_err_t ret = ESP_OK;
    for (int y = 0; y < s_height; y += DMA_STRIP_HEIGHT) {
        int h = (y + DMA_STRIP_HEIGHT > s_height) ? (s_height - y) : DMA_STRIP_HEIGHT;
        size_t strip_bytes = (size_t)s_width * h * sizeof(uint16_t);
        memcpy(s_dma_buf, &gImage_yingwu[y * s_width * 2], strip_bytes);
        err = esp_lcd_panel_draw_bitmap(s_panel, 0, y, s_width, y + h, s_dma_buf);
        if (err != ESP_OK) {
            printf("draw_bitmap(y=%d) failed: %s\n", y, esp_err_to_name(err));
            if (ret == ESP_OK) ret = err;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    printf("Draw yingwu %dx%d: %s\n", s_width, s_height,
           ret == ESP_OK ? "ok" : esp_err_to_name(ret));
    return 0;
}
```

### 5.3 遇到的问题：ESP_ERR_NO_MEM

**第一次实现**：一次性传输 153600 字节（320x240x2 RGB565）

```python
send_and_collect(cmd="lcd yingwu", wait_seconds=5)
# 响应:
# E (43353) spi_master: setup_dma_priv_buffer(1208): Failed to allocate priv TX buffer
# E (43353) lcd_panel.io.spi: panel_io_spi_tx_color(395): spi transmit (queue) color failed
# Draw yingwu 320x240: ESP_ERR_NO_MEM
```

**原因**：SPI 驱动的 `setup_dma_priv_buffer` 无法为 153600 字节分配 DMA 私有 TX 缓冲区。

**解决方案**：分块传输，复用 `s_dma_buf`（DMA-capable strip buffer，DMA_STRIP_HEIGHT=16 行/块，每块 10240 字节）

```python
# 修改后重新编译烧录
build()
flash()
send_and_collect(cmd="lcd yingwu", wait_seconds=8)
# 响应:
# I (26640) cmd_lcd: LCD ready: 320x240 swap=1 fb=0x3c4e7498 dma=0x3fcd36e0
# Draw yingwu 320x240: ok
```

### 5.4 MCP 调试流程完整记录

```python
# 1. 确认 MCP 可用
get_status()
# → status=connected, port=COM6

# 2. 全量编译
clean_build()
build()
get_logs(lines=30)  # 验证 "Project build complete"

# 3. 烧录
flash()
get_logs(lines=10)  # 验证 "Hard resetting via RTS pin"

# 4. 等待启动
send_and_collect(cmd="help", wait_seconds=3)

# 5. 测试
send_and_collect(cmd="lcd yingwu", wait_seconds=8)
# 检查 collected_lines 中是否有错误
```

## 6. 常见错误处理

### 6.1 HTTP 502: MCP 服务未响应

```
{"ok": false, "error": "非 JSON 响应 (HTTP 502): "}
```

**原因**：MCP bridge 后台服务挂掉或未启动

**解决**：重启 `start.bat`（或对应的 MCP bridge 启动脚本）

### 6.2 编译报错但工具返回 ok

```python
build()
# → {"ok": true, "output": "编译完成"}  # 不可信！

get_logs(lines=30)
# 实际日志可能显示:
# FAILED: esp-idf/cmd_lcd/CMakeFiles/__idf_cmd_lcd.dir/cmd_lcd.c.obj
# D:/.../cmd_lcd.c:661:30: error: implicit declaration of function 'esp_io_expander_get_input'
```

**解决**：每次 build 后必须用 `get_logs` 验证

### 6.3 烧录失败：USB 断连

```
PermissionError(13): 连接到系统上的设备没有发挥任何作用
Failed to connect to ESP32-S3: No serial data received
```

**原因**：烧录过程中 USB 串口断连（ESP32-S3 USB OTG 特性）

**解决**：物理重新插拔 USB 线，再次 `flash()`

### 6.4 ninja 增量编译未触发

修改文件后 `build()` 返回 ok，但实际未重新编译：

```
[Omitted long matching line]  # 只有 cmake 配置，无 ninja 编译
```

**解决**：调用 `clean_build()` 强制全量重新编译

### 6.5 send_and_collect 返回空 collected_lines

```python
send_and_collect(cmd="lcd yingwu", wait_seconds=2)
# → collected_lines: []
```

**可能原因**：
- 设备未启动完成 → 等待更长时间（5~8 秒）
- 命令格式不对 → 检查 cmd 字符串
- 串口未打开 → `get_status()` 确认 `status=connected`

## 7. 工具调用约束

- **单次最大并行调用**：5 个（除非用户明确要求更多）
- **wait_seconds 范围**：0.1~10 秒
- **日志缓冲**：10000 行环形缓冲
- **波特率**：ESP32 默认 115200

## 8. 参考路径

- MCP 工具 schema 文件（solo_agent）：
  `C:\Users\liuyuyan\.trae-cn\mcps\s_esp-claw-93490a52\solo_agent\mcp_esp32-bridge\tools\*.json`
- 项目 ESP-IDF 路径：`C:\esp\v5.5.4\esp-idf`
- 项目根目录：`D:\code\espclaw\esp-claw`
- 应用目录：`D:\code\espclaw\esp-claw\application\edge_agent`
- 板型目录：`D:\code\espclaw\esp-claw\application\edge_agent\boards\lckfb\lckfb_szpi_esp32s3`

## 9. 历史调试经验

### 9.1 ESP-IDF Python 环境路径问题（2026-07-05）

`export.ps1` 检测到系统 Python 3.12，但实际安装的是 `idf5.5_py3.13_env`。修复 `idf_tool.py` 添加 `_detect_python_env()` 方法，从 `export.ps1` 路径提取 IDF 版本，扫描 `C:\Espressif\python_env\` 匹配 `idf5.5_*` 目录。

### 9.2 LCD SPI DMA 缓冲区问题（2026-07-05）

一次性传输 153600 字节 RGB565 图片，SPI 驱动 `setup_dma_priv_buffer` 分配失败。改用分块传输（DMA_STRIP_HEIGHT=16 行/块，每块 10240 字节）解决。

### 9.3 LCD 配置对比（2026-07-05）

ESP-Claw 与立创官方代码配置完全一致：
- SPI: cs=-1, dc=39, mode=2, pclk=80MHz, trans_queue_depth=10
- Panel: reset=-1, bits_per_pixel=16, rgb_ele_order=RGB
- PCA9557: IO0=0(LCD_CS低), IO1=1(PA_EN高), IO2=0
- 背光: gpio42, output_invert=true, duty=1023
- swap_xy=true, mirror_x=true, mirror_y=false, invert_color=true

`periph_spi.py` 确认未设置的 SPI 引脚默认为 -1(NC)，与立创官方显式设置 `GPIO_NUM_NC` 一致。
