# AI 桥（tama-ai.py）

Tama 本体不做 AI：它是零依赖单 exe，不联网、不存 Key、不记对话。
大模型、人设、上下文全部放在外部脚本 `tools/tama-ai.py` 里，
通过 `state.json` 的 `saying` 字段把一句话交给桌宠去说。

这样做的代价是要多跑一个进程；换来的是换模型、换人设、断网降级都不用重编译 exe，
API Key 也不会进二进制。

## 一、链路

```text
state.json(state/tool/detail/sessions)
        │  ← Tama 侧只读，0.15s 轮询一次
        ▼
tools/tama-ai.py  ── 组装现场信息 + 人设 ──▶  LLM（OpenAI 兼容）
        │
        └─ 写回 state.json 的 saying ──▶ Tama 轮询到变化 → 弹气泡
```

写入采用「读-改-写 + 原子替换」，只动 `saying`，不会覆盖 `state` / `tool` / `detail` /
`sessions` / `todos` / `sleep` / `balance` 等外部字段。

## 二、配置

优先级：环境变量 > `%APPDATA%\Tama\ai.json`。

环境变量：

| 变量 | 说明 |
| --- | --- |
| `TAMA_AI_BASE_URL` | OpenAI 兼容前缀，如 `https://api.deepseek.com/v1` |
| `TAMA_AI_API_KEY` | 对应 Key |
| `TAMA_AI_MODEL` | 模型名，留空默认 `gpt-4o-mini` |
| `TAMA_AI_STYLE` | 追加的语气要求，如「更简短，少比喻」 |

或写配置文件（推荐，不需要每次开终端设环境变量）：

```json
{
  "base_url": "https://api.deepseek.com/v1",
  "api_key": "sk-***",
  "model": "deepseek-chat",
  "style": "别用感叹号"
}
```

保存到 `%APPDATA%\Tama\ai.json`。内网中转填成 `http://llm.api.zyuncs.com/v1` 这类前缀，
脚本会自动补 `/chat/completions`；已经带全路径的不会重复拼。

## 三、用法

```bat
:: 看配置从哪来、Key 有没有读到
python tools\tama-ai.py --status

:: 只验证「脚本 -> 桌宠」通道，不调模型
python tools\tama-ai.py --say "通道测试"

:: 生成一句就退出（没配 Key 时自动降级到本地模板）
python tools\tama-ai.py --once

:: 常驻，每 120 秒说一句；最小间隔 30 秒
python tools\tama-ai.py --loop 120

:: 强制离线，只用本地模板
python tools\tama-ai.py --offline --once
```

控制台如果中文乱码，先 `chcp 65001`。

## 四、说什么

- **人设**：技术搭档口吻，短、有判断，不客套、不说「作为 AI」。
- **现场信息**：当前状态（思考/干活/收尾/出错/空闲）、最近工具、这一步在做什么、
  同时开了几个会话、当前时间、最近说过的 3 句（用于避免复读）。
- **长度**：硬上限 36 字，超长按标点回退截断，去表情符号、去 Markdown 记号。
  一句太长气泡会折到 4 行顶住画布，所以宁可短。
- **节奏**：`lifetime = 1500ms + 130ms × 字数`，上限 9s、下限 1.6s；碎碎念样式再乘 0.82。

## 五、断网与失败

调用失败（连不上、401、返回空）一律记 `%APPDATA%\Tama\ai-bridge.log` 后降级到本地
模板池，按状态分类（working / error / thinking / done / idle），并避开最近说过的 4 句。
所以没配 Key、内网被墙、模型限流时桌宠照样说话，只是不「聪明」。

## 六、隐私边界

- 脚本外发的内容仅限：状态词、工具名、`detail` 文本（截断到 160 字）、会话数、时间、
  最近说过的几句话。
- 不发文件内容、不发窗口标题、不发剪贴板、不发键鼠原始记录。
- `state.json` 里的 `detail` 由你自己写入，别把密钥、令牌、客户资料放进 `detail`。
- `ai-context.json` 只保留最近 6 句，可随时删除。

## 七、和状态联动的关系

`state` / `tool` / `detail` 走的是 [DSH-STATE-BRIDGE.md](DSH-STATE-BRIDGE.md) 的 v2 协议，
气泡样式也分两档：

| 来源 | 样式 | 表现 |
| --- | --- | --- |
| `state`+`tool`+`detail` | 状态气泡 | 左侧状态点（蓝=思考、橙=干活、绿=完成、红=出错）、白底 |
| `saying` | 碎碎念气泡 | 小字号、窄气泡、停留更短 |

两者同时出现时按锚点上下错开，且同区域只有最新一条带尖角，不会出现双尾巴。
