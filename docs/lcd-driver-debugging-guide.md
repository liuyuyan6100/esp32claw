# LCD 驱动调试经验文档（ST7789 + ESP32-S3 + 立创实战派）

> 个人调试经验文档。记录在 ESP-Claw 项目中驱动立创·实战派 ESP32-S3 板载 ST7789 LCD 屏的完整过程，包括驱动原理、乐鑫 Board Manager 与立创官方例程的差异点、以及调试过程中反复踩到的坑。
>
> 适用硬件：立创·实战派 ESP32-S3（ESP32-S3-WROOM-1-N16R8，16 MB Flash + 8 MB Octal PSRAM）
> 适用软件：ESP-IDF v5.5.4，ESP-Claw 仓库 `lckfb_szpi_esp32s3` 板型
> 参考例程：`D:\code\espclaw\lichuang-dev\06-lcd`（立创官方 LCD 测试程序，能正常显示鹦鹉图片）

## 1. LCD 驱动原理

### 1.1 硬件架构

立创实战派的 LCD 子系统由三层器件协作：

```
ESP32-S3 ──SPI3──> ST7789 (LCD 控制器) ──> 320x240 RGB565 屏
         ──I2C0──> PCA9557 (IO 扩展器) ──IO0──> LCD_CS (片选)
                                       ──IO1──> PA_EN (功放使能)
                                       ──IO2──> DVP_PWDN (摄像头休眠)
         ──LEDC──> GPIO42 ──> LCD 背光 (低电平点亮)
```

关键引脚（来自立创原理图）：

| 功能 | 器件/引脚 | 备注 |
|------|-----------|------|
| SPI MOSI | GPIO40 | LCD 数据线 |
| SPI SCK | GPIO41 | LCD 时钟线 |
| LCD DC | GPIO39 | 数据/命令选择（1=数据, 0=命令） |
| LCD CS | PCA9557 IO0 | 片选，低电平有效（**不在 ESP32 直连 GPIO 上**） |
| LCD RST | NC | 无硬连接，只能软件复位 |
| LCD 背光 | GPIO42 | LEDC PWM，低电平点亮（active-low） |
| I2C SDA | GPIO1 | PCA9557 通信 |
| I2C SCL | GPIO2 | PCA9557 通信 |
| PCA9557 地址 | 0x19 (7-bit) / 0x32 (8-bit) | I2C 地址 |

### 1.2 ESP-IDF 的 esp_lcd 组件分层

ESP-IDF v5.x 把 LCD 驱动拆成两层：

```
应用层
  │  esp_lcd_panel_draw_bitmap() / esp_lcd_panel_init() / ...
  ▼
Panel 层 (esp_lcd_panel_ops.h)
  │  esp_lcd_new_panel_st7789() —— ST7789 命令序列封装
  ▼
Panel IO 层 (esp_lcd_panel_io.h)
  │  esp_lcd_new_panel_io_spi() —— SPI 传输封装（DC 时序、命令/参数拆分）
  ▼
SPI Master 驱动 (driver/spi_master.h)
  │  spi_bus_initialize() / spi_device_add_device()
  ▼
硬件 SPI 控制器 (SPI2_HOST / SPI3_HOST)
```

- **Panel IO 层**：负责把"发送命令 + 参数"翻译成 SPI 事务，自动处理 DC 引脚电平（命令时 DC=0，参数时 DC=1）。还支持 `on_color_trans_done` 回调。
- **Panel 层**：负责器件初始化序列（SWRESET、SLPOUT、INVON、DISPON 等）和坐标变换（swap_xy、mirror、invert_color）。
- **SPI Master 层**：负责底层 DMA 传输，每个 device 有自己的 `max_transfer_sz`，超出会触发 `setup_dma_priv_buffer` 分配内部 DMA 缓冲。

### 1.3 I2C → PCA9557 → LCD_CS 依赖链

这是立创实战派 LCD 最大的特点：**LCD 片选 CS 不在 ESP32 直连 GPIO 上，而是挂在 PCA9557 IO 扩展器的 IO0 上**。这意味着：

1. 必须先初始化 I2C 总线
2. 再初始化 PCA9557（配置 IO0 为输出，并拉低）
3. 之后 SPI 通信才能到达 ST7789（CS=0 时选通）

如果 PCA9557 没初始化或 CS 没拉低，SPI 信号发出去 ST7789 也不响应，表现为"屏幕完全无反应"。这是排查 LCD 不显示的**第一道关卡**。

### 1.4 ST7789 初始化序列

正确的初始化顺序（参考立创 06-lcd `bsp_display_new()` + `bsp_lcd_init()`）：

```c
esp_lcd_panel_reset(panel);          // 软件复位（发 SWRESET 命令）
vTaskDelay(10ms);
lcd_cs(0);                           // 拉低 LCD_CS 选通 ST7789（PCA9557 IO0）
vTaskDelay(10ms);
esp_lcd_panel_init(panel);           // 发 SLPOUT + 初始化命令序列
vTaskDelay(50ms);                    // 等待 ST7789 退出 sleep
esp_lcd_panel_invert_color(panel, true);  // 颜色反转（ST7789 默认需要）
esp_lcd_panel_swap_xy(panel, true);       // 横屏（320x240 -> 240x320 旋转）
esp_lcd_panel_mirror(panel, true, false); // X 轴镜像
lcd_set_color(0x0000);               // 清屏黑色
esp_lcd_panel_disp_on_off(panel, true);   // 开显示（DISPON）
backlight_on(100%);                  // 开背光
```

### 1.5 背光（LEDC PWM）

GPIO42 是背光控制脚，**低电平点亮**（active-low）。必须用 LEDC 配合 `output_invert=true`：

```c
ledc_channel_config_t ch_conf = {
    .gpio_num = BSP_LCD_BACKLIGHT,           // GPIO42
    .speed_mode = LEDC_LOW_SPEED_MODE,
    .channel = LEDC_CHANNEL_0,
    .timer_sel = LEDC_TIMER_1,
    .duty = 0,                               // 初始占空比 0
    .flags.output_invert = true,             // 关键：反相输出，duty=0 时实际为高电平（灭灯）
};
```

设占空比为 1023（10-bit 满档）时，反相后输出低电平，背光全亮。

## 2. 乐鑫 Board Manager 与立创 06-lcd 的差异点

ESP-Claw 项目用乐鑫 Board Manager 管理板载设备；立创 06-lcd 是官方裸机例程。两者在 LCD 配置上有几处关键差异，这正是调试初期屏幕不显示的根因。

### 2.1 配置对比表

| 配置项 | 立创 06-lcd（正常显示） | ESP-Claw Board Manager（屏幕不显示） |
|--------|-------------------------|--------------------------------------|
| SPI 端口 | SPI3_HOST | SPI3_HOST |
| SPI mode | 2 | 2 |
| PCLK 频率 | 80 MHz | 80 MHz |
| trans_queue_depth | 10 | 10 |
| **max_transfer_sz** | **153600**（全帧 320×240×2） | **12800**（仅 16 行） |
| **data_endian** | **未设置（默认 BIG）** | **未设置（默认 BIG）** |
| DC 引脚 | GPIO39 | GPIO39 |
| CS 引脚 | NC（PCA9557 IO0 控制） | NC（PCA9557 IO0 控制） |
| **PCA9557 控制方式** | **自己操作 I2C 寄存器** | **esp_io_expander 抽象层** |
| **I2C 驱动版本** | **driver_ng (i2c_master.h)** | **driver_ng (i2c_master.h)** |
| 背光 | GPIO42 LEDC invert=true | GPIO42 LEDC invert=true |

表面看两者配置几乎一致，差异只在 `max_transfer_sz` 和 PCA9557 控制方式上。但实际运行时，Board Manager 的 PCA9557 抽象层有运行时 bug（详见 3.2 节），导致 CS 控制失效。

### 2.2 关键差异详解

#### 差异 1：max_transfer_sz

- **06-lcd**：`max_transfer_sz = 320*240*2 = 153600`，可一次性传完整帧图片
- **Board Manager**：`max_transfer_sz = 12800`（仅 16 行），是默认值或保守配置

差异本身不会导致"屏幕不显示"（16 行也能传，只是要分块），但会影响后续图片显示的性能和实现方式。如果用 06-lcd 的单次全帧传输方式，在 Board Manager 的 12800 配置下会触发 `setup_dma_priv_buffer` 分配失败（详见 3.4 节）。

#### 差异 2：PCA9557 控制方式

- **06-lcd**：直接通过 I2C 写 PCA9557 寄存器，代码简单直接：
  ```c
  pca9557_write_reg(PCA9557_REG_OUTPUT, 0x05);  // 设置输出值
  pca9557_write_reg(PCA9557_REG_CONFIG, 0xF8);  // 配置方向
  pca9557_set_pin(0, 0);                         // 拉低 IO0 (LCD_CS)
  ```

- **Board Manager**：通过 `esp_io_expander` 抽象层，调用 `esp_io_expander_set_dir` / `esp_io_expander_set_level`：
  ```c
  esp_io_expander_set_dir(io_exp, BIT(0), IO_EXPANDER_OUTPUT);
  esp_io_expander_set_level(io_exp, BIT(0), 0);  // 拉低 LCD_CS
  ```

抽象层本身没问题，但 Board Manager 创建的 IO expander handle 在运行时有 bug：内部 `i2c_dev` 字段会变成 NULL，导致后续所有 `esp_io_expander_set_level` 调用失败（详见 3.2 节）。

#### 差异 3：I2C 驱动版本

两者都用 `driver_ng`（`driver/i2c_master.h`），这点是一致的。**关键坑在于：不能在同一个项目里混用旧 `driver/i2c.h` 和新 `driver/i2c_master.h`**，否则触发 `CONFLICT! driver_ng is not allowed to be used with this old driver` abort（详见 3.1 节）。

### 2.3 Board Manager 的初始化流程

ESP-Claw 在 boot 时由 Board Manager 自动初始化所有板载设备：

```
main.c
  └─ esp_board_manager_init()
       ├─ periph_i2c_init()         —— 初始化 I2C0 总线（driver_ng）
       ├─ dev_gpio_expander_init()  —— 创建 PCA9557 handle
       │    ├─ esp_board_periph_ref_handle("i2c_master", &i2c_handle)
       │    ├─ i2c_master_probe(0x19)  —— 探测地址
       │    ├─ io_expander_factory_entry_t(bus, 0x19, &dev)  —— 用 TCA9554 兼容驱动
       │    └─ esp_io_expander_set_dir/level  —— 配置 IO0/1/2
       │         └─ 日志: "Set IO expander pin 0 as output, level: 0"  (LCD_CS=0!)
       └─ dev_lcd_init()            —— 创建 SPI bus + Panel IO + ST7789 Panel
            └─ max_transfer_sz = 12800
```

**重要发现**：Board Manager 在 boot 时**已经把 LCD_CS 拉低了**（PCA9557 IO0=0）。这意味着 boot 之后理论上 SPI 通信已经能到达 ST7789，不需要再手动控制 CS。但 Board Manager 的 Panel 创建后屏幕仍然不显示，说明问题不在 CS，而在 Panel 配置或 SPI 传输本身。

## 3. 调试过程中反复踩的坑

### 3.1 坑 1：I2C 驱动冲突（driver_ng vs 旧 i2c.h）

**现象**：调用任何 I2C 函数立即 abort，日志：
```
E (1123) i2c: CONFLICT! driver_ng is not allowed to be used with this old driver
abort() was called
```

**原因**：Board Manager 用新驱动 `driver/i2c_master.h`（也叫 driver_ng），我在独立 LCD 驱动里引入了旧 `driver/i2c.h`（legacy driver）。ESP-IDF v5.x 明确禁止两者混用，否则直接 abort。

**解决**：删除 `#include "driver/i2c.h"`，改用 `driver/i2c_master.h`。如果需要操作 PCA9557，必须通过 Board Manager 暴露的 I2C bus handle，再自己 `i2c_master_bus_add_device` 添加设备。

**教训**：ESP-IDF v5.x 的 I2C 有两套驱动，**项目里只能选一套**。Board Manager 已选定 driver_ng，所有自定义 I2C 代码必须跟随。

### 3.2 坑 2：Board Manager 的 IO Expander Handle 运行时失效

**现象**：拿到 Board Manager 的 `esp_io_expander_handle_t` 后，调用 `esp_io_expander_set_level(handle, BIT(0), 0)` 报错：
```
E i2c.master: i2c_master_transmit_receive(1312): i2c handle not initialized
```

**原因**：跟踪到 `esp_io_expander_tca9554.c` 的 `read_input_reg` / `write_output_reg`，发现 `tca9554->i2c_handle` 是 NULL。Board Manager 在 `dev_gpio_expander_init` 里通过 `io_expander_factory_entry_t` 创建 handle，内部调用 `i2c_master_bus_add_device` 给 `tca9554->i2c_handle` 赋值。但运行时这个字段变成了 NULL，说明 handle 被破坏或没有正确传递。

可能原因：
1. Board Manager 的 `esp_board_periph_ref_handle` 引用计数有问题，I2C bus handle 被释放了
2. `io_expander_factory_entry_t` 工厂函数创建的 handle 类型不匹配
3. 内存被其他模块踩踏

**解决**：不依赖 Board Manager 的 IO expander handle，**自己重新 add device**：
```c
esp_board_manager_get_periph_handle("i2c_master", (void **)&i2c_bus);
i2c_master_bus_add_device(i2c_bus, &dev_cfg, &pca9557_dev);
// 之后直接用 pca9557_dev 操作寄存器
```

**教训**：Board Manager 的抽象层在某些版本下有 bug，关键 IO 控制最好自己掌握底层 I2C 操作，不要完全依赖抽象层。

### 3.3 坑 3：SPI Bus 已初始化，无法重新初始化

**现象**：调用 `spi_bus_initialize(SPI3_HOST, ...)` 报错：
```
E (34727) spi: spi_bus_initialize(816): SPI bus already initialized
```

**原因**：Board Manager 在 boot 时已经初始化了 SPI3 bus（max=12800）。要用自己的参数（max=153600）重新初始化，必须先释放旧的。

**解决**：先删除 Board Manager 的 Panel IO（这会释放 SPI device），再 `spi_bus_free`，最后重新 `spi_bus_initialize`：
```c
// 1. 删除 Board Manager 的 panel 和 panel io
esp_lcd_panel_del(board_panel);
esp_lcd_panel_io_del(board_io);
// 2. 释放 SPI bus
spi_bus_free(SPI3_HOST);
// 3. 重新初始化
spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO);
```

**教训**：SPI bus 是排他资源，一个 host 只能有一个 bus 实例。要先释放才能重新初始化，而释放 bus 前必须先删除所有挂在上面的 device。

### 3.4 坑 4：setup_dma_priv_buffer 分配失败

**现象**：调用 `esp_lcd_panel_draw_bitmap` 传输全帧（153600 字节）时报错：
```
E spi_master: setup_dma_priv_buffer(1208): Failed to allocate priv TX buffer
E lcd_panel.io.spi: panel_io_spi_tx_color(395): spi transmit (queue) color failed
E lcd_panel.st7789: panel_st7789_draw_bitmap(229): io tx color failed
```

**原因**：即使把 `max_transfer_sz` 设成 153600，SPI 驱动在 `setup_dma_priv_buffer` 里会从**内部 DMA 内存**（MALLOC_CAP_DMA）分配一块与传输大小相同的 priv buffer（用于把 PSRAM 数据拷贝到 DMA 可访问内存）。153600 字节的内部 DMA 内存分配失败（内部 RAM 不够）。

06-lcd 用旧版 ESP-IDF 可能没这个限制，或者立创例程运行时内部 RAM 更充裕。在 ESP-Claw 这种大型固件里，内部 RAM 被占满，无法分配 153600 字节连续 DMA 内存。

**解决**：改用分块传输，每次传 16 行（10240 字节）：
```c
const int strip_rows = 16;
const size_t strip_bytes = row_bytes * strip_rows;  // 10240 bytes
uint8_t *strip = heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA);
for (int y = 0; y < total_rows; y += strip_rows) {
    memcpy(strip, data + y * row_bytes, bytes_this);
    esp_lcd_panel_draw_bitmap(panel, 0, y, width, y + rows_this, strip);
    vTaskDelay(20ms);  // 等待非阻塞 SPI 传输完成
}
free(strip);
```

**教训**：在 ESP32-S3 大型固件里，**不要试图一次性传输整帧图片**。内部 DMA 内存稀缺（通常只剩几十 KB），153600 字节的连续分配几乎必失败。分块传输（16 行 = 10240 字节）是稳定可靠的方案。

### 3.5 坑 5：esp_io_expander API 签名搞错

**现象**：编译报错参数数量不对，或运行时设置错误的引脚。

**原因**：`esp_io_expander_set_dir` 的签名是 3 参数：
```c
esp_err_t esp_io_expander_set_dir(handle, pin_mask, dir);
// pin_mask 是 BIT mask，如 BIT(0) 表示 IO0
```

不是 2 参数的 `set_dir(handle, dir)`。

`esp_io_expander_set_level` 的 `pin_num_mask` 也是 BIT mask：
```c
esp_io_expander_set_level(handle, BIT(0), 0);  // 正确：BIT(0) 操作 IO0
// 不是 esp_io_expander_set_level(handle, 0, 0);  // 错误：0 不匹配任何引脚
```

**解决**：仔细看头文件签名，`pin_mask` 用 `BIT(n)` 宏。

**教训**：esp_io_expander 的 API 设计是批量操作（一次设多个引脚），所以用 mask 而不是 index。`BIT(0)` 才是 IO0，直接传 `0` 什么都不做，传 `1` 才是 IO0。

### 3.6 坑 6：GPIO 42 LEDC 冲突警告

**现象**：配置 LEDC 时报警告：
```
W ledc: GPIO 42 is not usable, maybe conflict with others
```

**原因**：Board Manager 在 boot 时已经把 GPIO42 配置成 LEDC 通道。再次 `ledc_channel_config` 会触发冲突警告。

**解决**：这个警告**不影响功能**，LEDC 仍然能正常输出 PWM。可以忽略，或者先 `ledc_stop` 再重新配置。简单起见直接忽略即可。

**教训**：Board Manager 已配置的 GPIO，重复配置会产生警告但不一定失效。看日志时要区分 Warning 和 Error。

### 3.7 坑 7：分块传输只显示半张图片（strip_rows 过大）

**现象**：`lcd direct` 命令执行无报错，日志显示 `Draw parrot 320x240: ok`，但屏幕只显示了上半部分鹦鹉图片，下半部分是黑屏。

**定位过程**：

1. **第一步：确认数据源完整**。`gImage_yingwu` 是 320×240 RGB565 = 153600 字节，用 `sizeof(gImage_yingwu)` 确认数组大小正确，排除数据本身缺失。

2. **第二步：加日志看每个 chunk 的传输结果**。在分块循环里给每次 `esp_lcd_panel_draw_bitmap` 加返回值检查：
   ```c
   esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y, 320, y+strip_rows, strip);
   ESP_LOGI(TAG, "chunk y=%d err=%s", y, esp_err_to_name(err));
   ```
   发现前几个 chunk 返回 `ESP_OK`，但从某个 chunk 开始返回 `ESP_ERR_NO_MEM`，后续全部失败。失败的 chunk 正好对应屏幕下半部分。

3. **第三步：对比成功/失败 chunk 的分配大小**。第一版 `strip_rows=32`，每个 chunk `strip_bytes = 640 × 32 = 20480` 字节。`setup_dma_priv_buffer` 从内部 DMA 内存分配 20480 字节失败（内部 RAM 碎片化 + 大型固件占用），但 10240 字节（strip_rows=16）能成功。

4. **第四步：验证假设**。把 `strip_rows` 从 32 改成 16，所有 15 个 chunk 全部 `ESP_OK`，整张鹦鹉图片完整显示。

**根因**：

`esp_lcd_panel_draw_bitmap` 内部调用 SPI 驱动的 `setup_dma_priv_buffer`，会从**内部 DMA 内存**（`MALLOC_CAP_DMA`）分配一块与传输大小相同的 priv buffer（用于把 PSRAM/flash 数据拷贝到 DMA 可访问的内部 RAM）。这块内存的分配能力受限于：
- 内部 RAM 总量（ESP32-S3 约 512KB，但大型固件运行后剩余很少）
- 内存碎片化程度（运行越久碎片越多）
- 单次分配大小（越大越容易失败）

`strip_rows=32` → 20480 字节，在 ESP-Claw 这种大型固件里间歇性分配失败；`strip_rows=16` → 10240 字节，稳定成功。

**修复**：

```c
// 修复前（strip_rows=32，20480 字节，后半 chunk 分配失败）
const int strip_rows = 32;

// 修复后（strip_rows=16，10240 字节，全部成功）
const int strip_rows = 16;
```

同时加返回值检查和错误日志，避免静默失败：
```c
esp_err_t err = esp_lcd_panel_draw_bitmap(panel, x_start, y_start + y,
                                          x_end, y_start + y + rows_this, strip);
if (err != ESP_OK) {
    ESP_LOGE(TAG, "draw_bitmap y=%d failed: %s", y, esp_err_to_name(err));
}
vTaskDelay(pdMS_TO_TICKS(20));
```

**教训**：

1. **不要被上层日志误导**。`cmd_lcd.c` 打印的 `Draw parrot 320x240: ok` 只代表函数执行完毕，不代表每个 chunk 的 `draw_bitmap` 都成功。必须在分块循环内部检查返回值，才能发现后半 chunk 的 `ESP_ERR_NO_MEM`。
2. **分块大小要保守**。ESP-Claw 是大型固件，内部 DMA 内存紧张，分块不要超过 10240 字节（16 行 × 320 像素 × 2 字节）。
3. **"半张图片"的通用排查思路**：数据源完整 → 加返回值日志 → 找到失败的 chunk → 对比成功/失败的分配大小 → 减小分块直到全部成功。

### 3.8 坑 8：LCD_CS 操作时机

**现象**：Board Manager 已经在 boot 时拉低 LCD_CS，但 Panel 初始化后屏幕仍然不显示。

**原因**：最初以为 Board Manager 设的 CS=0 不可靠，想自己重新控制 CS。但尝试用 Board Manager 的 IO expander handle 控制 CS 时遇到坑 3.2（handle 失效）。绕过 Board Manager 自己 add I2C device 后，能正常控制 CS，但屏幕仍然不显示——说明问题不在 CS，而在 SPI 传输本身（坑 3.4）。

**最终方案**：自己控制 CS 更可靠（不依赖有 bug 的抽象层），在 `panel_reset` 后、`panel_init` 前拉低 CS：
```c
esp_lcd_panel_reset(panel);
vTaskDelay(10ms);
lcd_direct_cs(0);              // 选通 ST7789
vTaskDelay(10ms);
esp_lcd_panel_init(panel);
```

**教训**：LCD_CS 是 SPI 通信的前提，必须确保 CS=0 后再发命令。但 CS 正确不等于屏幕一定能显示，还要看 SPI 传输是否成功（DMA buffer 是否分配成功、数据是否真的发出去了）。

## 4. 最终可行方案

### 4.1 独立 LCD 驱动（绕过 Board Manager）

经过反复调试，最终方案是写一套独立 LCD 驱动 `lcd_direct.c/h`，不依赖 Board Manager 的 Panel/IO Expander，自己掌握所有底层操作：

```
application/edge_agent/components/cmd_lcd/
  ├── lcd_direct.h        —— 独立 LCD 驱动头文件
  ├── lcd_direct.c        —— 独立 LCD 驱动实现
  ├── cmd_lcd.c           —— CLI 命令入口（lcd direct / lcd direct_fill）
  └── CMakeLists.txt
```

### 4.2 初始化流程

```c
esp_err_t lcd_direct_init(void) {
    // 1. PCA9557：从 Board Manager 拿 I2C bus handle，自己 add device
    esp_board_manager_get_periph_handle("i2c_master", &i2c_bus);
    i2c_master_bus_add_device(i2c_bus, &dev_cfg, &pca9557_dev);
    pca9557_write_reg(PCA9557_REG_OUTPUT, 0x05);  // 默认输出值
    pca9557_write_reg(PCA9557_REG_CONFIG, 0xF8);  // IO0/1/2 输出

    // 2. 背光：LEDC + output_invert=true
    ledc_timer_config(...);
    ledc_channel_config(...flags.output_invert = true);

    // 3. SPI bus：先释放 Board Manager 的，再用 max=153600 重新初始化
    spi_bus_free(SPI3_HOST);
    spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO);  // max=153600

    // 4. Panel IO + ST7789 Panel（配置与 06-lcd 完全一致）
    esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &io_handle);
    esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_handle);
    // io_config: dc=39, cs=NC, mode=2, 80MHz, trans_queue_depth=10
    // panel_config: reset=NC, RGB, 16bpp, data_endian=默认(BIG)

    // 5. 初始化序列（1:1 复制 06-lcd）
    esp_lcd_panel_reset(panel);
    vTaskDelay(10ms);
    lcd_direct_cs(0);                          // PCA9557 IO0 = 0
    vTaskDelay(10ms);
    esp_lcd_panel_init(panel);
    vTaskDelay(50ms);
    esp_lcd_panel_invert_color(panel, true);
    esp_lcd_panel_swap_xy(panel, true);
    esp_lcd_panel_mirror(panel, true, false);
    lcd_direct_set_color(0x0000);              // 清屏
    esp_lcd_panel_disp_on_off(panel, true);
    lcd_direct_set_brightness(100);            // 开背光
}
```

### 4.3 图片传输（分块策略）

```c
void lcd_direct_draw_bitmap(x_start, y_start, x_end, y_end, data) {
    // 分块传输：每次 16 行 = 10240 字节
    const int strip_rows = 16;
    uint8_t *strip = heap_caps_malloc(10240, MALLOC_CAP_DMA);
    for (int y = 0; y < total_rows; y += strip_rows) {
        memcpy(strip, data + y * row_bytes, bytes_this);
        esp_lcd_panel_draw_bitmap(panel, 0, y, 320, y + 16, strip);
        vTaskDelay(20ms);  // 等非阻塞传输完成
    }
    free(strip);
}
```

### 4.4 CLI 命令

```
lcd direct           —— 初始化独立 LCD 驱动并显示鹦鹉图片
lcd direct_fill [color]  —— 用指定颜色填充屏幕
```

## 5. 调试方法论总结

### 5.1 排查 LCD 不显示的优先级

1. **第一步：确认硬件 OK** —— 烧立创官方例程（06-lcd）验证屏幕能亮。如果官方例程都不亮，是硬件问题。
2. **第二步：确认 CS 已拉低** —— 看 boot 日志有没有 "Set IO expander pin 0 as output, level: 0"。CS 不低，SPI 信号到不了 ST7789。
3. **第三步：确认 SPI 传输成功** —— 看有没有 `setup_dma_priv_buffer` 失败、`spi transmit color failed` 错误。
4. **第四步：确认初始化序列** —— invert/swap_xy/mirror 参数是否与参考例程一致。
5. **第五步：确认背光** —— GPIO42 LEDC 是否输出 PWM，duty 是否非 0。
6. **第六步：部分显示（半张图片）** —— 在分块循环内加返回值日志，找失败的 chunk，减小 strip_rows 直到全部成功。

### 5.2 MCP 调试流程

所有 ESP-IDF 编译/烧录/串口操作通过 `mcp_esp32-bridge` MCP 工具完成，禁止用沙箱 RunCommand：

```
get_status              —— 确认 bridge 运行中、串口已连
build                   —— 编译固件
flash                   —— 烧录固件
get_logs                —— 读 boot 日志，确认 PCA9557/SPI 初始化
send_and_collect("lcd direct", wait_seconds=15)
                        —— 发命令并收集响应
```

典型迭代循环：修改代码 → build → flash → get_logs → send_and_collect → 分析日志 → 修改代码...

### 5.3 关键日志关键字

| 关键字 | 含义 | 处理 |
|--------|------|------|
| `Set IO expander pin 0 as output, level: 0` | PCA9557 IO0(LCD_CS) 已拉低 | 正常 |
| `CONFLICT! driver_ng is not allowed` | I2C 驱动冲突 | 删除旧 i2c.h 引用 |
| `i2c handle not initialized` | IO expander handle 失效 | 自己 add I2C device |
| `SPI bus already initialized` | SPI bus 未释放 | 先 spi_bus_free |
| `Failed to allocate priv TX buffer` | DMA buffer 分配失败 | 改用分块传输（减小 strip_rows） |
| `spi transmit color failed` | SPI 传输失败 | 检查 DMA buffer、CS、SPI 配置 |
| `Draw parrot 320x240: ok` 但屏幕只显示半张 | 分块 chunk 后半部分 `ESP_ERR_NO_MEM` | 在循环内检查返回值，减小 strip_rows |
| `GPIO 42 is not usable` | LEDC GPIO 冲突 | 忽略（不影响功能） |

## 6. 参考路径

- 独立 LCD 驱动：`application/edge_agent/components/cmd_lcd/lcd_direct.c`
- CLI 命令：`application/edge_agent/components/cmd_lcd/cmd_lcd.c`
- Board Manager IO Expander：`managed_components/espressif__esp_board_manager/devices/dev_gpio_expander/`
- TCA9554 兼容驱动：`managed_components/espressif__esp_io_expander_tca9554/`
- 板型定义：`application/edge_agent/boards/lckfb/lckfb_szpi_esp32s3/`
- 立创参考例程：`D:\code\espclaw\lichuang-dev\06-lcd\main\esp32_s3_szp.c`
- SPI Master 源码：`C:\esp\v5.5.4\esp-idf\components\esp_driver_spi\src\gpspi\spi_master.c`
- MCP 调试指南：`docs/mcp-debug-guide.md`
- 板型配置指南：`docs/lckfb-szpi-esp32s3-configuration-guide.md`
