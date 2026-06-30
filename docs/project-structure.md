# ESP-Claw 项目结构详解

本文档展示 ESP-Claw 每个目录与子模块的职责，帮助快速定位代码、理解构建流程，并展开调试。

---

## 顶层目录组织

```
esp-claw/
├── application/          # 可烧录固件应用
│   ├── edge_agent/       # AI Agent 主固件
│   └── mcp_server_point/ # 独立 MCP 服务器示例
├── components/           # 可复用固件组件
│   ├── claw_modules/     # Agent 运行时核心
│   ├── claw_capabilities/# Agent 可调用能力
│   ├── common/           # 应用装配与共享组件
│   └── lua_modules/      # 硬件驱动与高级 Lua 模块
├── docs/                 # 文档站点（Astro + Starlight）
└── .agents/              # 架构约束与规范（agent 指南）
```

---

## 主应用：`application/edge_agent/`

```
application/edge_agent/
├── main/
│   ├── main.c                   # 固件入口 app_main：NVS → WiFi → 文件系统 → 启动 Agent
│   ├── app_fs.c / app_fs.h      # 文件系统挂载（SYSTEM + DATA 分区）
│   └── edge_agent_version.c/.h  # 版本信息
├── boards/                      # 【板子定义】
│   └── espressif/esp32_S3_DevKitC_1/
│       ├── board_info.yaml           # 板子元信息
│       ├── board_devices.yaml        # 设备声明（外设 ID）
│       ├── board_peripherals.yaml    # 外设引脚/总线配置
│       ├── sdkconfig.defaults.board  # 板级 sdkconfig 默认值
│       └── setup_device.c            # 板级初始化（在 app_main 之前执行）
├── components/                  # 【应用级组件】
│   ├── app_config/              # 运行时配置存储（NVS 读写）
│   ├── http_server/             # 本地 Web 管理界面、REST JSON API、Web IM
│   └── cmd_wifi/                # Wi-Fi CLI 命令
├── fatfs_image/                 # 【构建期 FATFS 镜像源】
│   ├── system/                  # SYSTEM 分区源文件
│   │   └── .recovery/           # 恢复默认配置
│   │       ├── memory/identity.md, soul.md, user.md
│   │       ├── router_rules/router_rules.json
│   │       └── scheduler/schedules.json
│   └── storage/                 # DATA 分区源文件
│       ├── skills/              # 出厂预置技能（light_switch, plan_mode, scheduled_task）
│       └── fonts/ / static/     # 静态资源
├── partitions_8MB.csv / 16MB / 32MB  # 分区表
└── sdkconfig.defaults                # 默认 sdkconfig
```

### 板子适配结构（每个板子通用模板）

```
boards/<vendor>/<board>/
├── board_info.yaml          # 板子名称、芯片、ROM/RAM 容量
├── board_devices.yaml       # 设备声明（device id → 驱动类型）
├── board_peripherals.yaml   # 外设总线/引脚映射（I2C/SPI/UART/GPIO）
├── sdkconfig.defaults.board # 板级 Kconfig 覆盖
└── setup_device.c           # 板级初始化：注册外设、初始化 Flash/SD
```

---

## 运行时核心：`components/claw_modules/`

Agent 基础设施层，按职责分为 8 个子模块：

```
claw_modules/
├── claw_core/          # Agent 主循环、LLM 调用、上下文、中断
├── claw_cap/           # Capability 注册与分派层
├── claw_event_router/  # 事件路由与自动化
├── claw_memory/        # 会话历史、长期记忆、用户画像
├── claw_skill/         # 技能元数据扫描与加载
├── claw_manager/       # 多 Agent / 多会话管理
├── claw_ramfs/         # 内存文件系统
└── claw_utils/         # 字符串、时间工具函数
```

### `claw_core` — Agent 运行时核心

| 文件 | 职责 |
|---|---|
| src/claw_core.c | 核心：构建上下文 → LLM → 执行 tool → 持久化 → 返回 |
| src/claw_core_agent_loop.c | tool-call 循环处理（多轮对话） |
| src/claw_core_context.c | 上下文拼接（memory + session + skills + 其他 provider） |
| src/claw_core_context_persist.c | 上下文持久化 |
| src/claw_core_llm.c | LLM 调用封装 |
| src/claw_core_messages.c | 消息处理 |
| src/claw_core_events.c | 事件通知 |
| src/claw_core_control.c | Agent 控制（中断、停止） |
| src/claw_core_utils.c | 工具函数 |
| src/llm/claw_llm_runtime.c | LLM 运行时环境 |
| src/llm/backends/ | LLM 后端适配（OpenAI 兼容、Anthropic、Custom） |
| src/llm/media/claw_media_pipeline.c | 媒体推理管线 |
| include/claw_paths.h | `CLAW_PATH_SYSTEM` / `CLAW_PATH_DATA` 路径解析（**运行时文件系统分层核心**） |

### 其他核心模块

| 模块 | 主要源文件 | 职责 |
|---|---|---|
| claw_event_router | src/claw_event_router.c | 读取 `DATA/router_rules/router_rules.json`，事件匹配 + 动作执行 |
| claw_memory | src/claw_memory.c | 会话历史、长期记忆提取与持久化 |
| | src/claw_memory_session.c | 会话管理 |
| | src/claw_memory_profile.c | 用户画像/身份/人设 |
| claw_skill | src/claw_skill.c | 扫描 SYSTEM + DATA 双根下的 skill，加载 SKILL.md |
| claw_cap | src/claw_cap.c | 能力注册/查询/调用分发 |
| claw_manager | src/claw_agent_mgr.c | Agent 生命周期管理 |
| | src/claw_session_mgr.c | 会话生命周期管理 |

---

## 能力层：`components/claw_capabilities/`

每个 `cap_*` 是一个独立的能力组，通过 `components/common/app_claw/app_capabilities.c` 统一注册。

```
claw_capabilities/
├── cap_lua/              # Lua 脚本执行（同步/异步/运行时管理）
├── cap_files/            # 文件读写能力
├── cap_im_local/         # 本地 IM 通道
├── cap_im_platform/      # 外部 IM 平台（飞书 / QQ / Telegram / 微信）
├── cap_http_request/     # HTTP 客户端请求
├── cap_web_search/       # 联网搜索
├── cap_mcp_client/       # MCP 客户端（发现 + 调用远程工具）
├── cap_mcp_server/       # MCP 服务器（将本地能力暴露为标准 MCP 工具）
├── cap_scheduler/        # 定时任务（解析 + 存储 + 触发）
├── cap_skill_mgr/        # 技能安装/卸载/列举
├── cap_router_mgr/       # 路由规则管理
├── cap_session_mgr/      # 会话管理
├── cap_agent_mgr/        # Agent 管理
├── cap_llm_inspect/      # LLM 输出检查与分析
├── cap_llm_config/       # LLM 配置管理
├── cap_system/           # 系统信息与重启控制
├── cap_cli/              # 串口命令行扩展
└── cap_boards/           # 板子管理
```

---

## Lua 模块层：`components/lua_modules/`

Lua 模块分为**硬件驱动**和**高级功能**两类，通过 `components/common/app_claw/app_lua_modules.c` 注册到 Lua 环境。

### 硬件驱动

| 模块 | 功能 | 依赖 |
|---|---|---|
| lua_driver_gpio | GPIO 读写/中断 | — |
| lua_driver_adc | ADC 采样 | — |
| lua_driver_pcnt | 脉冲计数 / 旋转编码器 | — |
| lua_driver_mcpwm | PWM 信号（最多 12 通道） | — |
| lua_driver_i2c | I2C 总线扫描/读写 | Kconfig 启用 |
| lua_driver_uart | UART 串口收发 | — |
| lua_driver_rmt | RMT 红外收发 | — |
| lua_driver_touch | 电容触摸传感 | Kconfig 启用 |

### 高级功能模块

| 模块 | 功能 |
|---|---|
| lua_module_display | 显示屏（像素/图形/文字） |
| lua_module_lvgl | LVGL 图形界面（对象/风格/布局/事件/字体） |
| lua_module_lcd | LCD 控制器绑定 |
| lua_module_camera | 摄像头捕获 |
| lua_module_audio | 音频播放/录音/编解码 |
| lua_module_ble | BLE GAP/GATTS/SMP |
| lua_module_ble_hid | 蓝牙 HID 设备 |
| lua_module_button | 按键事件 |
| lua_module_knob | 旋钮事件 |
| lua_module_json | JSON 编解码 |
| lua_module_image | 图像缩放/格式转换 |
| lua_module_vision | ESP-DET 物体检测/运动检测 |
| lua_module_storage | 持久化存储读写 |
| lua_module_system | 系统时间/内存/网络状态 |
| lua_module_delay | 延时/定时 |
| lua_module_thread | 异步任务/同步原语 |
| lua_module_event_publisher | Lua 内发布事件到事件路由 |
| lua_module_call_capability | Lua 调用 Agent 能力（发送消息、联网搜索等） |
| lua_module_http_server | 本地 HTTP 服务 |
| lua_module_board_manager | 板级管理信息 |
| lua_module_sci | 串口外设集成 |
| lua_module_imu | IMU 传感器（MPU6050） |
| lua_module_ir | 红外学习/回放 |
| lua_module_environmental_sensor | 环境传感器 |
| lua_module_fuel_gauge | 电量计 |
| lua_module_lcd_touch | LCD 触摸屏 |
| lua_module_led_strip | LED 灯带控制 |
| lua_module_magnetometer | 磁力计 |

---

## 共享组件：`components/common/`

| 路径 | 职责 | 调试关注点 |
|---|---|---|
| app_claw/ | 应用启动与装配 | `app_claw_start` 调用顺序、CLI 命令表、能力/Lua 注册 |
| app_claw/app_capabilities.c | **能力注册表** | 新能力/调试能力有无注册 |
| app_claw/app_lua_modules.c | **Lua 模块注册表** | 新 Lua 模块有无注册 |
| wifi_manager/ | Wi-Fi 连接与网络配置 | WiFi 连接失败先看这里 |
| settings/ | 本地设置持久化 | 配置读写异常 |
| captive_dns/ | Captive DNS（SoftAP 配网） | |
| http_reuse/ | HTTP 复用基础 | |
| display_arbiter/ | 显示所有权仲裁 | 多任务抢显示 |
| emote/ | 表情显示与网络状态联动 | |
| esp_painter/ | 轻量绘图库 | |
| esp_video/ | 视频处理 | |
| lua_module_builder/ | 构建期同步 Lua 模块文档/测试到 SYSTEM 镜像 | 改了 Lua 文档不生效时 |
| skill_builder/ | 构建期同步组件 skills/ 到 SYSTEM 镜像 | 改了 skill 不生效时 |
| mcp_mdns/ | MCP mDNS 发现 | |
| skill_builder/skills/skill_creator/ | skill_creator 内置技能 | |

---

## 运行时数据流

```
事件源（IM 消息 / 调度器触发 / Lua 发布 / CLI 命令 / HTTP API）
        │
        ▼
┌─────────────────────────────────────────────────────────┐
│  claw_event_router                                       │
│  读取 DATA/router_rules/router_rules.json                │
│  匹配事件 → 执行动作                                      │
│  动作类型：call_capability / run_script / run_agent       │
│           / send_msg / emit_event / drop                  │
└──────────────────────┬──────────────────────────────────┘
                       ▼
┌─────────────────────────────────────────────────────────┐
│  claw_core (Agent 主循环)                                │
│                                                         │
│  ① claw_core_context.c                                  │
│     拼接 memory + session history + skills + provider    │
│                                                         │
│  ② claw_core_llm.c                                      │
│     调用 LLM 后端 → 得到 tool_calls 或 text 响应           │
│                                                         │
│  ③ claw_core_agent_loop.c                               │
│     处理 tool_calls → 经 claw_cap 分发到各能力             │
│     执行能力 → LLM 二次推理 → 循环直到完成                  │
│                                                         │
│  ④ claw_core_context_persist.c                           │
│     持久化本轮上下文                                      │
│                                                         │
│  ⑤ 返回响应                                             │
│     通过 IM binding / 本地通道 / Web 通道发出               │
└─────────────────────────────────────────────────────────┘
```

### 调试断点常用位置

| 现象 | 定位文件 |
|---|---|
| 事件没有触发 | `components/claw_modules/claw_event_router/src/claw_event_router.c` |
| LLM 无响应/调用失败 | `components/claw_modules/claw_core/src/claw_core_llm.c` |
| Agent 不执行 tool | `claw_core_agent_loop.c` + `claw_cap.c` |
| 文件路径错误 | `claw_paths.h` / `claw_paths.c` |
| 技能/路由规则不生效 | `components/claw_modules/claw_skill/src/claw_skill.c` |
| 记忆丢失/不准确 | `components/claw_modules/claw_memory/src/` |
| WiFi 连接不上 | `components/common/wifi_manager/` |
| HTTP 配置页打不开 | `application/edge_agent/components/http_server/` |

---

## 运行时文件系统分层（关键）

```
/system                          ← 只读（固件烧录时生成）
  /skills/                           固件内置技能
  /scripts/builtin/lib/              内置 Lua 库
  /.recovery/                        恢复默认种子
    memory/identity.md
    memory/soul.md
    memory/user.md
    router_rules/router_rules.json
    scheduler/schedules.json

DATA 根（运行中选择）              ← 可读写
  = /fatfs （Flash FATFS 分区）或 SD 卡挂载点（有 SD 卡时优先）

  /skills/                           用户安装/修改的技能（与 /system/skills 同 id 时覆盖）
  /sessions/                         会话历史
  /memory/                           长期记忆（records, index, digest）
  /router_rules/router_rules.json    路由规则
  /scheduler/                        调度任务
  /scripts/                          Lua 自定义脚本
  /static/                           静态资源
  /inbox/                            IM 附件
```

> **铁律**：
> - C 代码：使用 `claw_paths_join(CLAW_PATH_DATA, ...)`，不要硬编码 `/fatfs`
> - Lua 代码：使用 `storage.get_root_dir()` + `storage.join_path(...)`，不要硬写 `/fatfs`
> - SYSTEM 路径同理使用 `claw_paths_join(CLAW_PATH_SYSTEM, ...)`

---

## 构建/调试入口速查

| 任务 | 命令/位置 |
|---|---|
| 编译 | `cd application/edge_agent && idf.py build` |
| 烧录并监控串口 | `idf.py flash monitor` |
| 生成板子配置 | `idf.py bmgr -c ./boards -b esp32_S3_DevKitC_1` |
| 清理并重编 | `idf.py fullclean && idf.py build` |
| 查看日志 TAG | `app` / `claw_core` / `claw_router` / `claw_cap` / `claw_mem` / `wifi` |
| 修改日志级别 | `application/edge_agent/main/Kconfig.projbuild` + `idf.py menuconfig` |
| 修改默认路由规则 | `application/edge_agent/fatfs_image/system/.recovery/router_rules/router_rules.json` |
| 修改默认调度任务 | `application/edge_agent/fatfs_image/system/.recovery/scheduler/schedules.json` |
| 修改默认记忆种子 | `application/edge_agent/fatfs_image/system/.recovery/memory/` |
| 出厂预置技能 | `application/edge_agent/fatfs_image/storage/skills/` |
| 配置持久化 | `application/edge_agent/components/app_config/` |
| 分区表 | `application/edge_agent/partitions_16MB.csv` |

---

## 相关文档

| 文档 | 路径 |
|---|---|
| 架构约束 | `.agents/design.md` |
| 常见陷阱 | `.agents/gotchas.md` |
| 技能开发规范 | `.agents/spec/claw-skill-spec.md` |
| Lua 模块开发规范 | `.agents/spec/lua-module-spec.md` |
| 组件单测 | `components/claw_modules/*/test_apps/` |
| Lua 模块测试 | `components/lua_modules/<mod>/test/*.lua` |