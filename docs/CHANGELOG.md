# CHANGELOG

> 回滚锚点：每个版本都留了 git tag，可直接 `git reset --hard <tag>`。

## [v0.12.6 · 演示媒体与性能实测] · 2026-11-30

**演示 GIF 全部按当前版本重新抓帧**（`UpdateLayeredWindow` 分层窗口用 `PrintWindow(.., 2)` 抓帧，非截图拼接）

| 文件 | 规格 | 内容 |
|---|---|---|
| `docs/media/demo-keycaps.gif` | 360×360 · 34 帧 | 键帽气泡：抬手键帽浮起 + 落下 |
| `docs/media/demo-robin.gif` | 360×360 · 30 帧 | 知更鸟·夜航皮肤（`CustomSkin` 指向 `robin.kurocat` 的 content-id） |
| `docs/media/demo-walk.gif` | 360×360 · 30 帧 | **新增**：真实行走（`--wander-test` + `KC_WANDER_QUICK=1`，取连续 30 帧左行段） |

**README 增补「📊 实测性能」章节**（可复现，附采样命令）

- 单文件 775,168 B（757 KB）；启动 0.435–0.478 s（4 次）
- 常驻内存：静置 35.8–37.2 MB / 行走 28.8–29.2 MB
- CPU（单核百分比）：无输入静置 5.5–5.9%；持续动画 17.7–32.6%（偶发 46–54%，已注明波动）
- 出站连接 0 条（`netstat -ano` 按 PID）；依赖仅系统 DLL
- 采样工具：`tools/perf.exe tama.exe 8`（`GetProcessTimes` + `GetProcessMemoryInfo`）

> 未改动任何运行时代码；本轮仅媒体与文档。`main.cpp` 中的临时抓帧钩子已 `git checkout` 还原并重新编译，`dist\tama.exe` 与源码一致。

## [v0.12.5 · 行走姿态定稿] · 2026-11-30

**定稿参数**（`windows/src/CatRenderer.hpp` · `drawNativeScruffDragCat()` 行走分支，已固化为常量）

| 常量 | 值 | 作用 |
|---|---|---|
| `torsoMidY` | `148.0f` | 躯干中轴位置，抬高到满体量基准 |
| `torsoK` | `1.00f` | 躯干缩放：行走时保持**满体量**，不再收窄 |
| `headK` | `0.88f` | 头部缩放：微缩 12%，让头身比回到协调区间 |
| `headDX` / `headDY` | `10.0f` / `8.0f` | 头部前移 + 下压贴身，消除「头悬在躯干上」的脱节感 |

- 躯干与四肢根点统一经 `bY()` 映射，贝塞尔控制点同步更新，**腿落点 y 不变**
- 提猫 / 坐姿因 `walkMode=false` 不受影响，观感与此前一致
- 量化对比：躯干厚 80px（不变）、露腿 40px（不变）、头宽 −12%、头宽/躯干厚 1.06 → 0.94
- 回退方式：`headK / headDX / headDY` 改回 `1.0f / 0.0f / 0.0f` 即恢复改前比例

**行走骨架演进（本轮全部迭代，含两次回退）**
- 侧身四足站立 + 对角小跑骨架（新增 `CatSidePose.hpp`，`build.bat` 补 `-lwinmm`）→ 形象被画成另一只猫，**回滚**并恢复纯黑猫正面外观
- 侧视四足骨架替换滑行式行走 → 方向判断与参考图相反，改为**正面四腿**：长细腿 / 扁平身 / 小头 / 垂尾 / 黄眼竖瞳 / 白须
- 行走姿态完全复用被提起的悬吊造型，仅以步态相位驱动四肢跨步（不再另起一套剪影）
- 预览开关 `KC_FORCE_WALK` 调试钩子已在提交前移除（`main.cpp`），行尾统一为 CRLF 消除假修改

**工程**
- `build.cmd` 返回码 0，仅剩两条既有非致命告警（`NOMINMAX` 重定义、`.rsrc` manifest 合并）
- 新增 `docs/WALK-PROPORTION.md`：背景 / 改动位置 / 参数表 / 量化对比 / 实现要点 / 验证 / 回退 / 限制

## [v0.12.4 · 分层窗口上屏修复] · 2026-11-28

- 恢复 `UpdateLayeredWindow` 上屏链路，修复回退后窗口不显示 / 只闪一下
- 增加窗口边界钳制，避免漫步时窗口移出屏幕

## [v0.12.3 · 回退正面四足定稿外观] · 2026-11-28

- 回退 v0.12.1 的正面四足外观，移除侧视骨架与实时调参面板（删除 `windows/src/PoseTune.hpp`）
- 保留分层窗口上屏修复

## [v0.12.2 · 实时调参面板] · 2026-11-28

- 新增 `--pose-tune` 参数：运行中实时调整姿态参数（新增 `windows/src/PoseTune.hpp`）

## [v0.12.1 · 四足美化定稿] · 2026-11-28

- 腿根焊点、爪趾细节、锥形尾巴三处美化定稿（`CatPhysics.hpp` / `CatRenderer.hpp` / `main.cpp`）

## [v0.12.0 · 修复漫步不动] · 2026-11-27

**根因修复**
- `UpdateLayeredWindow` 会用 tick 开头捕获的 `ptDst` 把窗口位置写回去，导致漫步/下落在中途移动窗口后**立刻被覆盖**——所以「根本没有溜达」
- 修复：呈现前重新 `GetWindowRect`，用当前真实位置作为 `ptDst`

**实测**：修复后窗口按 1526→1501→1345→1260→1105→985 逐步移动（每帧 5px），不是瞬移

**其他**
- crash.log 增加模块基址（base）与偏移（off），可 addr2line 直接定位
- 文档：docs/WANDER-FIX.md（根因、修复、对「闪一下」等旧症状的解释）

## [v0.11.2 · 崩溃定位能力] · 2026-11-27

**新增**
- crash.log 现在带 **activity 字段**：崩溃时记录最后阶段（physics.step / renderer.draw / input.keydown），可直接定位
- 压力测试（30 秒 25 键/秒 + 每 6 秒喂食/漫步）**未复现崩溃**，说明之前那次 0xC0000005 已随 v0.11.1 的加固消失或属于特定操作

## [v0.11.1 · 稳定性加固] · 2026-11-27

**修复「像闪退」的观感**
- **自动漫步改为默认关闭**（右键 → 提醒 → 闲时自己溜达 可开）
- `assertTopmost` 节流至 500ms（避免每帧强制置顶导致的闪烁）
- 漫步/下落时的窗口移动限速 16ms/次

**新增**
- 崩溃日志：真崩溃时写 exe 同目录 `crash.log`（带异常码与地址）
- `docs/STABILITY.md`：压力测试数据（30 秒 25 键/秒 + 喂食 + 漫步，无崩溃/无泄漏/无空白帧）

## [v0.11.0 · 仿真优先] · 2026-11-27

**新增**
- **重力下落**：松手后按 2600 px/s² 下落，落地压扁 + 2 次 32% 衰减反弹（实测 y 40→635）
- **程序合成音效**（无素材文件）：按键 18ms 轻「哒」、抚摸 900ms 呼噜；音量很低，「外观」可关闭
- 漫步自然化：单次 ≤260px、优先横向、打字中不漫步
- 新增 `--demo-fall` 调试参数（把窗口抬高并自由落体）

**工程**
- build.cmd 增加 `-lwinmm`（PlaySound）

## [v0.10.0 · 互动与彩蛋] · 2026-11-27

**新增互动**
- **特殊按键彩蛋**：Enter 弹跳、Esc 受惊后仰、Delete 撕咬
- **屏幕漫步**：空闲 100 秒后每 2–4 分钟自己溜达（ease-in-out 移动），右键「让它逛逛」手动触发
- **喂小鱼干 + 精力值**：喂食恢复精力、留下爪印；精力随时间缓慢下降
- **爪印恶作剧**：6 秒淡出的黑色小爪印
- **电量提醒**：电量 ≤20% 且未充电时提醒（10 分钟冷却）
- **夜间犯困**：23:00–6:00 自动打瞌睡

**文档**：docs/INTERACTIONS.md（设计稿逐条对照：已有/新增/未做）

**实测**：爪印渲染经图像模型确认；漫步使窗口从 (1526,35) 移到 (3,334)

## [v0.9.0 · 消息提醒桌宠（第 1 层）] · 2026-11-27

**新增**
- **休息提醒**：连续打字超过设定分钟（25/45/60/90）→ 猫弹宽气泡「该休息了」+ 托盘提示，触发后自动免打扰 5 分钟
- **喝水提醒**：可设 30/60/90 分钟
- **久坐提醒**：长时间无输入 →「坐太久了，动一下」
- **免打扰 1 小时**：一键切换，期间不打扰
- **立即测试提醒**：预览提醒效果
- 「⏰ 提醒」右键菜单分组（开关 / 间隔 / 免打扰 / 测试）

**实现**
- `windows/src/Reminder.hpp`：纯本地定时引擎（会话起点 / 下次喝水 / DND 截止），零依赖零网络
- `CatPhysics::triggerReminder()`：耳抖 + 歪头 + 专属宽气泡（kind 6–9，暖橙/冰蓝/紫/红四色）
- 设置持久化到 `HKCU\\Software\\Tama`

**文档**：docs/PLAN-NOTIFY-PET.md 增加「已实现 / 未实现」进度表

## [v0.8.0 · 性能与体积优化] · 2026-11-27

**性能（参考上游 v1.5.x）**
- 自适应帧率：活跃 60Hz / 空闲 20Hz / 睡眠 10Hz / 隐藏 4Hz（`desiredFrameInterval`）
- 主循环等待改为按自适应间隔，杜绝空转
- **空闲 CPU：43.8% → 10.2%（单核，−76.7%）**

**体积**
- 构建加 `-ffunction-sections -fdata-sections -Wl,--gc-sections -s`，裁剪死代码并 strip
- **exe：1,377 KB → 723 KB（−47.5%）**

**文档**：docs/PERF.md（改动原理、实测数据、未采用项）

## [v0.7.0 · 悬空姿态直接移植作者实现] · 2026-11-25

**重做（替换第三轮的拉伸近似）**
- 整段移植作者 v1.4.3 `drawNativeScruffDragCat`（499 行）：拱背贝塞尔轮廓、四条弯曲垂爪（DragLimb/makeLimb/buildLimbPaths/drawDragLimb）、垂尾分段描边、2.5D 头部投影与白面罩
- 配套移植 8 个辅助函数（fillClampedLinearGradient / isClassicBlackRim / whiteOutlineEnabled / isMilkMark / lerpF / lerpPt / setRound / smoothstepf）
- `headPoint` 增加 `whiteSurface` 参数（与作者一致）
- 悬空时不再走坐姿渲染分支（return 前 restore 变换）

**验证**
- build.cmd 退出码 0；演示构建 36 帧无崩溃；逐帧身体高度 141–170px
- 图像理解模型复核：可辨认为猫、悬垂自然、轮廓连续无断裂

**回滚**：`git reset --hard v0.6.3`

## [v0.6.3 · 构建脚本修复 + 资源合并] · 2026-11-25

**修复（严重）**
- `build.cmd` / `run.cmd` 之前是 UTF-8 中文内容，cmd 按 ANSI 解析导致**脚本直接失效**（双击编译失败）
  → 改为纯 ASCII + CRLF，错误用 `goto` 分支，`--no-pause` 可非交互执行
- 资源合并进单个 `windows/app.rc`（manifest + VERSIONINFO），去掉双 `.res` 引发的 `.rsrc merge failure` 警告

**自我验证（本轮实测）**
- `build.cmd --no-pause` → 退出码 0、输出 `[OK] dist\tama.exe`
- `run.cmd` → 进程启动、窗口 `TamaOverlayWindowClass` 可见
- 内存 RSS 23.5 MB / 私有 6.1 MB；CPU 0.40 单核（GDI+ 软件绘制基线）

## [v0.6.2 · 悬空姿态第三轮] · 2026-11-25

**新增**
- startle 瞪眼：`scruffStartle` 0.14s 峰值 + 0.08s 衰减；悬空时瞳孔 1.10→1.28
- 悬空拉伸 + 随摆剪切：整体 `Scale(0.97, 1.10)` + `Rotate(3.5°·摆)`，身体高度拉长 52px
- 桌面下沉 `scruffS·28px`（与淡出同时进行）

**已知差距**
- 作者 400 行拱背悬空重构轮廓（`drawNativeScruffDragCat`）尚未移植，我们用拉伸近似

## [v0.6.1 · 悬空姿态对齐作者] · 2026-11-25

**修复（第一版只整体上移，观感不如作者）**
- 桌面淡出：鼠标 / 键盘按悬空度淡出（离屏位图 + ColorMatrix alpha）—— 实测悬空时键盘区亮像素 0
- 四爪下垂：爪子目标改到 `liftSeatY + 24`，带 24px 摆动 + 呼吸 bob；悬空时不再走坐姿分支
- 尾巴无力下垂：`tailCurve` 增加 droop 贝塞尔分支，tip 随摆动横甩
- 落地软弹：`bodySquash -= 2.4`、`headOffsetY += 78`（落地瞬间头轻弹）
- 起吊高度 38px → 44px（与作者一致）

**未实现（作者有、我们暂缺）**
- 拱背悬空专属轮廓（drawNativeScruffDragCat，约 400 行专门姿态）
- startle 面部（被拎起瞬间瞪眼 + 高光点）
- 桌面物件随拎起下移 28px 的过渡

## [v0.6.0 · 后颈拖拽物理] · 2026-11-25

**新增（对齐上游 v1.4.3 手感，代码自有）**
- 2D 后颈拖拽：`scruffSwing`（水平）+ `scruffSwingY`（沉浮）+ `scruffTailSwing`（尾巴滞后）三个新弹簧，配合原有 `scruffDrag`
- `setDragging(dragging, dx, dy)` 接收二维增量；松手 0.16s 落地缓冲 + 软弹
- 渲染：起吊高度 smoothstep（38px）、头部上提 + 摆动、前爪收拢随摆、尾巴绕根部 ±9°、尾尖贴纸跟随

**实测**
- 最大悬空度 1.03、水平摆幅 1.53、垂直 1.08、尾巴 2.38；松手 0.3s 归零无抖动
- 演示动图 `docs/media/demo-scruff.gif`（32 帧）

**文档**
- `docs/SCRUFF-DRAG.md`（弹簧参数、渲染表现、实测、可调项、与上游差别）

## [v0.5.1 · 回滚设置窗口] · 2026-11-25

**回滚（设计否决）**
- 移除原生设置窗口（`SettingsWindow.hpp`、`CMD_OPEN_SETTINGS`、菜单入口、`docs/SETTINGS.md`）
- 恢复为「右键菜单分组」交互：设置… / 猫咪皮肤▸ / 外观▸ / 窗口▸ / 系统▸ / 语言▸ / 退出
- 保留：键帽气泡、DSH 状态联动、安全更新检查、VERSIONINFO、知更鸟皮肤、演示 GIF

**回滚点**：`git reset --hard v0.4.0` 可回到设置窗口之前的完整状态

## [v0.5.0 · 原生设置窗口] · 2026-11-25

**新增**
- **原生设置窗口**（`windows/src/SettingsWindow.hpp`，322 行）：Win32 原生控件，3 个分组（外观 / 行为与反馈 / 系统）+ 27 个控件，随 DPI 缩放
  - 与右键菜单共用 `applyAppCommand(app, CMD_*)`，行为完全一致
  - 菜单顶层新增「⚙️ 设置…」；启动参数 `--settings` 可直接打开
- `tools/wchildren.exe`（枚举子控件验证）、`tools/shotbyclass.cpp`（按类名截图）

**视觉**
- 新皮肤演示动图 `docs/media/demo-robin.gif`（24 帧 / 163 KB）

**文档**
- `docs/SETTINGS.md`（功能表、实现要点、实测控件清单）

**已知问题**
- 自动化环境里 PrintWindow / 屏幕 BitBlt 抓不到原生子控件，仓库暂缺设置窗口截图（窗口本身可用）

## [v0.4.0 · 安全更新检查] · 2026-11-25

**新增**
- 「检查更新」改为**自有渠道 + 上游同步提示**：
  - 自有：`123caiji/tama` 的 `releases/latest`（302 跳转取 tag，不用 API、不需要 token）
  - 上游：`chanke17/KuroCat` 最新 tag 与移植基线 `1.4.0` 比较，仅提示不安装
- 自动检查 6h 节流（注册表 `LastUpdateCheck`），失败静默
- 诊断入口 `--check-update`（写 `update-check.log`，不弹窗）

**补：移植上游两项低风险改进（P0-A）**
- `windows/tama.rc`：VERSIONINFO（产品名 Tama / 版本 0.4.0 / 版权含上游 MIT 声明）→ exe 属性页可见
- `windows/app.manifest`：补 `<trustInfo>` 显式 `asInvoker`（默认不提权），assemblyIdentity 改为 Tama

**安全（重点）**
- 只查询、只打开**编译期固定 URL**；不下载/不替换/不执行任何远端文件
- 仅 HTTPS + 固定 host；响应体丢弃、上限 64KB；tag 严格清洗（`[0-9A-Za-z.\-_+]`，≤32）
- 详见 [UPDATE-SECURITY.md](UPDATE-SECURITY.md)

## [v0.3 · 菜单与皮肤打磨] · 2026-11-25

**修复**
- 版本号此前仍显示 `v1.4.0-own1`（改名时漏改）→ 现为 `0.2.1`

**界面**
- **右键菜单重构**：原来一长溜（20+ 平铺项）改成 5 个分组 —— 皮肤 / 外观 / 窗口 / 系统 / 语言；顶层只剩状态行 + 5 个入口 + 退出
  - 外观：键帽气泡 / 键位图例 / 键盘跑马灯 / 键盘配色 / 瞳色 / 数位板 / 调整大小与方向
  - 窗口：显示隐藏 / 鼠标穿透 / 窗口置顶 / 全屏自动隐藏
  - 系统：开机自启 / 以管理员运行 / OBS 直播捕获 / 检查更新

**皮肤**
- 「知更鸟 · 夜航」重做：不再是一块死板色块，改用**分层着色**（底色竖向渐变 + 胸羽曲线分区 + 高光层 + 冠部暗块 + 尾羽浅带 + 眉纹），观感接近参考项目的打光层次；实现全部是自有 `.kurocat` 数据，未复制任何素材

**工具**
- 新增 `tools/skincheck.cpp`：用运行时同一套解析器校验全部皮肤（当前 **9 款全部 OK**）

## [v0.2 · Tama] · 2026-11-25

**品牌**
- 项目更名为 **Tama**：窗口标题、托盘、注册表 `HKCU\\Software\\Tama`、单实例锁 `Local\\Tama_SingleInstance`、数据目录 `%APPDATA%\\Tama\\`、自启键值、类名、exe 名（`tama.exe`）、脚本（`build.cmd` / `run.cmd`）
- 安全：上游更新域名替换为 `disabled.invalid`（原通道已禁用，双保险）

**新增**
- **DSH 状态联动**：每 150ms 读 `state.json`，思考/干活/完成/出错 → 猫的表情与气泡；协议见 [DSH-STATE-BRIDGE.md](DSH-STATE-BRIDGE.md)

**回滚**
```bat
git reset --hard f1-keycaps
```

## [F1-键帽气泡] · 2026-11-25

**新增 / 重做**

- 键帽气泡升级为自有设计：更大圆角（7）、1.2px 描边、双层软投影、顶部高光、出生 0.1s 的「按下位移」弹起
- **组合键合并**：按住 Ctrl/Shift/Alt/Win 时，普通键弹出一颗宽键帽（如 `Ctrl+Shift+A`），修饰键本身不再刷屏
- **鼠标三键分色**：左键=蓝、右键=红、中键=琥珀；滚轮=青绿并显示方向（读既有 Raw Input 字段）
- 新增两款原创皮肤：`robin.kurocat`（知更夜蓝猫）、`stage.kurocat`（舞台夜色猫）

**文档 / 素材**

- `docs/media/demo-keycaps.gif`（键帽气泡录制）
- `docs/REBRAND+LICENSE.md`（品牌自有化清单 + 合规；含 gitee virtual-maiden 核实结论）

**编译**：0 error；单文件 1,293 KB

## [P0-v1-removed] · 2026-11-25

**移除（设计否决）**

- 顶部「操作信息条」整体撤下（反馈：太丑）。源码回滚到基线，删 `ActionHud.hpp`、`onWheel`、测试宏与对应演示 GIF。
- 保留其中唯一有价值的改动：**禁用上游自动更新通道**（安全）。

**下一步**

- 视觉主线改走「键帽气泡」，规划见 [PLAN-20261125.md](PLAN-20261125.md)。

## [P0-v1] · 2026-11-25

**新增**

- 🏷️ 操作信息条（`windows/src/ActionHud.hpp`）：键名主字 + 动作/组合副字 + 鼠标 L/R/M 状态灯 + 滚轮方向；常驻不消失（空闲显示「等待输入」，超时降到 55% 透明度）
- `InputEngine::onWheel` 回调（读既有 Raw Input 字段，不新增采集）

**安全**

- 禁用上游自动更新通道（原实现从作者私有域名下载 exe，仅校验长度与 MZ 魔数后自动替换执行）
- 自有分支现为完全离线：无任何出站网络请求

**性能**

- 字体 / StringFormat / 文本宽度改为静态缓存（首版每帧新建 GDI+ Font 导致单核 100%，已修）
- 同机对比：基线 50.0% → 新版 41.1%（单核基准，差异在噪声内）；内存 49.3 MB → 50.6 MB

**文档 / 素材**

- `docs/P0-V1-NOTES.md`（改动、实测、安全、回滚）
- `docs/media/demo-idle.gif`（转头眨眼）、`docs/media/demo-info.gif`（信息条轮播）
- `tools/capture.cpp`、`tools/img.mjs`、`tools/perf.cpp`（抓帧 / 零依赖 GIF 编码 / 进程性能采样）

**回滚**

```bat
git reset --hard pre-p0-20261125
```

## [v1.4.0-own1] · 2026-11-23

- 从 chanke17/KuroCat v1.4.0（MIT）移植 Windows 原生源码
- 品牌与命名空间自有化（窗口标题 / 注册表 / 单实例锁 / 数据目录）
- 皮肤库支持 exe 同目录 `skins\`（随包分发）
- 新增 3 款皮肤：暖奶茶布偶猫 / 三花猫 / 奶牛猫
