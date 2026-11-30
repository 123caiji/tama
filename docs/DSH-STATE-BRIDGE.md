---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: dc6659ba1c54cf2eb05f67c93dd94cf6_0a1bcebaec7a11f1b0c5525400cd780f
    ReservedCode1: 15a+JRRLbKwgLOiS/HmTcKRyySv8EA9yKFSyn25r8Fv2p38r9m0/51cWbIBqxtIBctwD7lm9lKUrQWXUMN33WhFuxWj3jMjr0qM+yiL0cARW+EjRBY8Hsskk6lOJOcGBghTTLvnVkJL5QY7OxavOpKMgplspWnAgJTlCOapXwdD0R9KzLmjoUn3AdWI=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: dc6659ba1c54cf2eb05f67c93dd94cf6_0a1bcebaec7a11f1b0c5525400cd780f
    ReservedCode2: 15a+JRRLbKwgLOiS/HmTcKRyySv8EA9yKFSyn25r8Fv2p38r9m0/51cWbIBqxtIBctwD7lm9lKUrQWXUMN33WhFuxWj3jMjr0qM+yiL0cARW+EjRBY8Hsskk6lOJOcGBghTTLvnVkJL5QY7OxavOpKMgplspWnAgJTlCOapXwdD0R9KzLmjoUn3AdWI=
---

# DSH 状态联动协议 v2（Tama）

> Tama 不需要装任何插件、不联网：它只**读一个本地 JSON 文件**。写这个文件的一方可以是 DSH 插件、脚本、CI、LLM 碎碎念脚本，甚至手工编辑。
>
> v2 在 v1（只认 `state` 一个键）基础上做了**纯向后兼容**扩展：老写法 `{"state":"working"}` 行为完全不变；新增键全部可选，缺省即不启用。

## 1. 文件位置

按优先级：

1. `%APPDATA%\Tama\state.json`
2. **exe 同目录** `state.json`（便携用法，适合放在任意文件夹里跑）

两个都不存在 → 普通模式（只做键盘/鼠标反馈），不会报错。

## 2. 完整字段

```json
{
  "state": "working",
  "tool": "Edit",
  "detail": "CatRenderer.hpp",
  "sessions": [
    { "name": "kurocat", "state": "working" },
    { "name": "mss-cli", "state": "thinking" },
    { "name": "hw",       "state": "done" }
  ],
  "todos": [
    { "text": "提交 P0 状态协议", "due": "2026-11-30T18:00:00" }
  ],
  "sleep": false,
  "balance": { "tier": 3 },
  "saying": "三个会话一起跑，我先看 Edit"
}
```

### 2.1 `state`：主状态（v1 兼容）

| state | 猫的表现 |
|---|---|
| `thinking` | 微微歪头 + 瞳孔略收 + 气泡「思考中…」 |
| `working` | 身体抖一下 + 瞳孔放大 + 气泡「干活中…」 |
| `done` | 耳朵快速抖动 + 瞳孔放大 + 气泡「完成!」 |
| `error` | 耳朵下垂 + 气泡「出错了」 |
| `idle` / 其他值 / 文件缺失 | 回到普通模式（气泡不弹） |

### 2.2 `tool` + `detail`：说具体在干什么（新增）

气泡文案优先取**具体动作**，不再只说「干活中…」：

- `tool` = 工具名（`Edit` / `Bash` / `Read` / `WebSearch` …）
- `detail` = 对象名（文件名、命令名、路径尾段），**只留名字，不要整条路径或整段命令**

组合规则（与 dsh-pet 的气泡策略一致）：

| 有 tool | 有 detail | 气泡文案 |
|---|---|---|
| 是 | 是 | `detail`（如 `CatRenderer.hpp`） |
| 是 | 否 | `tool`（如 `Bash`） |
| 否 | 是 | `detail` |
| 否 | 否 | 回退内置文案（思考中…/干活中…/完成!/出错了） |

### 2.3 `sessions`：多会话并行（新增）

数组，每项必须含 `state`；`name` 可选（当前不显示，留给 HUD）。

- 统计 `state` 为 `thinking` / `working` 的会话数 = 活跃会话数 `N`
- `N > 1` 时进入**并行档**：耳朵与尾巴摆动幅度按 `min(N,5)-1` 增强、瞳孔额外放大，气泡前缀加 `N× `（如 `3× CatRenderer.hpp`）
- `N <= 1` 时与单会话完全一致

### 2.4 `todos`：待办到期提醒（新增）

数组，每项 `{ text, due }`，`due` 为本地时间 `YYYY-MM-DDTHH:MM:SS`。

| 条件 | 触发 |
|---|---|
| `now >= due` 且未到期 1 天内 | 临期提醒：耳朵前压 + 尾巴一甩 + 气泡 `text` |
| `now - due >= 86400` 秒（逾期 ≥1 天） | 逾期提醒：耳朵下垂 + 身体下沉 + 气泡 `text` |

判定周期 0.5 s；**同一条 `text` 只弹一次**（进程内去重，最多记 32 条）。`text` 过长会被裁剪（>40 字截断加 `…`）。

### 2.5 `sleep`：睡觉（新增）

`true` 时猫进入睡着了的状态：`sleepiness` 被**每帧钉在 0.96**（不会自然衰减醒来），侧躺闭眼、瞳孔收小；改回 `false` 立即醒。优先级高于 `state`。

### 2.6 `balance`：余额档位（新增，借鉴 dsh-pet）

`balance.tier` 取 0–5，语义由**写入方**定义（Tama 只负责表现出来，不关心币种/金额）：

| tier | 约定语义 | 猫的反应 |
|---|---|---|
| 5 | 金袋叮当 | 耳朵轻快抖动 + 瞳孔放大 |
| 4 | 钱袋如常 | 轻微睁眼 |
| 3 | 数金皱眉 | 头略偏 + 瞳孔回落 |
| 2 | 袋空如洗 | 耳朵后压 |
| 1 | 分文不剩 | 耳朵明显下垂 + 尾巴收 |
| 0 | 已透支 | 耳朵垂到底 + 尾巴高翘（烦躁）+ 瞳孔缩 |

缺失或 `-1` = 不启用，`tier` 变化时只弹一次气泡（内容由写入方通过 `saying` 决定）。

### 2.7 `saying`：碎碎念（新增，LLM 接口）

一句话，任何非空字符串。**文本变化即念一次**（气泡 + 瞳孔微放 + 耳朵轻抖），不改变身体状态。>40 字截断。

这是 LLM 人设/记忆能力的**解耦入口**：Tama 不联网、不存 prompt，只做展示；由外部脚本（或 DSH 插件）按人设与历史生成一句话写进来。人设、记忆、上下文全部留在外部，单 exe 保持零依赖。

## 3. 轮询与延迟

| 项 | 值 |
|---|---|
| 轮询间隔 | 150 ms |
| 状态切换生效 | ≤ 150 ms（变化时才触发动画，不重复刷） |
| 待办判定周期 | 500 ms |
| 失败处理 | 读不到/解析失败 → 静默回落，不写日志、不弹窗 |

排障：设置环境变量 `KC_STATE_LOG=1`，命中记录写入 `dist/state-v2.log`（仅调试用，正常使用不需开启）。

## 4. 怎么写（三种方式）

### 4.1 PowerShell（最省事）

```powershell
$dir = Join-Path $env:APPDATA "Tama"
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Set-Content -Path (Join-Path $dir "state.json") -Encoding utf8 -Value (@{
  state = "working"; tool = "Edit"; detail = "CatRenderer.hpp"
  sessions = @(@{name="a";state="working"}, @{name="b";state="thinking"})
} | ConvertTo-Json -Depth 4)
```

### 4.2 批处理 / 任意语言

```bat
echo {"state":"thinking"} > "%APPDATA%\Tama\state.json"
```

### 4.3 将来的薄插件 `dsh-tama`

订阅 DSH 会话事件（思考 / 工具调用 / 轮次结束 / 出错）→ 汇总成上面的 JSON → 写文件。它只做「写文件」这一件事：

- 没有 electron / live2d 依赖
- 失败不影响 DSH 主流程
- 不采集任何输入内容

## 5. 30+ 工具接入说明

Tama 侧**不需要**为每个工具写代码：`tool` / `detail` 是纯字符串映射。接入方的映射建议：

| 工具类别 | tool 示例 | detail 取什么 |
|---|---|---|
| 文件编辑 | `Edit` / `Write` | 文件名（不含目录） |
| 命令执行 | `Bash` / `Terminal` | 命令名（`npm` / `git` / `g++`），长命令退回泛化 |
| 读取检索 | `Read` / `Grep` / `Glob` | 文件名或模式 |
| 联网 | `WebSearch` / `WebFetch` | 站点域名或关键词 |
| 委派 | `Task` / `Agent` | 子智能体名 |
| 其他 | 工具原名 | 能给出对象名就给，给不出留空 |

新增工具无需改 Tama，写入方加一行映射即可。

## 6. 隐私边界

状态文件里**只有状态枚举、文件名、命令名、短句**，不要写窗口标题、代码内容、完整提示词。Tama 只读上述七个键，其余一概不处理；所有文本都只做本机气泡渲染，不上传、不落盘。

---
*（内容由AI生成，仅供参考）*
