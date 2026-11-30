# 自动生活系统（CatLife）

Tama 的「说自己想说的话」由 `windows/src/CatLife.hpp` 的 `tama_life::Engine` 驱动，主循环每帧调用 `app.life.tick(now, dt, physics, settings)`。目标是让桌宠不再循环固定几句话，而是按**时间、天气、击键量、饥饿、被喂食、被打扰**等真实环境状态自己冒话。

## 一、六类触发源

| 触发源 | 判定依据 | 说明 |
| --- | --- | --- |
| 时间段 | `GetLocalTime()` 的小时 | 5-9 早晨 / 9-12 上午 / 12-14 中午 / 14-18 下午 / 18-20 傍晚 / 20-23 晚上 / 其余深夜，每段独立台词池 |
| 天气 | 每 30 分钟一次 WinHTTP 抓取（后台线程） | 晴/多云/雨/雪/雷/雾 + 温度，落地后 70% 概率说一次，30 分钟内不重复 |
| 击键量 | 全局键盘钩子回调 `onKeystroke` | 每击键 `energy -= 0.000035`；`kpm>=240` 判定为狂敲 |
| 饥饿 | `physics.energy` | `<0.30` 一次提醒，`<0.12` 二次告警；回到 `>0.55` 重置提醒标志 |
| 喂食 | 右键「喂猫粮 / 喂小鱼干」→ `onFed` | 90 秒内算「刚喂过」，喂完 6 秒内道谢 |
| 不忿 | 狂敲 + 未在进食 | `sulk` 以 `0.34~0.55/s` 累积，超过 `0.62` 开口气话，150 秒冷却 |

除上述之外，还有「久坐提醒」（连续打字 25 分钟以上）与「键盘闲置」（停下 15 分钟后回来）两条副线。

## 二、不发疯的约束

- 睡眠度 `sleepiness>0.88` 时完全不说话（夜间不打扰）。
- 两次自发说话间隔 `50~170s` 随机（精力低于 0.35 时更密），最短 40 秒。
- 全场文本去重窗口 16 条（`recent` deque），同文本 1.2 秒内不再弹。
- 各类事件独立冷却：饥饿 240s、不忿 150s、天气 1800s、久坐 1500s。

## 三、开关

| 开关 | 位置 | 注册表键 |
| --- | --- | --- |
| 自动说话总闸 | 右键 → 气泡与 AI → 自动说两句 | `HKCU\Software\Tama\LifeTalk` |
| 天气感知 | 右键 → 气泡与 AI → 天气感知 | `HKCU\Software\Tama\WeatherSense` |
| 气泡总开关 | 设置面板 / 右键 | `HKCU\Software\Tama\ShowBubble` |

`LifeTalk` 关闭后 `onKeystroke` 也不再触发闲置台词；`WeatherSense` 关闭后不再起抓取线程。

## 四、右键新增项

- 喂点猫粮（`CMD_FEED_KIBBLE`）：`energy +0.45`，脚印 ×2，托盘提示「猫粮还行，下次多来点」。
- Tama 状态（`CMD_LIFE_STATUS`）：气泡 + 托盘显示「击键 x/分 · 饿度 y% · 心情 不忿/饿/平静 · 天气 晴 21℃」。
- 自动说两句（`CMD_LIFE_TALK_TOGGLE`）、天气感知（`CMD_LIFE_WEATHER_TOGGLE`）。

## 五、调试钩子（仅用于回归验证，零开销）

| 环境变量 | 作用 |
| --- | --- |
| `KC_LIFE_LOG=<path>` | 把说话决策写入日志：`pick: roll/len`、`say(len): 文本`、每 5 秒 `tick: energy/kpm/sulk/nextTalkIn`、`weather fetch` |
| `KC_LIFE_ENERGY=0.22` | 指定启动初始精力，用于验证饥饿链路（仅首次生效） |
| `KC_LIFE_KEYS=260` | 启动时注入 N 个击键时刻，用于验证不忿链路（最多 900） |

示例（MinGW 构建产物）：

```bat
set KC_LIFE_LOG=D:\kaifa\work\kurocat-own\dist\life.log
set KC_LIFE_ENERGY=0.22
dist\tama.exe
```

## 六、已知限制

- 天气抓取依赖网络，取不到时 `wxValid=false`，天气链路自动跳过，不影响其他台词。
- 狂敲判定基于全局键盘钩子，锁屏/安全桌面下收不到真实击键（属系统隔离，非缺陷）。
- 不忿状态与 `physics` 的 `angerIntensity` 是两套独立机制：前者管说话，后者管渲染，互不覆盖。
