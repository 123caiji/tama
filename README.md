# 🐈 Tama

> 一只自用的 Windows 桌面猫：**打字与鼠标操作实时反馈** + **数据驱动的皮肤系统** + **DSH 状态联动**。
> 单文件原生实现（757 KB / 零运行时依赖 / 完全离线）。

<p align="center">
  <sub>
    本项目维护者：<a href="https://github.com/123caiji">@123caiji</a> ·
    上游作者：<a href="https://github.com/chanke17">@chanke17</a>（<a href="https://github.com/chanke17/KuroCat">KuroCat</a>，MIT · © 2026 chanke17）
  </sub>
</p>

<p align="center">
  <img src="docs/media/demo-keycaps.gif" width="360" alt="键帽气泡：键名 / 组合键 / 鼠标分色" />
  <img src="docs/media/demo-robin.gif" width="360" alt="知更鸟 · 夜航皮肤" />
  <img src="docs/media/demo-walk.gif" width="360" alt="真实行走：复用悬吊造型 + 步态相位驱动四肢" />
  <img src="docs/media/demo-scruff.gif" width="360" alt="后颈拖拽：悬空摆动 + 尾巴滞后" />
</p>

<p align="center">
  <img alt="platform" src="https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D4?style=flat-square" />
  <img alt="c++" src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square" />
  <img alt="size" src="https://img.shields.io/badge/binary-757%20KB-22c55e?style=flat-square" />
  <img alt="license" src="https://img.shields.io/badge/license-MIT-22c55e?style=flat-square" />
  <img alt="deps" src="https://img.shields.io/badge/runtime-zero%20dependency-818cf8?style=flat-square" />
</p>

---

## ✨ 能力

| | 能力 | 说明 |
|---|---|---|
| ⌨️ | **键帽气泡** | 按键时从键盘上方弹出自绘键帽：圆角 + 软投影 + 顶部高光 + 按下回弹；**组合键合并成一颗宽键帽**（`Ctrl+Shift+A`） |
| 🖱️ | **鼠标分色** | 左键蓝 / 右键红 / 中键琥珀 / 滚轮青绿 + 方向，全部在猫的鼠标道具上方弹出 |
| 🐾 | **猫的反应** | 2.5D 球面转头、瞳孔跟鼠标、打字抖耳、摸头眯眼、闲置打瞌睡 |
| 🚶 | **真实行走** | 行走复用悬吊造型，躯干保持满体量、头部 0.88 微缩下压，由步态相位驱动四肢跨步（见 [docs/WALK-PROPORTION.md](docs/WALK-PROPORTION.md)） |
| 🤖 | **DSH 状态联动 v2** | 读本地状态文件：思考/干活/完成/出错 + 具体工具气泡 + 多会话并行 + 待办提醒 + 睡觉 + 余额六档 + 碎碎念（见 [docs/DSH-STATE-BRIDGE.md](docs/DSH-STATE-BRIDGE.md)） |
| 🧠 | **AI 碎碎念（外部桥）** | 脚本读状态生成一句话写回 `saying`，桌宠开口；未配 Key 或断网自动降级本地模板（见 [docs/AI-BRIDGE.md](docs/AI-BRIDGE.md)） |
| 🎨 | **数据驱动皮肤** | `.kurocat` 是 JSON（颜色 / 曲线分区 / 矢量花纹 / 体型），改数据就换猫；9 款内置 + 可导入 |
| 🪟 | **透明置顶** | 逐像素透明分层窗口（`UpdateLayeredWindow`）+ 智能鼠标穿透 |
| ⚡ | **轻量离线** | 757 KB 单文件、常驻 29–37 MB、零运行时依赖；**无任何出站请求**（实测 0 条 TCP/UDP 连接，见下节实测数据） |

## 📊 实测性能

下面所有数字都是在本机用仓库自带工具采样得到的，命令一并给出，可自行复现（口径：CPU 为**单核百分比**，即 100% = 占满 1 个逻辑核；内存为工作集 WorkingSetSize）。

```bat
tools\perf.exe tama.exe 8
:: 输出：pid=... cpu_one_core=...% rss=...MB private=...MB
:: 实现：CreateToolhelp32Snapshot 取 PID → 两次 GetProcessTimes 差值算 CPU → GetProcessMemoryInfo 取内存
```

采样环境：13th Gen Intel Core i7-1360P（16 逻辑核）/ Windows 11 Build 26300 / 显示缩放 124% / 正式版 `dist\tama.exe`。

| 指标 | 实测值 | 测量方式 |
|---|---|---|
| 单文件体积 | **775,168 B（757 KB）** | `dir dist\tama.exe` |
| 启动到可交互 | **0.435 / 0.453 / 0.474 / 0.478 s**（4 次） | `CreateProcess` → 窗口首次上屏 |
| 常驻内存 | 静置 **35.8–37.2 MB**；行走 **28.8–29.2 MB** | `perf.exe` 采样 8 s |
| CPU · 无输入静置 | **5.5%–5.9%**（单核） | 位置静止 + 无任何输入，采样 8 s |
| CPU · 持续动画/交互 | **17.7%–32.6%**，偶发 46%–54% | 同上，采样期含行走/键帽动画 |
| 出站网络连接 | **0 条** TCP / UDP | `netstat -ano` 按 PID 过滤 |
| 运行时依赖 | 仅系统 DLL（`USER32/GDI32/SHELL32/WINMM/gdiplus` 等） | 导入表 |

帧率按状态自适应（`windows/src/main.cpp` 的帧间隔策略）：**活跃 60 Hz、空闲 20 Hz、睡眠 10 Hz、隐藏 4 Hz**——空闲降帧是 CPU 占用下降的主因。

关于波动的说明（不粉饰）：CPU 百分比对机器负载和采样窗口非常敏感，同一个 exe 在同一台机器上不同时刻可以从 **17.7% 量到 53.9%**，因此上表给的是区间而非单点；体积、内存、启动耗时、出站连接数是稳定量，可直接比对。

## 🎨 皮肤（9 款）

| 文件 | 名称 | 特点 |
|---|---|---|
| `black.kurocat` | 经典小黑猫 | 原版黑猫，荧光黄绿瞳 |
| `shorthair.kurocat` | 美短 | 银虎斑加白 + 平顶白额纹 |
| `orangeWhite.kurocat` | 橘白猫 | 橘头顶 + 白胸白手套 |
| `siamese.kurocat` | 挖煤暹罗猫 | 暖燕麦奶白 + 焦糖面罩 + 宝石蓝瞳 |
| `ragdoll.kurocat` | 暖奶茶布偶猫 | 奶油底 + 深色重点色 + 蓝眼 |
| `calico.kurocat` | 三花猫 | 白底 + 橘 / 黑斑块分区 |
| `cow.kurocat` | 奶牛猫 | 黑白燕尾服 + 白手套 + 门脸白条 |
| `robin.kurocat` | 知更鸟 · 夜航 | 夜蓝渐变底 + 暖橙胸羽分区 + 冠部暗色 + 尾羽浅带 + 琥珀瞳（分层着色） |
| `stage.kurocat` | 舞台夜色猫 | 深紫夜底 + 霓虹蓝粉尾纹 |

> 换肤：右键小猫 →「猫咪皮肤」；或把 `.kurocat` 拖进「换装间」。格式规范见 [docs/skin-format.md](docs/skin-format.md)。

## 🚀 快速开始

```bat
:: 需要 MinGW g++（或 MSVC）
build.cmd     :: 产出 dist\\tama.exe + dist\\skins\\
run.cmd       :: 启动（先结束旧实例）
```

## 🤖 DSH 状态联动

Tama 每 150ms 读一次本地状态文件，不联网、不需要插件也能用：

```json
// %APPDATA%\\Tama\\state.json  （或 exe 同目录 state.json）
{ "state": "working", "tool": "Edit", "detail": "main.cpp" }
```

v2 协议在 v1 之上**纯兼容**扩展，全部字段可选：

| 字段 | 作用 |
|---|---|
| `state` | 思考 / 干活 / 完成 / 出错（老写法，行为不变） |
| `tool` + `detail` | 气泡说具体在干什么，如 `Edit` + `main.cpp` |
| `sessions[]` | 多会话并行，活跃 ≥2 时进入并行档并显示 `3×` |
| `todos[]` | 待办到期提醒，临期与逾期≥1 天两种表现 |
| `sleep` | 睡觉（侧躺闭眼，改回即醒） |
| `balance.tier` | 余额六档：金袋叮当 → 分文不剩 |
| `saying` | 碎碎念一句话（人设/记忆留在外部，Tama 只展示） |

写这个文件的一方可以是任何东西：DSH 插件、脚本、CI 任务、LLM 碎碎念脚本。协议与 30+ 工具接入映射见 [docs/DSH-STATE-BRIDGE.md](docs/DSH-STATE-BRIDGE.md)，融合路线见 [docs/FUSION-ROADMAP.md](docs/FUSION-ROADMAP.md)，示例脚本 `tools/dsh-state-demo.py --demo` 可一键演示全部能力。

## 🧠 AI 碎碎念（外部桥）

Tama **本体不联网、不存 Key、不记对话**。AI 部分在外部脚本 `tools/tama-ai.py`：读 `state.json` 里的状态与"这一步在做什么"，组装现场信息调一次 OpenAI 兼容接口，生成一句不超过 36 字的话写回 `saying`，桌宠轮询到即开口。

```bat
python tools\tama-ai.py --status          :: 看 Key 与模型有没有读到
python tools\tama-ai.py --say "通道测试"   :: 只验证脚本 -> 桌宠
python tools\tama-ai.py --once            :: 生成一句（无 Key 自动降级本地模板）
python tools\tama-ai.py --loop 120        :: 常驻，每 2 分钟一句
```

配置写 `%APPDATA%\Tama\ai.json`（`base_url` / `api_key` / `model` / `style`），或用环境变量 `TAMA_AI_BASE_URL` 等。外发内容仅限状态词、工具名、`detail` 文本、会话数与最近说过的话，不发文件内容与剪贴板。细节见 [docs/AI-BRIDGE.md](docs/AI-BRIDGE.md)。

## 🐾 后颈拖拽物理

抓住小猫后颈提起来：身体像钟摆一样左右荡、上下沉浮，尾巴慢一拍甩，松手有软弹落地。

- 四个弹簧驱动：悬空度 / 水平摆 / 垂直沉浮 / 尾巴滞后
- 起吊高度用 smoothstep（避免生硬）、尾巴绕根部旋转、装饰贴纸跟尾巴
- 只改物理与 4 处渲染偏移，不碰上游那 +3507 行的渲染大改

参数与实测见 [docs/SCRUFF-DRAG.md](docs/SCRUFF-DRAG.md)。

## 🚶 行走姿态

行走不再另起一套剪影，而是**完全复用被提起的悬吊造型**，只由步态相位驱动四肢跨步，因此与提猫时的观感连续一致。

比例定稿（`windows/src/CatRenderer.hpp` · `drawNativeScruffDragCat()` 行走分支常量）：

| 常量 | 值 | 作用 |
|---|---|---|
| `torsoK` | `1.00f` | 躯干保持满体量，不再收窄变瘦 |
| `headK` | `0.88f` | 头部微缩 12%，头宽 / 躯干厚 1.06 → 0.94 |
| `headDX` / `headDY` | `10.0f` / `8.0f` | 头部前移 + 下压贴身，消除头身脱节 |

- 躯干与四肢根点经 `bY()` 统一映射，贝塞尔控制点同步，**腿落点不变**
- 提猫 / 坐姿走 `walkMode=false`，不受影响
- 回退：把 `headK / headDX / headDY` 改回 `1.0f / 0.0f / 0.0f`

完整参数、量化对比与限制见 [docs/WALK-PROPORTION.md](docs/WALK-PROPORTION.md)。

## 🔄 更新检查（安全优先）

右键 → 系统 → 检查更新：只查询版本号并提示，**不会下载或执行任何远端文件**。

- 自有版本：`github.com/123caiji/tama/releases/latest`（302 跳转取 tag，不消耗 API 配额、不需要 token）
- 上游版本：`github.com/chanke17/KuroCat/releases/latest`（与移植基线 `1.4.0` 比较，仅提示）
- 6 小时节流、失败静默、响应体上限 64KB、tag 严格清洗、打开的是**编译期固定 URL**

完整威胁模型与六条约束见 [docs/UPDATE-SECURITY.md](docs/UPDATE-SECURITY.md)。诊断：`dist\tama.exe --check-update`

## 📁 目录结构

```text
tama/
├─ windows/src/      Win32 壳 + 渲染 + 输入 + 皮肤库
├─ shared/           SkinSpec.hpp（.kurocat 解析）
├─ skins/            皮肤源文件
├─ dist/skins/       随包分发的皮肤
├─ docs/             格式、桥接、规划、变更、媒体
├─ tools/            抓帧 / GIF 编码 / 性能采样 / 退出 / 皮肤校验（skincheck）/ AI 桥（tama-ai.py）
├─ build.cmd         一键编译
└─ run.cmd           一键启动
```

## 🙏 致谢与来源

本项目的**猫形象、部分渲染与输入代码、4 款基础皮肤数据**来自下面两个 MIT 开源仓库，在此基础上由本项目自行演进：

- [**chanke17/KuroCat**](https://github.com/chanke17/KuroCat)（v1.4.0）—— 上游作者 **[@chanke17](https://github.com/chanke17)**：Win32 原生实现、2.5D 转头、Raw Input、皮肤格式
- [**qianyiai/kurocat**](https://github.com/qianyiai/kurocat)（v5.1.0）—— 皮肤阵容与配色参考（布偶 / 三花 / 奶牛为按设定重写）

其余功能、交互、视觉与后续演进由本项目 **[@123caiji](https://github.com/123caiji)** 负责。MIT 许可要求保留原始版权声明：见 [LICENSE](LICENSE) 与 [NOTICE.md](NOTICE.md)。

## 🗺️ 文档

- **[docs/PLAN-2026Q4.md](docs/PLAN-2026Q4.md)** —— **产品规划（定位 / 5 个方向 / 12 周路线 / 验收线）**
- [docs/CHANGELOG.md](docs/CHANGELOG.md) —— 变更与回滚 tag
- [docs/WALK-PROPORTION.md](docs/WALK-PROPORTION.md) —— 行走比例定稿（参数表 / 量化对比 / 回退方式）
- [docs/SCRUFF-DRAG.md](docs/SCRUFF-DRAG.md) —— 后颈拖拽物理与手感实测
- [docs/PLAN-20261125.md](docs/PLAN-20261125.md)
- [docs/UPSTREAM-DIFF.md](docs/UPSTREAM-DIFF.md) —— 上游 v1.4.0→v1.4.3 差异与移植评估 —— 功能与视觉规划（键帽气泡为主线）
- [docs/DSH-STATE-BRIDGE.md](docs/DSH-STATE-BRIDGE.md) —— 状态联动协议
- [docs/REBRAND+LICENSE.md](docs/REBRAND+LICENSE.md) —— 品牌与合规说明
- [docs/FEATURE-CATALOG.md](docs/FEATURE-CATALOG.md) —— DSH 桌宠生态功能全景调研
- [docs/FUSION-ROADMAP.md](docs/FUSION-ROADMAP.md) —— 三仓融合路线（借鉴边界 / 已落地 / 后续阶段）
- [docs/AI-BRIDGE.md](docs/AI-BRIDGE.md) —— AI 接入（外部桥脚本 / 配置 / 降级 / 隐私边界）
- [CONTRIBUTING.md](CONTRIBUTING.md) —— 协作约定（C++17 / 零依赖 / 隐私红线）
