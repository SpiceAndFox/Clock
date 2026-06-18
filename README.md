# Clock

一个简洁、现代化的桌面计时工具，支持**正计时**和**倒计时**两种模式，带有系统托盘和全局热键功能。

![Clock Screenshot](imgs/ScreenShot.png)

## 功能特性

- **正计时** — 从零开始累加，记录已用时间
- **倒计时** — 设定时、分、秒，到点自动停止
- **全局热键** — 默认 `Ctrl+Alt+Space`，在任何界面都可开始/暂停计时（热键可自定义）
- **系统托盘** — 关闭窗口时隐藏到托盘，后台不间断运行
- **无边框窗口** — 圆角毛玻璃外观，支持拖拽移动
- **休息提醒** — 倒计时结束时自动停止，适合番茄钟或休息计时
- **设置持久化** — 模式、倒计时时长、热键配置自动保存

## 构建要求

- **Qt** 5.12+（也兼容 Qt 6.x）
- **编译器** 支持 C++11
- **Windows**（全局热键依赖 Win32 API，仅在 Windows 生效）

### 依赖

- `Qt Widgets` — UI
- `Qt Core` / `Qt GUI` — 基础框架
- `User32.lib`（Windows）— 全局热键注册

## 构建

### 使用 Qt Creator

打开 `Clock.pro`，点击「构建」即可。

### 使用命令行

```bash
qmake Clock.pro
make            # Linux/macOS
nmake           # Windows (MSVC)
mingw32-make    # Windows (MinGW)
```

## 使用说明

| 操作 | 方式 |
|------|------|
| 开始/暂停 | 点击 ▶/⏸ 按钮，或按下全局热键（默认 `Ctrl+Alt+Space`） |
| 切换模式 | 点击正计时/倒计时图标按钮 |
| 设定时长 | 倒计时模式下，点击时/分/秒数字直接输入 |
| 重置 | 点击 ↺ 按钮 |
| 隐藏到托盘 | 点击 ✕ 按钮 |
| 完全退出 | 右键托盘图标 →「退出」 |
| 全局热键 | 右键托盘图标 →「热键设置」，或编辑组合键 |

## 技术细节

- 窗口使用 `Qt::FramelessWindowHint` + `WA_TranslucentBackground` 实现圆角无边框
- UI 图标由 `QPainter` 自绘，不依赖外部图标文件
- 全局热键通过 Win32 `RegisterHotKey` API 实现
- 计时精度 200ms 刷新，支持长时间运行
- 设置存储在 `QSettings`（注册表 / 配置文件）

## 项目结构

```
Clock/
├── Clock.pro              # Qt 项目文件
├── main.cpp               # 入口
├── mainwindow.h/.cpp      # 主窗口
├── mainwindow.ui          # UI 布局
├── resources.qrc          # 资源文件
├── Clock_resource.rc      # Windows 资源
├── icons/                 # 应用图标（ico/png）
└── Clock_zh_CN.ts         # 中文翻译
```
