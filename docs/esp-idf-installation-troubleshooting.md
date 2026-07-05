# ESP-IDF 安装与构建排障记录

本文记录从零安装 ESP-IDF v5.5.4 到首次 `menuconfig`/`build` 成功过程中遇到的所有问题及解决方案，供后续换机或重装时参考。

> 日常激活和操作请参考 [Windows 下激活 ESP-IDF 并配置 ESP-Claw](windows-esp-idf-operation-guide.md)。

## 环境背景

| 项目 | 值 |
|------|------|
| 操作系统 | Windows 11 |
| ESP-IDF 版本 | v5.5.4（本机同时存在 v6.0.1） |
| 安装路径 | `C:\esp\v5.5.4\esp-idf` |
| 工具链路径 | `C:\Espressif` |
| 系统 Python | `C:\Users\<用户名>\AppData\Local\Programs\Python\Python313\python.exe` |
| 开发板 | 立创·实战派 ESP32-S3（LCKFB） |
| 芯片 | ESP32-S3 |

## 1. eim 安装时极狐 GitLab 反复弹认证窗口

### 现象

执行 `eim install -i v5.5.4` 时，Git Credential Manager 反复弹出极狐（jihulab.com）的账号密码输入框，填了密码也不行。报错：

```text
2026-06-29 23:21:32 - WARN - Attempt 1 failed: "Failed to prepare fetch: An IO error occurred when talking to the server", retrying in 500ms
```

### 原因

极狐的 ESP 镜像是公开仓库，不需要登录。弹窗和 IO 报错的真正原因是**网络连接 jihulab.com 失败**，GCM 误判为认证问题才弹窗。

### 解决方案

#### 方案 A：关闭 GCM 对 jihulab.com 的弹窗

```powershell
git config --global --unset credential.helper
git config --global credential.helper manager
git config --global credential."https://jihulab.com".provider generic
```

然后重新运行 `eim install -i v5.5.4`。

#### 方案 B：换用 GitHub 源

```powershell
$env:IDF_GITHUB_ASSETS = "dl.espressif.com"
eim install -i v5.5.4 --espressif
```

#### 方案 C：手动克隆（最稳）

```powershell
git config --global credential.helper ""
cd C:\esp
git clone -b v5.5.4 --recursive https://github.com/espressif/esp-idf.git
eim install -t v5.5.4
```

## 2. `dl.espressif.com` 下载失败

### 现象

`eim install` 从 `dl.espressif.com` 下载工具链时超时或失败。

### 原因

`dl.espressif.com` 是乐鑫官方海外文件服务器，存放工具链、Python 环境等。国内连接不稳定。

### 解决方案

#### 方案 A：换国内镜像

```powershell
$env:IDF_GITHUB_ASSETS = "dl.espressif.cn"
eim install -i v5.5.4
```

#### 方案 B：离线安装包（最稳）

1. 打开国内镜像：`https://dl.espressif.cn/dl/esp-idf/`
2. 下载对应版本的 Windows 离线安装包
3. 双击运行，一路下一步

离线包已内置所有工具链和子模块，不需要联网下载。

## 3. `install.ps1` 报错虚拟环境冲突

### 现象

```text
Setting up Python environment
ERROR: This script was called from a virtual environment, can not create a virtual environment again
```

### 原因

当前 PowerShell 的 `python` 命令指向某个虚拟环境（如 hermes-agent、其他项目的 venv），ESP-IDF 安装脚本检测到后拒绝运行。

确认方法：

```powershell
python -c "import sys; print(sys.executable); print(sys.prefix); print(sys.base_prefix)"
```

如果 `sys.prefix` 和 `sys.base_prefix` 不一致，说明当前处于虚拟环境。

### 解决方案

```powershell
# 清除虚拟环境变量
$env:VIRTUAL_ENV = $null
$env:IDF_PATH = "C:\esp\v5.5.4\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"

# 重新运行安装
cd C:\esp\v5.5.4\esp-idf
.\install.ps1
```

如果当前终端无法清除虚拟环境（PATH 已被污染），关闭终端、重新打开一个新的 PowerShell 窗口。

## 4. `export.ps1` 报错 `espidf.constraints.v5.5.txt doesn't exist`

### 现象

```text
ERROR: C:\Espressif\espidf.constraints.v5.5.txt doesn't exist. Perhaps you've forgotten to run the install scripts.
ERROR: Activation script failed
```

### 原因

ESP-IDF v5.5.4 的工具链已安装，但 Python 环境未完成初始化（`install.ps1` 中途因虚拟环境冲突失败），约束文件未生成。本机同时安装 v6.0.1 时更容易出现。

### 解决方案

#### 步骤 1：手动创建 Python 环境

```powershell
$env:VIRTUAL_ENV = $null

# 用系统 Python 创建 venv
& "C:\Users\<用户名>\AppData\Local\Programs\Python\Python313\python.exe" -m venv "C:\Espressif\python_env\idf5.5_py3.13_env"

# 激活并安装核心依赖
& "C:\Espressif\python_env\idf5.5_py3.13_env\Scripts\Activate.ps1"
pip install -r "C:\esp\v5.5.4\esp-idf\tools\requirements\requirements.core.txt"
deactivate
```

> 注意：依赖文件路径是 `tools\requirements\requirements.core.txt`，不是根目录的 `requirements.txt`（该文件不存在）。

#### 步骤 2：生成约束文件

```powershell
$env:VIRTUAL_ENV = $null
$env:IDF_PATH = "C:\esp\v5.5.4\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"

& "C:\Users\<用户名>\AppData\Local\Programs\Python\Python313\python.exe" "C:\esp\v5.5.4\esp-idf\tools\idf_tools.py" install-python-env
```

#### 步骤 3：重新激活

```powershell
. 'C:\esp\v5.5.4\esp-idf\export.ps1'
idf.py --version
```

输出 `ESP-IDF v5.5.4` 即成功。

## 5. `idf.py menuconfig` 卡住（Git 子模块下载）

### 现象

执行 `idf.py menuconfig` 或 `idf.py build` 时看似卡住，终端显示从 jihulab.com 克隆各种子模块（openthread、protobuf-c、unity 等），无进度反馈。

### 原因

首次运行时 ESP-IDF 自动初始化所有 Git 子模块。子模块很多，网络克隆需要时间，看起来像卡住。

### 解决方案

中断当前命令，手动带进度拉取：

```powershell
cd C:\esp\v5.5.4\esp-idf
git submodule update --init --recursive --progress
```

`--progress` 参数能显示每个子模块的下载进度。

## 6. Git 子模块克隆失败：`Unable to find current revision`

### 现象

```text
fatal: Unable to find current revision in submodule path 'components/json/cJSON'
```

### 原因

ESP-IDF 的 `.gitmodules` 配置了子模块 URL，但 `.git/config` 里记录的 URL 是安装时从镜像生成的。当镜像 URL 替换规则有误时，子模块 URL 会指向错误地址。

### 排查

```powershell
# 查看全局 URL 替换规则
git config --global --get-regexp url

# 查看本地仓库的子模块 URL
git config --local --get-regexp submodule
```

如果 cJSON 的 URL 是 `https://jihulab.com/DaveGamble/cJSON.git`（缺少 `esp-mirror` 前缀），就是错误的。

### 解决方案

#### 步骤 1：清除错误的镜像替换规则

```powershell
cd C:\esp\v5.5.4\esp-idf

# 清除全局镜像规则
git config --global --unset-all url."https://jihulab.com/esp-mirror/".insteadOf
git config --global --unset-all url."https://jihulab.com/esp-mirror/espressif/".insteadOf

# 清除本地仓库的镜像规则
git config --local --unset-all url."https://jihulab.com/esp-mirror/".insteadOf 2>$null
git config --local --unset-all url."https://jihulab.com/esp-mirror/espressif/".insteadOf 2>$null
```

#### 步骤 2：同步子模块 URL

```powershell
git submodule sync
```

这一步把 `.gitmodules` 里的原始 URL 重新写回 `.git/config`，覆盖之前残留的错误地址。

#### 步骤 3：删除并重新拉取失败的子模块

```powershell
Remove-Item -Recurse -Force components\json\cJSON -ErrorAction SilentlyContinue
git submodule update --init --progress components/json/cJSON
```

#### 步骤 4：如果 GitHub 直连超时

```powershell
Remove-Item -Recurse -Force components\json\cJSON -ErrorAction SilentlyContinue

# 通过加速代理克隆
git clone https://ghfast.top/https://github.com/DaveGamble/cJSON.git components\json\cJSON

# 切到 ESP-IDF 需要的 commit
cd components\json\cJSON
git checkout c859b25da02955fef659d658b8f324b5cde87be3
cd C:\esp\v5.5.4\esp-idf
```

## 7. Git 镜像替换规则导致非乐鑫仓库 404

### 现象

```text
remote: The project you were looking for could not be found or you don't have permission to view it.
fatal: repository 'https://jihulab.com/DaveGamble/cJSON.git/' not found
```

### 原因

之前配置的 Git 镜像替换规则把**所有** GitHub 地址都替换成了极狐，但 cJSON 不是乐鑫的仓库，极狐上没有 `DaveGamble/cJSON`。

错误规则（太宽泛）：

```powershell
# 错误：替换了所有 github.com
git config --global url."https://jihulab.com/esp-mirror/".insteadOf "https://github.com/"
```

### 解决方案

只替换乐鑫（espressif）组织下的仓库：

```powershell
# 先清除错误的全局规则
git config --global --unset-all url."https://jihulab.com/esp-mirror/".insteadOf

# 只替换 espressif 组织
git config --global url."https://jihulab.com/esp-mirror/espressif/".insteadOf "https://github.com/espressif/"
```

这样 `espressif/xxx` 的仓库走极狐镜像，其他仓库（如 `DaveGamble/cJSON`）走原始地址。

> 注意：即使改了全局配置，本地 `.git/config` 里已记录的子模块 URL 不会自动更新。必须执行 `git submodule sync` 同步。

## 8. `idf.py build` 报错 `Missing esp-mqtt submodule`

### 现象

```text
CMake Error at C:/esp/v5.5.4/esp-idf/components/mqtt/CMakeLists.txt:3 (message):
  Missing esp-mqtt submodule. Please run 'git submodule update --init --recursive' in ESP-IDF directory to fix this.
```

同时有多个警告：`lwip`、`mbedtls`、`mqtt`、`openthread`、`protobuf-c`、`unity` 子模块 out of date。

### 原因

子模块没有全部拉取完成。之前的 `git submodule update` 可能中途失败。

### 解决方案

```powershell
cd C:\esp\v5.5.4\esp-idf
git submodule update --init --recursive --progress
```

确认无报错后验证：

```powershell
git submodule status
```

每个子模块前面不能有 `-` 号（表示未初始化）。

然后清理重新构建：

```powershell
cd D:\code\espclaw\esp-claw\application\edge_agent
idf.py fullclean
idf.py bmgr -c .\boards -b lckfb_szpi_esp32s3
idf.py build
```

## 9. 多版本 ESP-IDF 共存冲突

### 现象

本机同时安装 v5.5.4 和 v6.0.1 时，切换版本出现：

- `export.ps1` 输出 `warning: IDF_PATH is changed from 'C:\esp\v6.0.1\esp-idf' to 'C:\esp\v5.5.4\esp-idf'`
- Python 环境路径仍指向 `idf6.0_py3.13_env`
- `espidf.constraints.v5.5.txt` 不存在，但 `espidf.constraints.v6.0.txt` 存在

### 解决方案

每次切换版本时重新设置环境变量并运行该版本的安装脚本：

```powershell
$env:VIRTUAL_ENV = $null
$env:IDF_PATH = "C:\esp\v5.5.4\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"

cd C:\esp\v5.5.4\esp-idf
.\install.ps1

. 'C:\esp\v5.5.4\esp-idf\export.ps1'
idf.py --version
```

> 两个版本的 Python 环境目录不同（`idf5.5_py3.13_env` 和 `idf6.0_py3.13_env`），可以共存。但每次切换后，`esp-bmgr-assist` 需要在新环境中重新安装。

## 10. 验证安装成功的完整检查清单

```powershell
# 1. 清除可能的虚拟环境干扰
$env:VIRTUAL_ENV = $null
$env:IDF_PATH = "C:\esp\v5.5.4\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"

# 2. 激活 ESP-IDF
. 'C:\esp\v5.5.4\esp-idf\export.ps1'

# 3. 验证版本
idf.py --version
# 期望输出: ESP-IDF v5.5.4

# 4. 验证 Python 环境
python -c "import sys; print(sys.executable)"
# 期望输出包含: idf5.5_py3.13_env

# 5. 验证子模块完整
cd C:\esp\v5.5.4\esp-idf
git submodule status
# 每行前面不能有 - 号

# 6. 验证约束文件
Test-Path "C:\Espressif\espidf.constraints.v5.5.txt"
# 期望输出: True

# 7. 进入项目编译
cd D:\code\espclaw\esp-claw\application\edge_agent
python -m pip install --upgrade esp-bmgr-assist
idf.py bmgr -c .\boards -b lckfb_szpi_esp32s3
idf.py menuconfig   # 按 Q 退出，选 Yes 保存
idf.py build
# 期望输出: Project build complete
```

## 11. 问题速查表

| 现象 | 根因 | 关键命令 |
|------|------|---------|
| eim 安装时极狐反复弹密码 | 网络连不上 jihulab.com，GCM 误判 | `git config --global credential."https://jihulab.com".provider generic` |
| dl.espressif.com 下载失败 | 海外服务器国内不稳定 | `$env:IDF_GITHUB_ASSETS="dl.espressif.cn"` |
| install.ps1 报虚拟环境错误 | hermes-agent 等 venv 污染 | `$env:VIRTUAL_ENV = $null` |
| constraints 文件不存在 | install.ps1 中途失败 | 手动创建 venv + `idf_tools.py install-python-env` |
| menuconfig 看似卡住 | 首次自动拉子模块无进度 | `git submodule update --init --recursive --progress` |
| cJSON 子模块找不到 revision | .git/config 里 URL 错误 | `git submodule sync` + 重新拉取 |
| 极狐报仓库 not found | 镜像规则替换了非乐鑫仓库 | 只替换 `espressif/` 组织 |
| build 报 Missing submodule | 子模块没拉完 | `git submodule update --init --recursive` |
| 版本切换后环境错乱 | v5.5.4 和 v6.0.1 环境混用 | 重新 `install.ps1` + `export.ps1` |
| build 报 CreateProcess 参数错误 | Windows 命令行超 32KB 限制，include 路径过多 | CMakeLists.txt 启用 `CMAKE_NINJA_FORCE_RESPONSE_FILE` |
| 桌面工具报 Python 环境不匹配 | 两种激活方式绑定了不同的 Python venv | 统一用一种激活方式，清理 build 目录后重新构建 |
| fullclean 报 managed_components hash 不匹配 | 组件文件被工具/手动改动，hash 校验失败 | 删除 `managed_components`（或被改组件）后重新 build，连带删 `build` 目录 |

## 12. Git 镜像配置最佳实践

国内开发环境下，推荐只对乐鑫仓库配置极狐镜像，其他仓库走原始地址或 GitHub 加速代理：

```powershell
# 只替换 espressif 组织的仓库
git config --global url."https://jihulab.com/esp-mirror/espressif/".insteadOf "https://github.com/espressif/"

# 如果需要其他第三方仓库的加速，用 ghfast 代理（按需配置，不要全局替换）
# git clone https://ghfast.top/https://github.com/DaveGamble/cJSON.git
```

> **关键原则**：镜像替换规则要精确到组织/用户级别，不要用宽泛的 `https://github.com/` 替换，否则非乐鑫仓库会 404。

## 13. `idf.py build` 报错 `CreateProcess: The parameter is incorrect`

### 现象

执行 `idf.py build` 时，编译到 `app_fs.c` 等源文件失败：

```text
ninja: fatal: CreateProcess: The parameter is incorrect.
 (is the command line too long?)
ninja failed with exit code 1
```

查看 `build/log/idf_py_stdout_output_*.log` 中的完整命令行，可见单个编译命令长达数十万字符，包含数百个 `-I` 头文件搜索路径。

### 原因

Windows 的 `CreateProcess` API 对命令行长度有约 32,768 字符的限制。ESP-Claw 项目包含大量 ESP-IDF 组件和 managed_components（esp-dsp、NimBLE、LVGL 等），每个组件都贡献多个 include 路径，且项目路径本身较长（`D:/code/espclaw/esp-claw/application/edge_agent/`），导致单个编译命令行远超限制。

CMake 在使用 Ninja 生成器时，默认会根据编译器是否支持响应文件（response file）来决定是否将 include 路径写入 `@file`。但启用 ccache 作为编译器启动器（`CCACHE_ENABLE=1`）后，CMake 可能无法正确检测编译器的响应文件支持能力，导致 include 路径仍然内联在命令行上。

### 解决方案

在 `application/edge_agent/CMakeLists.txt` 顶部（`include` 任何 ESP-IDF CMake 模块之前）强制启用响应文件：

```cmake
cmake_minimum_required(VERSION 3.16)

# 强制 CMake 将 include 路径和对象列表写入响应文件（@file）。
# Windows 下 CreateProcess 命令行限制约 32KB，本项目累积的数百个
# -I 头文件路径极易超限，导致：
#   ninja: fatal: CreateProcess: The parameter is incorrect.
if(CMAKE_HOST_WIN32)
    set(CMAKE_C_USE_RESPONSE_FILE_FOR_INCLUDES   ON)
    set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_INCLUDES ON)
    set(CMAKE_C_USE_RESPONSE_FILE_FOR_OBJECTS    ON)
    set(CMAKE_CXX_USE_RESPONSE_FILE_FOR_OBJECTS  ON)
    set(CMAKE_NINJA_FORCE_RESPONSE_FILE          ON)
endif()

include("${CMAKE_SOURCE_DIR}/tools/cmake/esp_idf_patch.cmake")
```

修改后必须完全清理重新构建：

```powershell
cd D:\code\espclaw\esp-claw\application\edge_agent
idf.py fullclean
idf.py build
```

### 验证

构建日志中编译命令应变为类似：

```text
xtensa-esp32s3-elf-gcc.exe @esp-idf/main/CMakeFiles/__idf_main.dir/includes_C.rsp ...
```

`@...rsp` 表示 include 路径已写入响应文件，不再内联在命令行上。最终输出 `Project build complete` 即成功。

### 补充：ccache 与响应文件

ccache 与响应文件机制兼容，可以同时启用。如果修改 CMakeLists.txt 后仍报错，尝试在构建时显式关闭 ccache 排查：

```powershell
idf.py -DCCACHE_ENABLE=0 build
```

确认关闭 ccache 后构建成功，再重新启用 ccache 验证是否仍正常。

### 补充：`export.ps1` Python 版本不匹配

如果 `export.ps1` 报错找不到 Python 虚拟环境（如期望 `idf5.5_py3.10_env` 但实际安装的是 `idf5.5_py3.13_env`），可手动设置环境变量绕过：

```powershell
$env:IDF_PATH = "C:\esp\v5.5.4\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"
$env:PATH = "C:\Espressif\python_env\idf5.5_py3.13_env\Scripts;C:\Espressif\tools\cmake\3.30.2\bin;C:\Espressif\tools\ninja\1.12.1;C:\Espressif\tools\ccache\4.12.1\ccache-4.12.1-windows-x86_64;C:\Espressif\tools\xtensa-esp-elf\esp-14.2.0_20260121\xtensa-esp-elf\bin;C:\esp\v5.5.4\esp-idf\tools;$env:PATH"

cd D:\code\espclaw\esp-claw\application\edge_agent
python C:\esp\v5.5.4\esp-idf\tools\idf.py build
```

> 根本修复应检查 `C:\esp\v5.5.4\esp-idf\tools\tools.json` 中的 Python 版本要求，或使用 `idf-env` 工具重新关联正确的 Python 环境。详见本文第 4 节和第 9 节。

## 14. 桌面快捷方式与 `export.ps1` 的 Python 环境冲突

### 现象

用桌面快捷方式 `IDF_v5.5.4_Powershell` 打开 PowerShell 后执行 `idf.py build` 或 `idf.py flash monitor`，报错：

```text
'C:\Espressif\tools\python\v5.5.4\venv\Scripts\python.exe' is currently active in the environment
while the project was configured with
'C:\Espressif\python_env\idf5.5_py3.13_env\Scripts\python.exe'.
Run 'idf.py fullclean' to start again.
```

但用 `export.ps1` 手动激活的终端里编译和烧录都正常。

### 原因

本机存在**两个** ESP-IDF v5.5.4 的 Python 虚拟环境，分别由不同的安装/激活方式创建：

| 激活方式 | Python 虚拟环境路径 |
|---------|-------------------|
| 桌面快捷方式 `IDF_v5.5.4_Powershell` | `C:\Espressif\tools\python\v5.5.4\venv` |
| `export.ps1`（文档第 2 章方法） | `C:\Espressif\python_env\idf5.5_py3.13_env` |

桌面快捷方式调用的启动脚本 `C:\Espressif\tools\Microsoft.v5.5.4.PowerShell_profile.ps1` 第 15 行硬编码了 `IDF_PYTHON_ENV_PATH = "C:\Espressif\tools\python\v5.5.4\venv"`，这是 eim 安装器创建的独立 Python 环境。而 `export.ps1` 按 ESP-IDF 标准方式创建并激活的是 `idf5.5_py3.13_env`。

`build/CMakeCache.txt` 会记录上次构建时用的 Python 路径。如果上一次用 `export.ps1` 构建（记录的是 `idf5.5_py3.13_env`），这次改用桌面快捷方式（激活的是 `v5.5.4\venv`），ESP-IDF 检测到当前 Python 与缓存记录不一致，就拒绝继续。

如果此时执行 `idf.py fullclean` 想清理，`fullclean` 本身也可能因为环境冲突而崩溃（Python traceback），无法正常完成清理。

### 解决方案

**选定一种激活方式后统一使用，不要混用。** 推荐统一用桌面快捷方式，双击即用最方便。

如果要改用桌面快捷方式，需要先彻底清理旧的 build 目录（`fullclean` 可能失效，直接手动删除）：

```powershell
# 在桌面快捷方式打开的 PowerShell 里执行
cd D:\code\espclaw\esp-claw\application\edge_agent

# 手动删除 build 目录（等同于 fullclean，但更可靠）
Remove-Item -Recurse -Force .\build

# 重新生成板配置并构建
idf.py bmgr -c .\boards -b lckfb_szpi_esp32s3
idf.py build
idf.py -p COM6 flash monitor
```

这样 `CMakeCache.txt` 会重新记录为桌面工具的 Python 路径，以后只要一直用桌面快捷方式就不会再冲突。

> 如果 `Remove-Item` 报文件占用错误，关闭所有可能访问 build 目录的进程（IDE、终端、监视器），或用 `.NET` 方法强制删除：
> ```powershell
> [System.IO.Directory]::Delete("D:\code\espclaw\esp-claw\application\edge_agent\build", $true)
> ```

### 预防

- 不要在同一个项目里混用桌面快捷方式和 `export.ps1`
- 如果必须切换激活方式，先删除 `build` 目录再重新构建
- 两种方式的 ESP-IDF 版本和工具链是相同的，区别只在 Python 虚拟环境路径

## 15. `idf.py fullclean` 报错 managed_components 组件 hash 不匹配

### 现象

执行 `idf.py fullclean` 时报错：

```text
ERROR: Some components in the "managed_components" directory were modified on the disk since the last run of the CMake.

espressif__esp_board_manager: Hash of the file "gen_codes/Kconfig.in" in the component in "D:\code\espclaw\esp-claw\application\edge_agent\managed_components\espressif__esp_board_manager" does not match expected hash "d3a2fdbcb66d5cb886b761bcda3721454c0f912e177907e0ab88a88ce72c7d78"

Content of this directory is managed automatically.
If you want to keep the changes, you can move the directory with the component to the "components" folder of the project.
If you want to discard the changes, remove the whole component directory from the "managed_components".
```

`fullclean` 的 `remove_managed_components` 子动作因此失败，无法完成清理。

### 原因

`managed_components` 目录由 ESP-IDF 组件管理器自动维护，每个组件在下载时会记录文件 hash（`.component_hash`、`CHECKSUMS.json`）。如果某个组件的文件被手动修改、被工具脚本改动，或上次下载/解压不完整，hash 校验就会失败，组件管理器拒绝自动清理，以防丢失人为改动。

本例中是 `espressif__esp_board_manager` 组件的 `gen_codes/Kconfig.in` 文件被改动（通常是 board manager 生成代码时自动写入的），与原始下载时的 hash 不一致。

### 解决方案

按报错提示，删除被改动的组件目录（或整个 `managed_components`），让构建时重新下载完整组件：

```powershell
cd D:\code\espclaw\esp-claw\application\edge_agent

# 方案 A：只删除被改动的组件（其他组件保留，构建时只重下这一个）
Remove-Item -Recurse -Force .\managed_components\espressif__esp_board_manager

# 方案 B：删除整个 managed_components（更彻底，构建时重下所有依赖）
Remove-Item -Recurse -Force .\managed_components

# 重新构建，IDF 组件管理器会自动检测缺失并重新下载
idf.py build
```

> 删除 `managed_components` 是安全的，构建时根据 `idf_component.yml` 和 `dependencies.lock` 自动重新下载所有依赖。需要网络连接。

### 连带问题：删除后 build 报目录不包含组件

如果删除 `managed_components`（或其中某个组件）后直接 `idf.py build` 报错：

```text
CMake Error at C:/esp/v5.5.4/esp-idf/tools/cmake/component.cmake:156 (message):
  Directory 'D:/code/espclaw/esp-claw/application/edge_agent/managed_components/espressif__esp_board_manager'
  does not contain a component.
```

原因是 `build` 目录里的 `managed_components_list.temp.cmake` 还残留着对已删除目录的引用，CMake 配置阶段先读取了这个旧清单，但目录已被删除或只剩部分子目录（如只有 `boards/` 没有 `CMakeLists.txt`）。

解决方法是清理 `build` 目录后重新走完整流程：

```powershell
cd D:\code\espclaw\esp-claw\application\edge_agent

# 清理 build 目录（等同 fullclean，但能绕过 hash 校验失败）
Remove-Item -Recurse -Force .\build

# 重新生成板配置并构建
idf.py bmgr -c .\boards -b lckfb_szpi_esp32s3
idf.py build
```

### 预防

- 不要手动修改 `managed_components` 下的文件；如需定制，按报错提示把组件移到项目的 `components/` 目录下覆盖式管理
- 如果 board manager 等工具会自动改写 `managed_components` 里的生成文件，改完后构建前先 `idf.py fullclean`；一旦 `fullclean` 因 hash 失败，直接删 `managed_components` 重下
- 删除 `managed_components` 后如果 build 报旧清单引用错误，连带删除 `build` 目录即可
