#!/usr/bin/env python3
"""DSH 状态桥写入示例（v2）。

用途：演示如何向 Tama 写 state.json，让桌宠按 AI 编程助手的真实状态反应。
Tama 只读这个文件，不联网、不装插件；本脚本纯标准库，可与任意 Agent / CI / 脚本配合。

用法：
    python dsh-state-demo.py working Edit CatRenderer.hpp
    python dsh-state-demo.py --demo            # 依次演示全部能力
    python dsh-state-demo.py --tier 1          # 余额档位 0..5
    python dsh-state-demo.py --todo "提交 P0" --in 30m
    python dsh-state-demo.py --sleep on
    python dsh-state-demo.py --say "这行改完就顺手了"

协议详见 docs/DSH-STATE-BRIDGE.md。
"""

import argparse
import json
import os
import sys
import time
from datetime import datetime, timedelta

STATE_PATH = os.path.join(os.environ.get("APPDATA", os.path.expanduser("~")), "Tama", "state.json")


def write(payload):
    os.makedirs(os.path.dirname(STATE_PATH), exist_ok=True)
    tmp = STATE_PATH + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(payload, f, ensure_ascii=False)
    os.replace(tmp, STATE_PATH)  # 原子替换，避免 Tama 读到半截 JSON
    print(f"-> {STATE_PATH}: {json.dumps(payload, ensure_ascii=False)}")


def parse_in(text):
    unit = text[-1].lower()
    n = int(text[:-1])
    return {"m": timedelta(minutes=n), "h": timedelta(hours=n), "d": timedelta(days=n)}[unit]


def main():
    ap = argparse.ArgumentParser(add_help=True)
    ap.add_argument("state", nargs="?", default="idle", help="thinking/working/done/error/idle")
    ap.add_argument("tool", nargs="?", default="", help="工具名，如 Edit / Bash")
    ap.add_argument("detail", nargs="?", default="", help="对象名，如文件名或命令名")
    ap.add_argument("--sessions", default="", help="并行会话状态，逗号分隔，如 working,working,thinking")
    ap.add_argument("--tier", type=int, default=None, help="余额档位 0..5")
    ap.add_argument("--todo", default=None, help="待办正文")
    ap.add_argument("--in", dest="due_in", default="30m", help="待办多久后到期，如 30m/2h/1d")
    ap.add_argument("--sleep", default=None, choices=["on", "off"])
    ap.add_argument("--say", default=None, help="碎碎念文本")
    ap.add_argument("--demo", action="store_true", help="依次演示全部能力")
    a = ap.parse_args()

    def build(state, tool="", detail="", sessions=(), tier=None, todo=None, due=None, sleep=None, say=None):
        p = {"state": state}
        if tool:
            p["tool"] = tool
        if detail:
            p["detail"] = detail
        if sessions:
            p["sessions"] = [{"name": f"s{i}", "state": s} for i, s in enumerate(sessions)]
        if tier is not None:
            p["balance"] = {"tier": tier}
        if todo:
            due_at = (datetime.now() + (due or timedelta(minutes=30))).strftime("%Y-%m-%dT%H:%M:%S")
            p["todos"] = [{"text": todo, "due": due_at}]
        if sleep is not None:
            p["sleep"] = sleep
        if say:
            p["saying"] = say
        return p

    if a.demo:
        script = [
            ({"state": "idle", "saying": "今天先把协议跑通"}, 2.5),
            ({"state": "working", "tool": "Edit", "detail": "CatRenderer.hpp",
              "sessions": [{"name": "a", "state": "working"}, {"name": "b", "state": "working"},
                           {"name": "c", "state": "thinking"}], "saying": "三个会话一起跑"}, 3.0),
            ({"state": "done", "balance": {"tier": 5}}, 2.5),
            ({"state": "error", "balance": {"tier": 0}}, 2.5),
            ({"state": "working", "todos": [{"text": "临期待办",
                                             "due": (datetime.now() - timedelta(minutes=10)).strftime("%Y-%m-%dT%H:%M:%S")}]}, 3.0),
            ({"state": "working", "todos": [{"text": "逾期待办",
                                             "due": (datetime.now() - timedelta(days=2)).strftime("%Y-%m-%dT%H:%M:%S")}]}, 3.0),
            ({"state": "idle", "sleep": True}, 3.0),
            ({"state": "idle"}, 1.0),
        ]
        for payload, hold in script:
            write(payload)
            time.sleep(hold)
        print("demo 结束")
        return 0

    sessions = tuple(s.strip() for s in a.sessions.split(",") if s.strip())
    due = parse_in(a.due_in) if a.todo else None
    sleep = None if a.sleep is None else (a.sleep == "on")
    write(build(a.state, a.tool, a.detail, sessions, a.tier, a.todo, due, sleep, a.say))
    return 0


if __name__ == "__main__":
    sys.exit(main())
