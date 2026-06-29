# Windows 下激活 ESP-IDF 并配置 ESP-Claw

本文介绍如何在 Windows PowerShell 中激活 ESP-IDF 环境、安装 ESP Board Manager 辅助工具、选择开发板并构建 ESP-Claw。

## 1. 环境要求

ESP-Claw 当前推荐使用 ESP-IDF v5.5.4。

不要同时激活普通 Python `venv` 和另一版本的 ESP-IDF Python 环境，否则可能出现以下问题：

- `IDF_PATH` 指向一个 ESP-IDF 版本，但 `python.exe` 来自另一个版本。
- `idf.py bmgr` 能运行，却无法识别 `-c`、`-l` 或 `-b`。
- Python 组件、编译工具链与 ESP-IDF 版本不匹配。

建议打开一个新的 PowerShell 窗口，再执行本文中的激活命令。

## 2. 激活 ESP-IDF

假设 ESP-IDF v5.5.4 安装在：

```text
C:\esp\v5.5.4\esp-idf
```

在 PowerShell 中执行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
. 'C:\esp\v5.5.4\esp-idf\export.ps1'
```

开头的点和空格不能省略：

```text
. '<ESP-IDF目录>\export.ps1'
```

如果使用本机已安装的 ESP-IDF v6.0.1，可以执行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
. 'C:\esp\v6.0.1\esp-idf\export.ps1'
```

> ESP-IDF v6.0.1 可以用于兼容性测试，但本项目文档指定的版本是 v5.5.4。遇到组件或构建兼容问题时，应改用 v5.5.4。

每次打开新的 PowerShell 窗口，都需要重新执行 `export.ps1`。

## 3. 检查环境是否正确

执行：

```powershell
idf.py --version
$env:IDF_PATH
python -c "import sys; print(sys.executable)"
```

检查结果应满足：

- `idf.py --version` 显示预期的 ESP-IDF 版本。
- `IDF_PATH` 指向同一版本的 ESP-IDF 目录。
- Python 路径位于该 ESP-IDF 对应的 Python 环境中。

还可以检查实际调用的命令：

```powershell
Get-Command idf.py
Get-Command python
```

如果版本或路径互相不一致，关闭当前终端，重新打开 PowerShell，并且只激活一个 ESP-IDF 环境。

## 4. 安装 ESP Board Manager 辅助工具

激活 ESP-IDF 后，在同一个 PowerShell 窗口中执行：

```powershell
python -m pip install --upgrade esp-bmgr-assist
```

确认安装位置和版本：

```powershell
python -m pip show esp-bmgr-assist
```

`esp-bmgr-assist` 必须安装到当前 ESP-IDF 使用的 Python 环境。切换 ESP-IDF 版本后，需要在新环境中重新安装。

## 5. 进入正确的项目目录

ESP-Claw 的 ESP-IDF 项目和 `boards` 目录位于 `application\edge_agent`，不要在仓库根目录执行 Board Manager 命令。

```powershell
cd D:\code\espclaw\esp-claw\application\edge_agent
```

确认目录：

```powershell
Test-Path .\CMakeLists.txt
Test-Path .\boards
```

两个命令都应返回：

```text
True
```

## 6. 列出支持的开发板

先检查 Board Manager 参数是否正确加载：

```powershell
idf.py bmgr --help
```

然后列出开发板：

```powershell
idf.py bmgr -c .\boards -l
```

正常情况下，帮助信息中会包含 `-c`、`-l` 和 `-b` 等参数。

## 7. 选择开发板

命令格式：

```powershell
idf.py bmgr -c .\boards -b <board_name>
```

例如：

```powershell
idf.py bmgr -c .\boards -b esp32_S3_DevKitC_1
```

Board Manager 会根据所选开发板生成 `components\gen_bmgr_codes`，并设置相应芯片目标。

## 8. 配置和构建

需要修改项目配置时执行：

```powershell
idf.py menuconfig
```

构建固件：

```powershell
idf.py build
```

指定串口烧录：

```powershell
idf.py -p COM5 flash
```

打开串口监视器：

```powershell
idf.py -p COM5 monitor
```

烧录并打开监视器：

```powershell
idf.py -p COM5 flash monitor
```

请根据设备管理器中显示的实际串口修改 `COM5`。

## 9. 常见问题

### `Error: No such option: -c`

典型输出：

```text
Usage: idf.py bmgr [OPTIONS]
Try 'idf.py bmgr --help' for help.

Error: No such option: -c
```

可能原因：

1. 当前 ESP-IDF Python 环境没有安装 `esp-bmgr-assist`。
2. 切换过 ESP-IDF 版本，但没有在新环境中重新安装辅助工具。
3. `IDF_PATH` 与 Python 环境来自不同的 ESP-IDF 版本。
4. 命令是在仓库根目录执行，而不是在 `application\edge_agent` 中执行。

建议按以下顺序恢复：

```powershell
# 关闭旧终端后，在新的 PowerShell 中激活唯一的 IDF 环境
. 'C:\esp\v5.5.4\esp-idf\export.ps1'

# 确认版本和 Python 路径
idf.py --version
$env:IDF_PATH
python -c "import sys; print(sys.executable)"

# 在当前 IDF Python 环境中安装或升级辅助工具
python -m pip install --upgrade esp-bmgr-assist

# 进入 ESP-IDF 项目目录
cd D:\code\espclaw\esp-claw\application\edge_agent

# 重新检查和执行
idf.py bmgr --help
idf.py bmgr -c .\boards -l
```

### PowerShell 禁止运行脚本

如果执行 `export.ps1` 时提示脚本被禁止，只为当前 PowerShell 进程临时放开权限：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
```

关闭终端后该设置自动失效，不会永久修改系统执行策略。

### 激活后仍然显示错误版本

不要继续在已经混用多个环境的终端中修补 `PATH`。关闭终端、重新打开 PowerShell，然后只执行目标版本的 `export.ps1`。

## 10. 推荐的完整操作流程

```powershell
Set-ExecutionPolicy -Scope Process Bypass
. 'C:\esp\v5.5.4\esp-idf\export.ps1'

idf.py --version
python -m pip install --upgrade esp-bmgr-assist

cd D:\code\espclaw\esp-claw\application\edge_agent

idf.py bmgr -c .\boards -l
idf.py bmgr -c .\boards -b esp32_S3_DevKitC_1
idf.py build
```
