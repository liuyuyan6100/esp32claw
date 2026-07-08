# LCD 驱动测试用例文档（ST7789 + ESP32-S3 立创实战派）

> 个人测试用例文档。用于记录 LCD 驱动（`lcd_direct.c`）的功能测试和回归测试用例，方便后续集成到自动化测试平台。
>
> 适用硬件：立创·实战派 ESP32-S3（ESP32-S3-WROOM-1-N16R8）
> 适用软件：ESP-Claw `lckfb_szpi_esp32s3` 板型，`lcd_direct.c` 独立 LCD 驱动
> 测试工具：`mcp_esp32-bridge` MCP 工具（build / flash / send_and_collect / get_logs）
> 参考文档：[lcd-driver-debugging-guide.md](lcd-driver-debugging-guide.md)、[mcp-debug-guide.md](mcp-debug-guide.md)

## 1. 测试环境准备

### 1.1 硬件环境

| 项目 | 要求 |
|------|------|
| 开发板 | 立创·实战派 ESP32-S3（N16R8） |
| USB 连接 | COM6（CH340K），115200 baud |
| LCD 屏 | 板载 ST7789 320×240，无外接屏 |
| 摄像头/音频 | 不接入（避免与 PCA9557 IO 冲突） |
| SD 卡 | 可选，不影响 LCD 测试 |

### 1.2 软件环境

| 项目 | 要求 |
|------|------|
| ESP-IDF | v5.5.4（不是 v6.0.1） |
| Python env | `idf5.5_py3.13_env` |
| 板型 | `lckfb_szpi_esp32s3` |
| MCP bridge | `start.bat` 已启动，`get_status` 返回 `connected` |

### 1.3 测试前置条件

1. `start.bat` 已运行，MCP bridge 在线
2. ESP32 通过 USB 连接，`get_status` 能看到 COM6
3. 已执行过一次 `build`（确保编译环境正常）
4. 屏幕物理可见（测试人员需要肉眼确认显示效果）

### 1.4 测试命令清单

| 命令 | 用途 |
|------|------|
| `lcd direct` | 初始化独立 LCD 驱动 + 显示鹦鹉图片 |
| `lcd direct_fill [color]` | 用指定颜色填屏（需先 `lcd direct`） |
| `lcd info` | 查看 Board Manager LCD 状态 |
| `lcd release` | 释放 display owner 给 emote |
| `lcd bl <0-100>` | 设置背光亮度（Board Manager 驱动） |

颜色格式：`red` `green` `blue` `white` `black` `yellow` `cyan` `magenta` `orange` `gray` 或 `0xXXXX`（RGB565 hex）

## 2. 功能测试用例

### TC-01：独立驱动初始化 + 鹦鹉图片显示

**目的**：验证 `lcd_direct_init()` 完整流程能成功初始化 LCD 并显示鹦鹉图片。

**前置**：ESP32 已启动，串口可交互（`app>` 提示符）。

**步骤**：
1. 发送 `lcd direct`
2. 等待 15 秒收集响应
3. 检查日志关键字
4. 肉眼观察屏幕

**预期日志**：
```
[direct] board manager panel=0x... io=0x...
[direct] board manager panel deleted
[direct] board manager panel IO deleted
I lcd_direct: PCA9557 init OK: output=0x05 config=0xF8
I lcd_direct: Backlight init OK (gpio=42, invert=true, 10bit@5kHz)
I lcd_direct: Freed existing SPI bus (board manager's)
I lcd_direct: SPI bus init OK (port=2, mosi=40, sck=41, max=153600)
I lcd_direct: Panel IO created (dc=39, cs=NC, mode=2, 80MHz)
I lcd_direct: ST7789 panel created (reset=NC, RGB, 16bpp, endian=default)
I lcd_direct: panel_reset done
I lcd_direct: lcd_cs(0) done - ST7789 selected
I lcd_direct: panel_init done
I lcd_direct: invert/swap_xy/mirror done
I lcd_direct: disp_on done
I lcd_direct: backlight on 100%
I lcd_direct: lcd_direct_init complete
[direct] Draw parrot 320x240: ok
```

**预期显示**：屏幕完整显示鹦鹉图片，无花屏、无黑边、无颜色异常。

**失败排查**：
- 无 `PCA9557 init OK` → 检查 I2C 通信、地址 0x19
- 无 `SPI bus init OK` → 检查 Board Manager panel/IO 是否已删除
- 无 `Draw parrot 320x240: ok` → 检查 `setup_dma_priv_buffer` 错误
- 屏幕只显示半张 → 见 TC-08

**MCP 调用**：
```
send_and_collect(cmd="lcd direct", wait_seconds=15, timeout_ms=20000)
```

---

### TC-02：填屏 - 红色

**目的**：验证 `lcd_direct_set_color()` 能正确填充全屏纯色。

**前置**：已执行 `lcd direct`（panel handle 存在）。

**步骤**：
1. 发送 `lcd direct_fill red`
2. 等待 5 秒
3. 肉眼观察屏幕

**预期日志**：
```
direct_fill 0xF800: ok
```

**预期显示**：屏幕全部为红色，无黑区、无杂色。

**MCP 调用**：
```
send_and_collect(cmd="lcd direct_fill red", wait_seconds=5)
```

---

### TC-03：填屏 - 全颜色覆盖

**目的**：验证所有预设颜色都能正确显示，排除 RGB 通道错位。

**前置**：已执行 `lcd direct`。

**步骤**：依次发送以下命令，每个间隔 3 秒：
```
lcd direct_fill red
lcd direct_fill green
lcd direct_fill blue
lcd direct_fill white
lcd direct_fill black
lcd direct_fill yellow
lcd direct_fill cyan
lcd direct_fill magenta
```

**预期**：每种颜色都能正确填满屏幕，颜色与名称对应。

**关键检查点**：
- `red` 应为纯红（不能是青色，否则 RGB 通道反了）
- `white` 应为纯白（不能是黑色，否则 invert 反了）
- `black` 应为纯黑（背光仍亮但像素全黑）

---

### TC-04：RGB565 Hex 颜色

**目的**：验证 `0xXXXX` 格式的 RGB565 颜色解析。

**前置**：已执行 `lcd direct`。

**步骤**：
```
lcd direct_fill 0xF800    # 红
lcd direct_fill 0x07E0    # 绿
lcd direct_fill 0x001F    # 蓝
lcd direct_fill 0xFFFF    # 白
lcd direct_fill 0x0000    # 黑
```

**预期**：与 TC-03 的对应颜色完全一致。

---

### TC-05：背光亮度调节

**目的**：验证 LEDC 背光 PWM 控制有效。

**前置**：已执行 `lcd direct`（独立驱动已设背光 100%）。

**步骤**：
1. 发送 `lcd direct_fill white`（全白便于观察亮度）
2. 依次发送：
   ```
   lcd bl 100
   lcd bl 50
   lcd bl 10
   lcd bl 0
   lcd bl 100
   ```
3. 每步肉眼观察屏幕亮度变化

**预期**：
- `bl 100` 全亮
- `bl 50` 明显变暗
- `bl 10` 很暗
- `bl 0` 背光完全熄灭（屏幕看不见）
- `bl 100` 恢复全亮

**注意**：`lcd bl` 走 Board Manager 的 LEDC 通道，与 `lcd_direct` 的 LEDC 通道相同（GPIO42, CH0），所以两者会互相影响。这是预期行为。

---

### TC-06：重复初始化（幂等性）

**目的**：验证连续两次 `lcd direct` 不会崩溃。

**前置**：已执行一次 `lcd direct`。

**步骤**：
1. 再次发送 `lcd direct`
2. 检查是否崩溃或报错

**预期**：
- 第二次执行时，`spi_bus_free` 会释放第一次的 bus
- 重新初始化成功
- 屏幕重新显示鹦鹉图片
- 无 abort、无 panic

**可能日志**：
```
E spi: spi_bus_initialize: SPI bus already initialized  (如果 free 失败)
```
如果出现此错误，说明 `spi_bus_free` 没成功，需要检查是否有未释放的 SPI device。

---

### TC-07：Board Manager 与独立驱动切换

**目的**：验证在 Board Manager 驱动和独立驱动之间切换不会死锁。

**前置**：已执行 `lcd direct`。

**步骤**：
1. 发送 `lcd release`（释放 display owner）
2. 发送 `lcd info`（查看 Board Manager 状态）
3. 再次发送 `lcd direct`（重新初始化独立驱动）

**预期**：
- `lcd release` 成功
- `lcd info` 能正常返回 Board Manager 信息
- `lcd direct` 能重新初始化并显示鹦鹉

**注意**：`lcd release` 不会恢复 Board Manager 的 panel handle（已被 `lcd direct` 删除），但能释放 display arbiter 的 owner。

---

### TC-08：分块传输完整性（半张图片回归）

**目的**：回归测试坑 3.7（strip_rows 过大导致只显示半张图片）。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 等待完成
3. **重点检查**：屏幕是否完整显示鹦鹉图片，特别是下半部分

**预期**：整张鹦鹉图片完整显示，无下半部分黑屏。

**失败判定**：
- 屏幕下半部分黑屏 → 分块传输后半 chunk 失败
- 需检查日志中是否有 `ESP_ERR_NO_MEM` 或 `draw_bitmap y=... failed`
- 可能需要减小 `strip_rows`（当前 16，若失败试 8）

**自动化检查点**：
- 日志中 `Draw parrot 320x240: ok` 存在
- 日志中无 `draw_bitmap y=` 失败错误
- （人工）屏幕下半部分有图像

---

### TC-09：I2C 驱动冲突回归

**目的**：回归测试坑 3.1（driver_ng vs 旧 i2c.h 冲突）。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `CONFLICT! driver_ng is not allowed`

**预期**：无冲突错误，PCA9557 初始化成功。

**失败判定**：日志出现 `CONFLICT! driver_ng is not allowed to be used with this old driver` 并 abort。
说明代码中误引入了 `driver/i2c.h`。

---

### TC-10：SPI Bus 释放回归

**目的**：回归测试坑 3.3（SPI bus 已初始化无法重新初始化）。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `Freed existing SPI bus (board manager's)`

**预期**：日志显示 `Freed existing SPI bus`，随后 `SPI bus init OK`。

**失败判定**：日志出现 `spi_bus_initialize(816): SPI bus already initialized`。
说明 Board Manager 的 panel/IO 未正确删除，或 `spi_bus_free` 失败。

---

### TC-11：PCA9557 Handle 有效性回归

**目的**：回归测试坑 3.2（Board Manager IO expander handle 运行时失效）。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `i2c handle not initialized`

**预期**：无此错误，`PCA9557 init OK` 正常打印。

**失败判定**：日志出现 `i2c.master: i2c_master_transmit_receive(1312): i2c handle not initialized`。
说明代码误用了 Board Manager 的 IO expander handle，应改用自己 `i2c_master_bus_add_device` 创建的 handle。

---

### TC-12：DMA Buffer 分配回归

**目的**：回归测试坑 3.4（setup_dma_priv_buffer 分配失败）。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `Failed to allocate priv TX buffer`

**预期**：无此错误，所有 chunk 传输成功。

**失败判定**：日志出现 `setup_dma_priv_buffer(1208): Failed to allocate priv TX buffer`。
说明 `strip_rows` 过大，需减小到 16 或更小。

---

### TC-13：LCD_CS 控制验证

**目的**：验证 `lcd_direct_cs(0)` 能正确拉低 CS 选通 ST7789。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `lcd_cs(0) done - ST7789 selected`

**预期**：日志显示 `lcd_cs(0) done`，随后 `panel_init done` 成功。

**失败判定**：
- 无 `lcd_cs(0) done` → PCA9557 写寄存器失败，检查 I2C 通信
- 有 `lcd_cs(0) done` 但 `panel_init` 失败 → 检查 SPI 配置

---

### TC-14：屏幕方向验证

**目的**：验证 `swap_xy(true)` 和 `mirror(true, false)` 配置正确，图片方向与立创 06-lcd 一致。

**前置**：已执行 `lcd direct`。

**步骤**：
1. 肉眼观察鹦鹉图片方向
2. 对比立创 06-lcd 例程的显示效果

**预期**：
- 图片为横屏显示（320 宽 × 240 高）
- 鹦鹉头朝上、尾朝下、面向右
- 无上下颠倒、无左右镜像

**失败判定**：
- 图片颠倒 → `mirror` 参数错误
- 图片竖屏 → `swap_xy` 未生效
- 图片左右反 → `mirror(true, false)` 应改为 `mirror(false, false)`

---

### TC-15：颜色反转验证

**目的**：验证 `invert_color(true)` 配置正确。

**前置**：已执行 `lcd direct`。

**步骤**：
1. 发送 `lcd direct_fill white`
2. 观察是否为纯白
3. 发送 `lcd direct_fill black`
4. 观察是否为纯黑

**预期**：
- `white` 显示纯白
- `black` 显示纯黑

**失败判定**：
- `white` 显示为黑 → `invert_color` 参数反了，或背光 `output_invert` 配错
- `black` 显示为白 → 同上

---

### TC-16：LEDC 背光冲突警告回归

**目的**：回归测试坑 3.6（GPIO42 LEDC 冲突警告），确认警告不影响功能。

**前置**：ESP32 已启动。

**步骤**：
1. 发送 `lcd direct`
2. 检查日志中是否有 `GPIO 42 is not usable, maybe conflict with others`

**预期**：出现此 Warning，但背光仍能正常工作（`Backlight init OK` 紧随其后）。

**失败判定**：
- 无 `Backlight init OK` → LEDC 配置失败
- 背光不亮 → 检查 `output_invert` 和 duty 值

---

### TC-17：启动后 Boot Manager LCD 状态验证

**目的**：验证 Board Manager 在 boot 时已正确初始化 LCD 相关资源。

**前置**：ESP32 刚启动（boot 日志可见）。

**步骤**：
1. 重启 ESP32（`flash` 后自动重启，或按 reset 键）
2. 等待 12 秒
3. 用 `get_logs` 获取 boot 日志
4. 检查关键日志

**预期日志**：
```
I PERIPH_I2C: I2C master bus initialized successfully
I DEV_IO_EXPANDER: IO Expander found at address 0x32
I DEV_IO_EXPANDER: Set IO expander pin 0 as output, level: 0   (LCD_CS=0)
I DEV_IO_EXPANDER: Set IO expander pin 1 as output, level: 1   (PA_EN=1)
I DEV_IO_EXPANDER: Set IO expander pin 2 as output, level: 0   (DVP_PWDN=0)
```

**失败判定**：
- 无 `IO Expander found` → PCA9557 硬件问题或 I2C 地址错误
- `pin 0 level` 不为 0 → LCD_CS 未拉低，SPI 通信无法到达 ST7789

## 3. 回归测试套件

### 3.1 快速回归（每次代码变更后运行）

| 用例 | 命令 | 预期 |
|------|------|------|
| TC-01 | `lcd direct` | 鹦鹉图片完整显示 |
| TC-08 | （含在 TC-01 中） | 无半张图片 bug |
| TC-09 | （含在 TC-01 中） | 无 I2C 冲突 |
| TC-10 | （含在 TC-01 中） | SPI bus 正确释放 |
| TC-12 | （含在 TC-01 中） | 无 DMA buffer 失败 |

**MCP 自动化脚本**（伪代码）：
```python
# 快速回归测试
result = send_and_collect(cmd="lcd direct", wait_seconds=15)
logs = result.collected_lines

assert "PCA9557 init OK" in logs
assert "SPI bus init OK" in logs
assert "lcd_direct_init complete" in logs
assert "Draw parrot 320x240: ok" in logs
assert "CONFLICT! driver_ng" not in logs
assert "SPI bus already initialized" not in logs
assert "Failed to allocate priv TX buffer" not in logs
assert "i2c handle not initialized" not in logs
# 人工确认：屏幕显示完整鹦鹉图片
```

### 3.2 完整回归（重大变更后运行）

执行全部 TC-01 ~ TC-17，覆盖：
- 初始化流程
- 颜色显示
- 背光调节
- 幂等性
- 切换兼容性
- 所有已知坑的回归

### 3.3 Boot 阶段回归（板型配置变更后运行）

仅执行 TC-17，验证 Board Manager boot 阶段初始化正常。

## 4. 自动化集成建议

### 4.1 MCP 工具链自动化

所有测试用例都可通过 MCP 工具自动化执行：

```python
def test_lcd_direct():
    # 1. 编译烧录
    build(project="d:/code/espclaw/esp-claw/application/edge_agent")
    flash()
    sleep(75)  # 等待烧录完成

    # 2. 等待启动
    sleep(12)

    # 3. 执行测试
    result = send_and_collect(cmd="lcd direct", wait_seconds=15)
    logs = "\n".join(result.collected_lines)

    # 4. 自动断言
    assert "lcd_direct_init complete" in logs
    assert "Draw parrot 320x240: ok" in logs
    assert "CONFLICT! driver_ng" not in logs
    assert "SPI bus already initialized" not in logs
    assert "Failed to allocate priv TX buffer" not in logs
    assert "i2c handle not initialized" not in logs

def test_lcd_fill_colors():
    """测试全颜色覆盖"""
    send_and_collect(cmd="lcd direct", wait_seconds=15)
    for color in ["red", "green", "blue", "white", "black"]:
        result = send_and_collect(cmd=f"lcd direct_fill {color}", wait_seconds=3)
        assert "ok" in result.collected_lines
        # 人工确认颜色正确（自动化需配合摄像头识别）
```

### 4.2 无法自动化的部分

以下检查点需要人工或外部设备（摄像头）配合：

| 检查点 | 原因 | 自动化方案 |
|--------|------|-----------|
| 鹦鹉图片完整显示 | 屏幕内容需肉眼判断 | 接摄像头做图像识别 |
| 颜色正确性 | RGB 通道是否错位 | 接摄像头做颜色采样 |
| 屏幕方向 | 图片是否颠倒 | 接摄像头做方向检测 |
| 背光亮度变化 | 亮度渐变需肉眼判断 | 接光敏传感器测亮度 |

### 4.3 与 ESP32 嵌入式自动化测试平台集成

参考 [esp32-embedded-testing.md](esp32-embedded-testing.md) 的测试平台方案，LCD 测试可集成到：
- **测试治具**：ESP32 + 摄像头模块，对准 LCD 屏拍照
- **上位机软件**：通过 MCP 工具发送命令、采集日志、接收摄像头图像
- **判定逻辑**：日志断言 + 图像识别（检查屏幕是否有非黑像素、颜色是否匹配）

## 5. 测试结果记录模板

每次回归测试后填写：

```
测试日期：YYYY-MM-DD HH:MM
固件版本：commit <hash>
测试人员：<name>

TC-01 鹦鹉图片显示：  [ ] 通过  [ ] 失败
TC-02 红色填屏：      [ ] 通过  [ ] 失败
TC-03 全颜色覆盖：    [ ] 通过  [ ] 失败
TC-04 RGB565 Hex：    [ ] 通过  [ ] 失败
TC-05 背光调节：      [ ] 通过  [ ] 失败
TC-06 重复初始化：    [ ] 通过  [ ] 失败
TC-07 切换兼容性：    [ ] 通过  [ ] 失败
TC-08 半张图片回归：  [ ] 通过  [ ] 失败
TC-09 I2C 冲突回归：  [ ] 通过  [ ] 失败
TC-10 SPI 释放回归：  [ ] 通过  [ ] 失败
TC-11 PCA9557 回归：  [ ] 通过  [ ] 失败
TC-12 DMA buffer 回归：[ ] 通过 [ ] 失败
TC-13 LCD_CS 验证：   [ ] 通过  [ ] 失败
TC-14 屏幕方向：      [ ] 通过  [ ] 失败
TC-15 颜色反转：      [ ] 通过  [ ] 失败
TC-16 LEDC 警告回归： [ ] 通过  [ ] 失败
TC-17 Boot 状态：     [ ] 通过  [ ] 失败

失败用例详情：
<填写失败用例的日志摘录和现象>

人工观察记录：
- 鹦鹉图片方向：[ ] 正确  [ ] 颠倒  [ ] 镜像
- 颜色显示：    [ ] 正确  [ ] 异常（描述）
- 背光变化：    [ ] 正常  [ ] 无变化  [ ] 全灭
```

## 6. 已知限制

1. **无法纯自动化判断显示效果**：当前只能自动断言日志，屏幕内容需人工确认。后续可接摄像头做图像识别。

2. **`lcd direct` 会破坏 Board Manager 状态**：执行后 Board Manager 的 panel/IO handle 被删除，`lcd info` 等命令可能异常。需重启 ESP32 才能恢复 Board Manager LCD 功能。

3. **背光命令冲突**：`lcd bl` 和 `lcd_direct_set_brightness` 操作同一个 LEDC 通道，会互相覆盖。

4. **无外接屏测试**：当前测试仅覆盖板载 ST7789，未测试外接 SPI 屏的兼容性。

5. **测试依赖特定硬件**：所有用例假设使用立创实战派 ESP32-S3，其他板型需调整引脚配置。
