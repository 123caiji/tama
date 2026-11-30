#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Tama 桌宠 AI 桥。

职责边界（刻意如此）：
  Tama 本体是零依赖单 exe，不内置大模型、不存 API Key、不做记忆；
  LLM 调用、人设、上下文全部留在这个外部脚本里，通过 state.json 的 saying 字段
  把一句话交给桌宠去说。这样换模型、换人设、断网降级都不用重编译 exe。

运行方式：
  python tools/tama-ai.py --once            # 生成一句，写进 state.json 的 saying
  python tools/tama-ai.py --loop 120        # 常驻，每 120 秒说一句
  python tools/tama-ai.py --offline --once  # 不连网，用本地模板兜底（用于验证通道）
  python tools/tama-ai.py --say "你好"      # 直接验证「脚本 -> 桌宠」通道
  python tools/tama-ai.py --status          # 看当前配置来自哪里

配置来源（优先级从高到低）：
  1) 环境变量 TAMA_AI_BASE_URL / TAMA_AI_API_KEY / TAMA_AI_MODEL / TAMA_AI_STYLE
  2) %APPDATA%\\Tama\\ai.json   {"base_url": "...", "api_key": "...", "model": "...", "style": "..."}
     base_url 用 OpenAI 兼容前缀即可，例如 https://api.deepseek.com/v1 或
     http://llm.api.zyuncs.com/v1（内网中转，记得带 /v1）

state.json 位置：%APPDATA%\\Tama\\state.json，其次 exe 同目录。
写入采用「读-改-写 + 原子替换」，不会覆盖 state/tool/sessions 等外部字段。
"""

from __future__ import annotations

import argparse
import json
import os
import random
import re
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime

APP_DIR = os.path.join(os.environ.get("APPDATA", os.path.expanduser("~")), "Tama")
STATE_FILE = os.path.join(APP_DIR, "state.json")
CONFIG_FILE = os.path.join(APP_DIR, "ai.json")
CTX_FILE = os.path.join(APP_DIR, "ai-context.json")
LOG_FILE = os.path.join(APP_DIR, "ai-bridge.log")

MAX_REPLY_CHARS = 36
HISTORY_KEEP = 6
LOG_MAX_BYTES = 256 * 1024

PERSONA = (
    "你是「Tama」，一只蹲在 Windows 桌面上的黑猫桌宠，由主人的本地程序驱动。"
    "你说话像技术搭档，不是客服：口语、短、有判断，偶尔毒舌但不刻薄。"
    "现在你要对着主人说一句话。"
    "硬性要求：中文；不超过 {n} 个字；只输出这一句话本身，"
    "不要引号、不要表情符号、不要解释、不要复述要求、不要出现「作为AI」这类自述。"
    "如果主人在干活，就跟当前这一步有关；如果主人在摸鱼，就催一下；如果刚出错，就点出该看哪里。"
)

STATE_TEXT = {"thinking": "思考中", "working": "干活中", "done": "刚收尾", "error": "刚出错", "idle": "空闲"}


# ---------------------------------------------------------------- 基础设施

for _stream in (sys.stdout, sys.stderr):
    try:
        _stream.reconfigure(errors="replace")
    except (AttributeError, ValueError):
        pass


def log(msg: str) -> None:
    line = f"[{datetime.now():%Y-%m-%d %H:%M:%S}] {msg}\n"
    try:
        if os.path.exists(LOG_FILE) and os.path.getsize(LOG_FILE) > LOG_MAX_BYTES:
            with open(LOG_FILE, "r", encoding="utf-8", errors="replace") as f:
                tail = f.readlines()[-200:]
            with open(LOG_FILE, "w", encoding="utf-8") as f:
                f.writelines(tail)
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(line)
    except OSError:
        pass


def load_config() -> dict:
    cfg = {"base_url": "", "api_key": "", "model": "", "style": "", "source": "none"}
    if os.path.exists(CONFIG_FILE):
        try:
            with open(CONFIG_FILE, "r", encoding="utf-8") as f:
                disk = json.load(f)
            for k in ("base_url", "api_key", "model", "style"):
                if disk.get(k):
                    cfg[k] = str(disk[k]).strip()
            cfg["source"] = CONFIG_FILE
        except (OSError, json.JSONDecodeError) as e:
            log(f"ai.json 读取失败：{e}")
    for k, env in (("base_url", "TAMA_AI_BASE_URL"), ("api_key", "TAMA_AI_API_KEY"),
                   ("model", "TAMA_AI_MODEL"), ("style", "TAMA_AI_STYLE")):
        v = os.environ.get(env, "").strip()
        if v:
            cfg[k] = v
            cfg["source"] = "env:" + env
    return cfg


def read_json(path: str, default: dict) -> dict:
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else dict(default)
    except (OSError, json.JSONDecodeError):
        return dict(default)


def write_atomic(path: str, data: dict) -> None:
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
    os.replace(tmp, path)


def read_state() -> dict:
    for p in (STATE_FILE, os.path.join(os.path.dirname(os.path.abspath(sys.argv[0])), "state.json")):
        if os.path.exists(p):
            return read_json(p, {})
    return {}


def say(text: str) -> bool:
    """把一句话塞进 state.json 的 saying，桌宠 0.15s 内轮询到就会弹气泡。"""
    text = clean(text)
    if not text:
        return False
    state = read_state()
    state["saying"] = text
    if not state.get("state"):
        state["state"] = "idle"
    try:
        os.makedirs(APP_DIR, exist_ok=True)
        write_atomic(STATE_FILE, state)
    except OSError as e:
        log(f"写 state.json 失败：{e}")
        return False
    log(f"say -> {text}")
    return True


# ---------------------------------------------------------------- 文本处理

CJK = re.compile(r"[\u3400-\u9fff\uf900-\ufaff]")
BAD_EDGE = "\"'“”‘’「」『』《》 \t\r\n"


def clean(text: str) -> str:
    if not text:
        return ""
    t = re.sub(r"[\U0001F300-\U0001FAFF\u2600-\u27BF\uFE0F]", "", str(text))
    t = t.replace("**", "").replace("`", "").replace("\n", " ")
    t = re.sub(r"\s+", " ", t).strip()
    t = t.strip(BAD_EDGE)
    if len(t) > MAX_REPLY_CHARS:
        cut = t[:MAX_REPLY_CHARS]
        for sep in ("，", "。", "；", "、", " "):
            idx = cut.rfind(sep)
            if idx >= MAX_REPLY_CHARS // 2:
                cut = cut[:idx]
                break
        t = cut.strip(BAD_EDGE)
    return t


def build_messages(state: dict, history: list[str]) -> list[dict]:
    st = str(state.get("state") or "idle")
    detail = str(state.get("detail") or "").strip()
    tool = str(state.get("tool") or "").strip()
    sessions = state.get("sessions") or []
    n_sess = len(sessions) if isinstance(sessions, list) else int(state.get("activeSessions") or 0)

    facts = [f"当前状态：{STATE_TEXT.get(st, st)}"]
    if tool:
        facts.append(f"最近工具：{tool}")
    if detail:
        facts.append(f"这一步在做：{detail[:160]}")
    if n_sess > 1:
        facts.append(f"同时开了 {n_sess} 个会话")
    now = datetime.now()
    facts.append(f"现在时间：{now:%H:%M}")
    if history:
        facts.append("你最近说过：" + " / ".join(history[-3:]))

    style = load_config().get("style", "")
    sys_prompt = PERSONA.format(n=MAX_REPLY_CHARS) + (f"\n语气补充：{style}" if style else "")
    return [
        {"role": "system", "content": sys_prompt},
        {"role": "user", "content": "现场信息：\n" + "\n".join("- " + x for x in facts)},
    ]


# ---------------------------------------------------------------- 供应商

def call_openai(cfg: dict, messages: list[dict], timeout: int = 20) -> str:
    base = cfg["base_url"].rstrip("/")
    if base.endswith("/chat/completions"):
        url = base
    else:
        url = base + "/chat/completions"
    body = json.dumps({
        "model": cfg["model"] or "gpt-4o-mini",
        "messages": messages,
        "temperature": 0.9,
        "max_tokens": 120,
        "stream": False,
    }, ensure_ascii=False).encode("utf-8")
    req = urllib.request.Request(url, data=body, method="POST", headers={
        "Content-Type": "application/json",
        "Authorization": "Bearer " + cfg["api_key"],
    })
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        payload = json.loads(resp.read().decode("utf-8", "replace"))
    choices = payload.get("choices") or []
    if not choices:
        raise RuntimeError("响应里没有 choices")
    msg = choices[0].get("message") or {}
    return str(msg.get("content") or "").strip()


OFFLINE_POOL = {
    "working": ["这一步别急着提交，先看 diff", "编译过了不代表对，跑一遍再说", "卡住就停手，先看日志第一行", "手别快，先备份再改"],
    "error": ["报错先看第一条，后面多是连带", "红了就停，别连着瞎试", "链接失败常见是旧进程没退", "先把现场留下来再动手"],
    "thinking": ["想清楚再敲，省得返工", "慢一点没关系，方向别错"],
    "done": ["收工，别忘了写一句说明", "改完了就验一遍，别信直觉", "好了就提交，别堆着"],
    "idle": ["发会儿呆也行，脑子要散热", "桌面挺干净，人别太干净", "喝口水，别硬撑", "摸鱼可以，别太久"],
}


def offline_text(state: dict, history: list[str]) -> str:
    st = str(state.get("state") or "idle")
    pool = OFFLINE_POOL.get(st, OFFLINE_POOL["idle"])
    fresh = [x for x in pool if x not in history[-4:]] or pool
    return random.choice(fresh)


# ---------------------------------------------------------------- 主流程

def generate(state: dict, force_offline: bool) -> tuple[str, str]:
    ctx = read_json(CTX_FILE, {"history": []})
    history = [str(x) for x in (ctx.get("history") or [])][-HISTORY_KEEP:]
    cfg = load_config()
    if not force_offline and cfg["base_url"] and cfg["api_key"]:
        try:
            text = clean(call_openai(cfg, build_messages(state, history)))
            if text:
                return text, "llm:" + (cfg["model"] or "default")
            log("模型返回空文本，降级到离线模板")
        except (urllib.error.URLError, urllib.error.HTTPError, RuntimeError, OSError, ValueError) as e:
            log(f"调用失败，降级离线：{e}")
    return offline_text(state, history), "offline"


def remember(text: str) -> None:
    ctx = read_json(CTX_FILE, {"history": []})
    history = [str(x) for x in (ctx.get("history") or [])]
    history.append(text)
    write_atomic(CTX_FILE, {"history": history[-HISTORY_KEEP:], "updated": datetime.now().isoformat(timespec="seconds")})


def main() -> int:
    ap = argparse.ArgumentParser(description="Tama 桌宠 AI 桥")
    ap.add_argument("--once", action="store_true", help="生成一句就退出")
    ap.add_argument("--loop", type=int, metavar="SEC", help="常驻模式，每 SEC 秒说一句")
    ap.add_argument("--offline", action="store_true", help="不连网，只用本地模板")
    ap.add_argument("--say", metavar="TEXT", help="直接把这段文字交给桌宠显示（验证通道）")
    ap.add_argument("--status", action="store_true", help="打印当前配置来源")
    args = ap.parse_args()

    if args.status:
        cfg = load_config()
        print(f"配置来源：{cfg['source']}")
        print(f"base_url：{cfg['base_url'] or '(未配置)'}")
        print(f"model   ：{cfg['model'] or '(未配置，默认 gpt-4o-mini)'}")
        print(f"api_key ：{'已配置' if cfg['api_key'] else '(未配置)'}")
        print(f"state   ：{STATE_FILE} {'存在' if os.path.exists(STATE_FILE) else '不存在'}")
        return 0

    if args.say:
        ok = say(args.say)
        print("已交给桌宠：" + clean(args.say) if ok else "写入失败，看 ai-bridge.log")
        return 0 if ok else 1

    if args.loop:
        log(f"常驻启动，间隔 {args.loop}s")
        while True:
            text, src = generate(read_state(), args.offline)
            if text:
                say(text)
                remember(text)
                log(f"source={src} len={len(text)}")
            time.sleep(max(30, args.loop))

    text, src = generate(read_state(), args.offline)
    if not text:
        print("没有生成内容", file=sys.stderr)
        return 1
    ok = say(text)
    if ok:
        remember(text)
    print(f"[{src}] {text}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
