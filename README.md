<h1 align="center">
  <img src="docs/assets/twincursor-logo.png" width="112" height="112" alt="TwinCursor Logo"><br>
  TwinCursor：左右互搏 · 镜像双鼠标
</h1>
<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue?style=flat" alt="MIT License"></a>
  <a href="#快速上手"><img src="https://img.shields.io/badge/version-v2.0.0-0284c7?style=flat" alt="Version v2.0.0"></a>
  <a href="#快速上手"><img src="https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20x64-0078d4?style=flat&amp;logo=windows11&amp;logoColor=white" alt="Windows 10/11 x64"></a>
  <a href="#项目结构"><img src="https://img.shields.io/badge/Core-C%2B%2B20%20%2F%20Win32-e14f3e?style=flat&amp;logo=cplusplus&amp;logoColor=white" alt="C++20 / Win32"></a>
  <a href="#快速上手"><img src="https://img.shields.io/badge/dependencies-zero-6366f1?style=flat" alt="Zero Dependencies"></a>
</p>


<p align="center">
  <strong>简体中文</strong> ·
  <a href="README.en.md">English</a>
</p>

<p align="center">
  <a href="#光标与状态展示">光标展示</a> ·
  <a href="#核心特性">核心特性</a> ·
  <a href="#快速上手">快速上手</a> ·
  <a href="#快捷键一览">快捷键</a> ·
  <a href="#从源码构建与测试">构建与测试</a> ·
  <a href="#项目结构">项目结构</a>
</p>

> 老顽童周伯通被困桃花岛石洞十五年，闲来无事独创了一门绝学——**「双手互搏」（又名「左右互搏术」）**：诀窍在于**“左手画方，右手画圆”**，一心分作二用，左右两手各自施展一套功夫，一人便能抵作两人。

既然我们都有两只手，为什么屏幕上只能有一个鼠标光标？  
**TwinCursor** 是一个面向 Windows 的轻量级、零依赖原生 C++20 工具——它在你的桌面上还原了属于键鼠时代的「左右互搏术」：插上两只鼠标，屏幕上便同时出现**一左一右、镜像对称的两个独立光标**。右手依旧顺手，左手自动把**物理右键映射为主点击（对应右手左键）**，图标水平镜像成 `↗`，两只手各司其职、随心互搏！

- **右手光标（`↖` 天蓝）**：正常键位，左键主点击、右键菜单。
- **左手光标（`↗` 珊瑚）**：水平镜像，**物理右键 = 主点击**、物理左键 = 右键菜单，完美贴合左手食指。
- **独立状态变形**：左手停在文档上化作珊瑚色 `I`，右手滑到窗口边缘同时化作天蓝色 `↔`，绝不出现多余的白色系统光标。

> [!CAUTION]
> 本工具属于**桌面趣味与实验性插件**，通过用户态 `Raw Input` + `WH_MOUSE_LL` + `SendInput` 驱动双光标。<br>
> Windows 桌面与部分应用本身仍围绕“单焦点”交互模型设计，全屏独占游戏或高权限（管理员）窗口可能会绕过或拦截用户态输入。<br>
> 程序自带多重光标自动恢复保险（伴生看门狗 `--watchdog` + 启动自愈 + 应急命令 `--restore`），若遇异常关闭导致系统光标暂时不可见，运行 `TwinCursor.exe --restore` 即可瞬间恢复。

## 光标与状态展示

### 13 种全状态镜像与染色（亮色 / 暗色背景实渲染）

<p align="center">
  <img src="docs/assets/cursor-states.png" alt="TwinCursor 全部 13 种镜像与染色光标状态（亮色与暗色背景）" width="100%">
</p>

### 镜像对称、点击波纹与配色主题

<p align="center">
  <img src="docs/assets/cursor-ripples.png" alt="TwinCursor 双色镜像、点击波纹（实线主点/虚线右键）、纯净经典与霓虹趣味主题" width="90%">
</p>

- **双色镜像**（默认）：天蓝右手 `↖` / 珊瑚左手 `↗`，交叉重叠也能一眼辨认；
- **纯净经典**：黑白高对比镜像双生；
- **霓虹趣味**：青蓝 / 玫红发光轮廓；
- **点击波纹**：实线圆环 = 主点击（右手左键 / **左手右键**），虚线圆环 = 右键菜单，琥珀色 = 拖拽保护提示。

## 核心特性

| 模&#8288;块 | 能&#8288;力 |
| :--- | :--- |
| **双鼠标独立光标** | 基于 Windows `Raw Input`（按硬件 `hDevice` 区分物理鼠标）+ 独立高优先级 `WH_MOUSE_LL` 钩子线程，打开托盘菜单或界面重绘也不卡顿鼠标。 |
| **左手镜像键位** | 左手鼠标**物理右键 → 系统左键（主点击）**、**物理左键 → 系统右键菜单**；可选互换侧键 `X1 ↔ X2`，滚轮“指哪滚哪”。 |
| **13 种状态直接替换** | 常规箭头、文本输入 `I`、链接手型（镜像）、水平/垂直/对角双向缩放、四向移动、十字准星、等待加载、后台忙碌、禁止、向上箭头；**每只手各自记忆状态**，面板内可逐项开关。 |
| **亮色 / 暗色与双语 UI** | 全双缓冲 GDI+ 矢量重绘，无闪烁圆角卡片、胶囊开关与自定义滑块；支持纯 **☀ 亮色 / ☾ 暗色**（联动 Windows 11 DWM 标题栏）与 **中 / EN** 界面实时切换。 |
| **左右速度调节** | 默认关闭加速（纯 `1:1` 线性映射）消除蓝牙与 2.4G 回报率差异；支持独立滑块、`− / +`（`±0.10x`）精细微调、6 档快捷比例预设（`1:1` / `左×0.5` / `左×0.75` / `左×1.25` / `左×1.5` / `左×2.0`），并可选开启**时间归一化指针加速**（按 `counts / ms`）。 |
| **双手同时使用** | 悬停 `SendInput` 自动节流至 ~125Hz（覆盖层全速实时跟随，点击/滚轮/拖拽零延迟）；提供 **自由抢占**（默认，双手同时点按即刻响应并安全释放前一手按键）、**智能排队**、**拖拽保护** 3 种模式。 |
| **安全恢复与防误锁** | 启动默认关闭且自动执行一次 `SPI_SETCURSORS` 自愈；伴生轻量看门狗进程（`--watchdog`）防强杀丢光标；默认允许未绑定设备/触控板跟随右手；热拔插自动释放按键。 |

## 快速上手

1. **安装或便携运行**：从 [Releases](https://github.com/QTH1225/TwinCursor/releases) 下载安装包 **`TwinCursor-2.0.0-Setup.exe`**（无需管理员权限，支持桌面/开始菜单快捷方式、开机自启与一键卸载），或下载便携包 `TwinCursor-2.0.0-windows.zip` 解压即用。
2. **绑定左右鼠标**：接入两只鼠标（有线 / 2.4G / 蓝牙均可），点击 **「校准绑定双鼠标」**（或按 `Ctrl + Alt + C`）：
   - 步骤 1/2：晃动或点击你的**右手鼠标**；
   - 步骤 2/2：晃动或点击你的**左手鼠标**。
3. **开启互搏**：绑定会自动写入同目录的 `twincursor.ini`（只读目录下回退至 `%APPDATA%\TwinCursor\config.ini`），点击右上角 **「开启双鼠标」**（或按 `Ctrl + Alt + M`）即可开始。
4. **只有一只鼠标想尝鲜？** 点击 **「单鼠左手预览」**（或按 `Ctrl + Alt + L`），当前光标立即镜像成右上箭头 `↗`，且物理右键变为主点击。

> **小贴士**
> - 若在 Windows“鼠标设置”里已开启“切换主次按钮”，请先恢复默认，避免双重反转。
> - 如需点击任务管理器等管理员权限窗口，请点「设备与快捷键」页的 **「以管理员重启」**。
> - 若两只物理鼠标硬件 DPI 不同（如游戏 2.4G 鼠标配办公蓝牙鼠标），关闭 **「锁定左右数值相同」**，直接点快捷比例或用 `− / +` 调到顺手即可。

## 快捷键一览

| 快&#8288;捷&#8288;键 | 功&#8288;能 |
| :--- | :--- |
| `Ctrl + Alt + M` | 开启 / 关闭双鼠标镜像模式 |
| `Ctrl + Alt + C` | 开始 2 步左右鼠标设备绑定校准（`Esc` 全局取消） |
| `Ctrl + Alt + S` | 一键互换左右手鼠标角色绑定 |
| `Ctrl + Alt + L` | 开关“单鼠标左手镜像预览”模式 |
| `Ctrl + Alt + Q` | 安全退出并恢复原版 Windows 光标 |

### 应急命令行

```powershell
# 立即恢复原版 Windows 系统光标
.\TwinCursor.exe --restore

# 启动后直接最小化到系统托盘
.\TwinCursor.exe --minimized
```

## 从源码构建与测试

需要 MinGW-W64 工具链（`g++` 与 `windres`，支持 C++20）：

```powershell
# 编译 TwinCursor.exe 并运行核心逻辑单元测试
.\build.ps1

# 打包安装程序 Setup.exe 与便携 ZIP（输出至 dist\）
.\package.ps1
```

当前单元测试（`tests/test_core.cpp`）共 **9005 passed, 0 failed**，覆盖：
- 左手右键↔左键互换与可选侧键 `X1 ↔ X2` 互换；
- 125Hz 蓝牙 vs 1000Hz 2.4G 回报率一致性（纯线性与时间归一化加速）；
- 自由抢占 / 智能排队 / 拖拽保护 3 种双手同时点击仲裁与防卡键；
- 悬停 `SendInput` 节流与点击前像素级精确瞬移；
- 合成事件（`hDevice == NULL`）过滤防自反馈循环；
- 2 步校准去重、设备拔出自动释放、多屏负坐标钳制与绝对坐标往返精度；
- 镜像热点对称性与 13 状态掩码 / 亮暗主题 / 中英语言 INI 配置持久化。

## 项目结构

```text
TwinCursor/
├─ docs/
│  └─ assets/                 README Logo 与光标状态展示图
├─ installer/
│  ├─ setup.cpp               原生 Win32 图形安装/卸载程序（无外部依赖）
│  └─ setup.rc                嵌入程序、LICENSE、Logo 与版本信息
├─ src/
│  ├─ common.h                公共常量、13 种光标状态枚举、配置结构与消息定义
│  ├─ core_logic.h/.cpp       纯状态机核心引擎（键位镜像、时间归一化速度、同时点击仲裁）
│  ├─ config_store.h/.cpp     INI 配置持久化（便携目录优先，回退 %APPDATA%）
│  ├─ device_info.h/.cpp      Raw Input 设备枚举、蓝牙/触控板识别与名称解析
│  ├─ cursor_renderer.h/.cpp  GDI+ 矢量渲染全部 13 种镜像光标、波纹与动态托盘图标
│  ├─ cursor_overlay.h/.cpp   置顶穿透分层覆盖窗口与独立状态记忆
│  ├─ system_cursor.h/.cpp    系统光标隐藏/恢复、13 句柄状态识别与伴生看门狗
│  ├─ input_thread.h/.cpp     独立高优先级 Raw Input + WH_MOUSE_LL 输入线程
│  ├─ ui_window.h/.cpp        全双缓冲 GDI+ 亮/暗双主题 3 页控制面板与托盘菜单
│  ├─ twincursor.ico          多尺寸 Windows 应用图标（16–256px）
│  ├─ app.manifest            Per-Monitor V2 DPI 与 Common Controls v6 清单
│  ├─ resource.rc             资源脚本
│  └─ main.cpp                程序入口、单实例互斥、--restore 与 --watchdog 分发
├─ tests/
│  └─ test_core.cpp           核心逻辑单元测试
├─ build.ps1                  一键构建与测试脚本
├─ package.ps1                打包 Setup 安装程序与便携 ZIP
├─ .gitignore
├─ LICENSE                    MIT 许可证
├─ README.md                  简体中文说明
└─ README.en.md               English Documentation
```

## 许可证

Copyright (c) 2026 QTH1225.

本项目采用 [MIT License](LICENSE) 开源许可证。
