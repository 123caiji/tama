---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: dc6659ba1c54cf2eb05f67c93dd94cf6_0917c015ec7a11f1b13a525400de85a5
    ReservedCode1: d8ZLBmA4KqIMEHXOZlKa/5u9EWwFi1lk1mlTaxdgFRyGqEPeXKc1OFp/z9a5V7gofwgAwySnrvpTsO4ipb4P+sgWc4IugWHVZxha39cSVjubJo21mG3LniivYBrIFDfLQfCjTJTddv4PIUVKKrnWApFwIyTCRlZIV04WLqDDvCyrdQD/zL7S4eQyLxQ=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: dc6659ba1c54cf2eb05f67c93dd94cf6_0917c015ec7a11f1b13a525400de85a5
    ReservedCode2: d8ZLBmA4KqIMEHXOZlKa/5u9EWwFi1lk1mlTaxdgFRyGqEPeXKc1OFp/z9a5V7gofwgAwySnrvpTsO4ipb4P+sgWc4IugWHVZxha39cSVjubJo21mG3LniivYBrIFDfLQfCjTJTddv4PIUVKKrnWApFwIyTCRlZIV04WLqDDvCyrdQD/zL7S4eQyLxQ=
---

# 三仓融合路线（kurocat-own / Tama）

参考仓库（均已 `--depth 1` 克隆到 `temp/pets_ref/`）：

| 仓库 | 技术栈 | 许可证 | 可借鉴边界 |
|---|---|---|---|
| `clawd-on-desk` | Electron + Node，30+ 编程助手适配 | **AGPL-3.0** | 与 Tama 的 MIT **单向不兼容**：只可读思路，**不可复制代码 / APNG / SVG 素材** |
| `dsh-pet` | Electron + TS + Cordis 插件 | MIT（代码）/ 素材禁商用 | 代码逻辑可借鉴，素材不可直接用 |
| `openpets` | Electron + pnpm monorepo，插件 SDK v3 | MIT | 代码与规范均可安全借鉴 |

## 1. 渲染层结论：不融合

Tama 是 C++17 + Win32 + GDI 程序化直绘，单 exe 约 808 KB、零运行时依赖；三家均为 Electron/Web 渲染。**渲染层不可能也不应该融合**——把 Electron 引进来等于放弃 Tama 唯一的体积/依赖优势。

因此融合只发生在**行为层**：状态协议、提醒节奏、文案策略、交互玩法。

## 2. 已落地（本次，v0.12 状态协议 v2）

| 能力 | 来源思路 | Tama 实现 |
|---|---|---|
| 状态协议扩展 | 三家的 `状态 + 具体动作` 双层文案 | `state` / `tool` / `detail`，气泡优先说具体对象 |
| 气泡文案策略 | dsh-pet：命令走命令名、路径留文件名、无匹配退回泛化 | 四级回退（detail → tool → 内置文案） |
| 多会话并行 | clawd-on-desk 的多会话追踪 + dsh-pet 的并行档 | `sessions[]` 计活跃数，`N×` 前缀 + 耳朵/尾巴/瞳孔增益 |
| 待办提醒 | dsh-pet：递进提醒 + 逾期加频 | `todos[]` 到期即弹，临期/逾期≥1 天两档表现，同条只弹一次 |
| 睡觉 | dsh-pet：右键切换 + 强制姿势 | `sleep:true` 每帧钉住 sleepiness=0.96，侧躺闭眼，改回即醒 |
| 余额档位动画 | dsh-pet 六档余额 | `balance.tier` 0–5，六档耳朵/尾巴/瞳孔差异化 |
| LLM 碎碎念 | dsh-pet 的 LLM 碎碎念 | `saying` 字段：文本变化即念，**生成在外部，Tama 只展示** |
| 30+ 工具接入 | clawd-on-desk 工具适配表 | 无需改代码：`tool`/`detail` 纯字符串映射（文档 §5 给了映射表） |

设计取舍：所有新能力都走**一个 JSON 文件**，Tama 侧不引入网络、不引入配置库、不引入线程。协议缺省即关闭，老 v1 写法行为不变。

补充（v0.13）：P3 里「LLM 人设与记忆由外部脚本维护」已落地为 [tools/tama-ai.py](../tools/tama-ai.py)：

- 外部脚本读 `state`/`tool`/`detail` 组装现场信息，调 OpenAI 兼容接口生成一句 ≤36 字的话，写回 `saying`；
- 写入走「读-改-写 + 原子替换」，不覆盖其他字段；Key 只落在用户机器（环境变量或 `%APPDATA%\Tama\ai.json`），不进 exe；
- 调用失败自动降级到本地模板池，断网/未配 Key 也能说话；
- 气泡侧同步做了 dsh-pet 式的四件事：长句断行（最多 4 行 + 省略号）、停留时长按字数线性增长（1.6s–9s）、同锚点上下错开、同区域只留一个尖角。

## 3. 后续阶段（按性价比排序）

### P1：靠现有机制就能做完

- **睡眠三段台词**（dsh-pet）：入睡一句、梦话一句、被吵醒拒绝一句。项目已有 `PurrSparkle` 与气泡池，只需台词池 + 触发时机。
- **眼神跟随参数化**（clawd-on-desk `theme.json` 的 `eyeTracking`）：目前跟随参数硬编码，抽成设置项即可。
- **提醒节奏分档**：dsh-pet 的 7d→24h→12h→4h→1h→20m→5m 递进，用来替代当前「一次即弹」，减少打扰。

### P2：需要新交互面

- **权限审批气泡**（clawd-on-desk 独有）：浮动卡片 Allow/Deny + 全局热键。要新增一个小窗口与热键注册，且要处理「审批超时自动放行」的安全语义。
- **HUD / 仪表盘**（clawd-on-desk）：多会话列表、额度环。可先做轻量版：悬停展开纯文字浮层。
- **换装/道具覆盖层**（openpets wardrobe + dsh-pet 道具）：在现有 `.kurocat` 皮肤之外加一层可挂载物件。
- **插件化**（openpets SDK v3 思路）：Tama 不必做沙箱插件，可取**清单 + 权限**的最小形式：外部脚本声明它能写哪些字段。

### P3：依赖外部能力

- **语音**：Tama 已有 `tama_sound` 合成音效通路（`PlaySoundW` 内存 WAV）。真正的语音播报需要 TTS，建议走系统 SAPI 或外部 TTS 写好 WAV 再由 `saying` 触发，不要把 TTS 引擎塞进单 exe。
- **LLM 人设与记忆**：由外部脚本维护 persona + 记忆，生成 `saying` 写进 `state.json`。Tama 侧刻意不做记忆，避免变成第二个数据孤岛。
- **Sprite 皮肤兼容**（openpets pet-format / Codex v1 spritesheet）：可作为**额外**皮肤格式支持，但不替代程序化直绘——直绘是 Tama 的特色，不是技术债。

## 4. 明确不做

- Electron / Web 渲染层迁移
- 复制 clawd-on-desk 的任何代码、APNG、SVG（AGPL-3.0 传染性）
- 使用 dsh-pet 的美术素材（禁商用）
- 在 Tama 内内置网络请求或模型调用

## 5. 验证方式（本次）

`KC_STATE_LOG=1` 启动后，逐项写入 `state.json` 并核验 `dist/state-v2.log`：

```
v2 state=1 ses=3 sleep=0 label=CatRenderer.hpp badges=1   # 多会话并行 + 具体文案
say_len=8                                                 # 碎碎念命中
balance tier=5 / tier=0                                   # 余额两档切换
todo level=1 late=1805                                    # 临期提醒
todo level=2 late=172805                                  # 逾期≥1天
v2 state=-1 ses=0 sleep=1                                 # 睡觉态
```

视觉复核：工作态气泡显示 `3× CatRenderer.hpp`；`sleep:true` 后猫由坐直睁眼变为侧躺闭眼。

---
*（内容由AI生成，仅供参考）*
