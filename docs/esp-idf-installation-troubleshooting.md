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

## 12. Git 镜像配置最佳实践

国内开发环境下，推荐只对乐鑫仓库配置极狐镜像，其他仓库走原始地址或 GitHub 加速代理：

```powershell
# 只替换 espressif 组织的仓库
git config --global url."https://jihulab.com/esp-mirror/espressif/".insteadOf "https://github.com/espressif/"

# 如果需要其他