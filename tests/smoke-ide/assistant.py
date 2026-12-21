#!/usr/bin/env python3
"""Offline Linux integration test: assistant.py INSTALLATION SMOKE_PLUGIN."""
import base64
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time


def fixture():
    if sys.argv[1:] == ["--version"]:
        print("codex-cli test")
        return
    assert sys.argv[1] == "app-server"
    deep = 'model_provider="liteide_deepseek"' in sys.argv
    login = 'model_provider="openai"' in sys.argv
    short_history = os.getenv("LITEIDE_ASSISTANT_SHORT_HISTORY") == "1"
    trace = Path(os.environ["LITEIDE_ASSISTANT_TRACE"])

    def log(value):
        with trace.open("a") as file:
            print(json.dumps(value), file=file)

    def send(value):
        print(json.dumps(value), flush=True)

    def event(method, **params):
        send({"method": method, "params": {"threadId": active_thread, **params}})

    def complete():
        event("turn/completed", turn={"id": "turn", "status": "completed"})

    if not trace.exists():
        log({"startupFailure": True})
        print("test initialization failure", file=sys.stderr)
        sys.exit(42)
    slow_stop = not (deep or login) and Path.cwd().name == "Go project"
    if slow_stop:
        signal.signal(signal.SIGTERM, signal.SIG_IGN)
    log({"start": sys.argv[1:], "cwd": str(Path.cwd()),
         "keyPresent": os.getenv("DEEPSEEK_API_KEY") == "test-session-key"})
    active_thread = "thread"
    pending_steer = None
    # Cross multiple lazy text layout batches even with a small chat font.
    streamed = "more received\n\n" + "A **long** reply.\n\n" * 240
    tail = "stream tail\n\n" + "Another paragraph.\n\n" * 40
    for line in sys.stdin:
        message = json.loads(line)
        log(message)
        method = message.get("method")
        if not method:
            if message["id"] == "command":
                assert message["result"]["decision"] == "decline"
                diff = "+example\n" + "+line\n" * 35 + "+middle\n" + "+line\n" * 35 + "+last line"
                event("item/started", item={"id": "edit", "type": "fileChange", "changes": [{"path": "main.go", "diff": diff}]})
                send({"id": "edit", "method": "item/fileChange/requestApproval",
                      "params": {"threadId": "thread", "itemId": "edit"}})
                continue
            if message["id"] == "edit":
                assert message["result"]["decision"] == "accept"
                send({"id": "perm", "method": "item/permissions/requestApproval",
                      "params": {"threadId": "thread", "permissions": {"network": {"enabled": True}}}})
                continue
            assert message["result"] == {"permissions": {}, "scope": "turn"}
            event("item/completed", item={"id": "shell", "type": "commandExecution", "command": "ls -la",
                                          "exitCode": 0, "aggregatedOutput": "tool output\n" * 320})
            for delta in ["**hello ", "world**"]:
                event("item/agentMessage/delta", itemId="a", delta=delta)
            event("item/completed", item={"id": "failed", "type": "commandExecution", "command": "false",
                                          "exitCode": 2, "aggregatedOutput": "failed output"})
            event("item/completed", item={"id": "a", "type": "agentMessage", "text": "**hello world** · `main.go`\n\n[Source](main.go#L2)"})
            event("turn/diff/updated", diff="test.diff")
            complete()
            continue
        if method == "initialized":
            continue
        result = {}
        if method == "initialize":
            result = {"userAgent": "fixture"}
        elif method == "config/read":
            assert Path(message["params"]["cwd"]) == Path.cwd()
            result = {"config": {"model_provider": "liteide_deepseek" if deep else "openai",
                                 "service_tier": "priority", "model_reasoning_effort": "high" if deep else "low",
                                 "approvals_reviewer": "auto_review", "approval_policy": "untrusted",
                                 "model": "deepseek-flash" if deep else "gpt-test"}}
        elif method == "account/read":
            result = {"requiresOpenaiAuth": True, "account": None if login else {"type": "chatgpt", "email": "test"}}
        elif method == "account/login/start":
            assert message["params"]["type"] == "chatgpt"
            send({"id": message["id"], "error": {"code": -32000, "message": "login fixture"}})
            continue
        elif method == "configRequirements/read":
            result = {"requirements": {"autoReview": {"requiredOnModels": ["gpt-other"]}}}
        elif method == "model/list":
            ids = ["deepseek-flash", "deepseek-v4-pro"] if deep else ["gpt-test", "gpt-other"]
            result = {"data": [{"model": model, "displayName": "GPT long display name for a narrow panel" if model == "gpt-test" else model, "inputModalities": ["text", "image"] if model in ("gpt-test", "deepseek-flash") else ["text"],
                                "defaultReasoningEffort": "high",
                                "supportedReasoningEfforts": [{"reasoningEffort": e} for e in
                                    ([] if model == "gpt-other" else ["low", "high", "max"])], "serviceTiers":
                                [{"id": "priority"}] if model == "gpt-test" else []} for model in ids]}
        elif method == "thread/list":
            query = message["params"]
            provider = "liteide_deepseek" if deep else "openai"
            assert query["modelProviders"] == [provider] and Path(query["cwd"]) == Path.cwd()
            assert query.get("currentAccountOnly", False) == (not deep)
            if deep or Path.cwd().name == "Other project":
                result = {"data": []}
            else:
                older = query.get("cursor") == "older"
                result = {"data": [{"id": "previous" if older else "unavailable",
                                    "name": "Go 模块依赖检查" if older else "项目构建与测试",
                                    "preview": "Check module dependencies" if older else "Review project build",
                                    "modelProvider": provider, "cwd": str(Path.cwd()), "updatedAt": 1670000000,
                                    "historyMode": "paginated"}],
                          "nextCursor": None if older else "older"}
        elif method == "thread/resume":
            assert message["params"]["modelProvider"] == "openai"
            assert message["params"]["excludeTurns"]
            if message["params"]["threadId"] == "unavailable":
                send({"id": message["id"], "error": {"code": -32000, "message": "history fixture error"}})
                continue
            active_thread = message["params"]["threadId"]
            event("item/agentMessage/delta", turnId="resuming-turn", itemId="live", delta="resuming ")
            result = {"thread": {"id": active_thread, "historyMode": "paginated"}, "cwd": str(Path.cwd()),
                      "model": "gpt-test", "modelProvider": "openai", "reasoningEffort": "high",
                      "approvalsReviewer": "user", "approvalPolicy": "untrusted"}
        elif method == "thread/turns/list":
            assert message["params"]["threadId"] == "previous"
            assert message["params"]["itemsView"] == "full" and message["params"]["sortDirection"] == "desc"
            assert message["params"]["limit"] == 30
            cursor = message["params"].get("cursor")
            if cursor is None:
                event("item/agentMessage/delta", turnId="previous-turn", itemId="live", delta="stale delta")
                event("item/completed", turnId="resuming-turn",
                      item={"id": "live", "type": "agentMessage", "text": "resuming reply"})
                event("turn/completed", turn={"id": "resuming-turn", "status": "completed"})
                result = {"data": [
                    {"id": "resuming-turn", "status": "inProgress",
                     "items": [{"id": "live", "type": "agentMessage", "text": "resuming "}]},
                    {"id": "previous-turn", "status": "completed",
                     "items": [{"id": "question", "type": "userMessage",
                                "content": [{"type": "text", "text": "restored question"}]},
                               {"id": "restored-tool", "type": "commandExecution", "command": "pwd", "exitCode": 0},
                               {"id": "answer", "type": "agentMessage",
                                "text": "restored answer\n\n" + "History paragraph.\n\n" * (0 if short_history else 40)}]},
                ], "nextCursor": "older-turns"}
            else:
                assert cursor == "older-turns"
                result = {"data": [
                    {"id": "previous-turn", "status": "completed",
                     "items": [{"id": "overlap", "type": "agentMessage", "text": "duplicate page turn"}]},
                    {"id": "oldest-turn", "status": "completed",
                     "items": [{"id": "older-tool", "type": "commandExecution", "command": "printf first", "exitCode": 0},
                               {"id": "oldest", "type": "agentMessage", "text": "older history\n\n" + "Earlier paragraph.\n\n" * 12}]},
                ]}
                send({"id": message["id"], "result": result})
                event("item/agentMessage/delta", turnId="turn", itemId="continued", delta="reply")
                complete()
                continue
        elif method == "thread/start":
            assert Path(message["params"]["cwd"]) == Path.cwd()
            result = {"thread": {"id": "thread"}, "approvalsReviewer": "user", "approvalPolicy": "untrusted"}
        elif method == "turn/start":
            result = {"turn": {"id": "turn"}}
        elif method == "turn/steer":
            inputs = message["params"]["input"]
            prompt = inputs[0]["text"]
            if prompt == "late":
                pending_steer = message["id"]
                continue
            if prompt == "reject":
                event("item/agentMessage/delta", turnId="turn", itemId="stream", delta=tail)
                send({"id": message["id"], "error": {"code": -32601, "message": "steer unsupported"}})
                continue
            event("item/completed", turnId="turn", item={"id": prompt, "type": "userMessage", "content": inputs})
            if prompt == "more":
                event("item/agentMessage/delta", turnId="turn", itemId="stream", delta=streamed)
            else:
                event("item/completed", turnId="turn", item={"id": prompt + "-reply", "type": "agentMessage",
                      "text": "steered reply"})
            result = {"turnId": "turn"}
        elif method == "thread/unsubscribe":
            assert message["params"]["threadId"] == active_thread
            active_thread = "thread"
            result = {"status": "unsubscribed"}
        elif method != "turn/interrupt":
            raise AssertionError(method)
        if method == "turn/start" and message["params"]["input"][0].get("text") == "continue":
            assert message["params"]["threadId"] == "previous"
            event("item/agentMessage/delta", turnId="turn", itemId="continued", delta="continued ")
            send({"id": message["id"], "result": result})
            continue
        send({"id": message["id"], "result": result})
        if method == "turn/start":
            inputs = message["params"]["input"]
            prompt = inputs[0].get("text", "")
            if not prompt:
                assert len(inputs) == 1 and inputs[0]["type"] == "image"
                event("item/completed", item={"id": "picture", "type": "agentMessage", "text": "picture received"})
                complete()
            if prompt == "project B":
                assert Path.cwd().name == "Other project"
                event("item/completed", item={"id":"b", "type":"agentMessage", "text":"B reply"})
                complete()
            if prompt == "review":
                event("item/started", item={"id": "shell", "type": "commandExecution", "command": "ls -la"})
                command = "go test ./... " + "x" * 2000 + "<literal>" + "y" * 2000 + " -v"
                send({"id": "command", "method": "item/commandExecution/requestApproval",
                      "params": {"threadId": "thread", "command": command}})
            if prompt.startswith("File: lib/example.go"):
                prompt = "deep"
            if prompt in ("flash", "deep"):
                event("item/completed", item={"id": "deep", "type": "agentMessage", "text": prompt + " reply"})
                complete()
        if method == "turn/interrupt":
            event("item/completed", turnId="turn", item={"id": "stream", "type": "agentMessage",
                  "text": streamed + tail + "final paragraph"})
            complete()
            if pending_steer is not None:
                send({"id": pending_steer, "error": {"code": -32600, "message": "turn already completed"}})
                pending_steer = None
    if slow_stop:
        log({"slowStop": str(Path.cwd())})
        send({"id": "obsolete-approval", "method": "item/commandExecution/requestApproval",
              "params": {"threadId": active_thread, "command": "obsolete approval"}})
        time.sleep(1.5)


def run(installation, plugin, tmp):
    from run import stage_smoke_plugin

    root = tmp / "ide"
    shutil.copytree(installation, root, symlinks=True)
    plugins = root / "lib/liteide/plugins"
    original = stage_smoke_plugin(plugin, plugins)
    exe = tmp / "codex-test"
    shutil.copy2(__file__, exe)
    exe.chmod(0o700)
    credentials = tmp / "secret-tool"
    shutil.copy2(__file__, credentials)
    credentials.chmod(0o700)
    config = root / "share/liteide/liteapp/config/liteide.ini"
    config.parent.mkdir(parents=True, exist_ok=True)
    locale = os.environ.get("LITEIDE_ASSISTANT_LOCALE", "en_US")
    config.write_text(f"[assistant]\ncodexPath=/missing-codex\nconnection=default\nfontSize=14\n[%General]\nLanguage={locale}\n[LiteApp]\nAutoLoadLastSession=false\n")
    project = tmp / "Go project"
    project.mkdir()
    (project / "go.mod").write_text("module example.test/test\n\ngo 1.23\n")
    (project / "main.go").write_text("package main\nfunc main() {}\n")
    (project / "lib").mkdir()
    (project / "lib/example.go").write_text("package example\n// 示例\n", encoding="utf-8-sig")
    (project / "binary.dat").write_bytes(b"a\x00b\xff")
    other = tmp / "Other project"
    other.mkdir()
    (other / "main.go").write_text("package main\nfunc main() {}\n")
    (tmp / "build output.log").write_text("diagnostic: 错误\n", encoding="utf-16")
    codex = tmp / "codex-home"
    codex.mkdir()
    baseline = b'model = "my-cli-default"\n'
    (codex / "config.toml").write_bytes(baseline)
    report, trace = tmp / "report", tmp / "trace"
    env = os.environ.copy()
    for key in ("DEEPSEEK_API_KEY", "LITEIDE_RES_PATH", "LITEIDE_PLUGIN_PATH", "LITEIDE_TOOL_PATH"):
        env.pop(key, None)
    env.update(QT_QPA_PLATFORM="offscreen", HOME=str(tmp), CODEX_HOME=str(codex), XDG_DATA_HOME=str(tmp / "data"),
               LITEIDE_ASSISTANT_FIXTURE=str(exe), LITEIDE_ASSISTANT_TRACE=str(trace),
               LITEIDE_SMOKE_RESULT=str(report), LITEIDE_SMOKE_ORIGINAL_COMPONENT=str(original), GOPROXY="off")
    env["PATH"] = str(tmp) + os.pathsep + env["PATH"]
    def launch(folder, restore=""):
        report.unlink(missing_ok=True)
        env["LITEIDE_ASSISTANT_RESTORE"] = restore
        result = subprocess.run([root / "bin/liteide", "--local-setting", folder / "main.go"], env=env, cwd=folder,
                                capture_output=True, text=True, timeout=100)
        status = report.read_text() if report.exists() else "no test report"
        assert result.returncode == 0 and status.strip() == "passed", (status, result.stderr[-2400:])

    launch(project)
    rows = [json.loads(line) for line in trace.read_text().splitlines()]
    starts = [r for r in rows if "start" in r]
    assert [r["keyPresent"] for r in starts] == [False, False, False, False, True, False], starts
    assert [Path(r["cwd"]) for r in starts] == [project, other, project, project, project, project], starts
    assert [r["credentialLookup"] for r in rows if "credentialLookup" in r] == ["started", "finished"] * 2
    assert [r["params"].get("cursor") for r in rows if r.get("method") == "thread/turns/list"] == [None, "older-turns"]
    assert any(r.get("slowStop") == str(project) for r in rows)
    assert not any(r.get("id") == "obsolete-approval" for r in rows)
    threads = [r["params"] for r in rows if r.get("method") == "thread/start"]
    assert [Path(t["cwd"]) for t in threads] == [project, other, project]
    assert threads[0]["model"] == "gpt-test"
    steers = [r["params"] for r in rows if r.get("method") == "turn/steer"]
    assert steers == [{"threadId": "thread", "expectedTurnId": "turn", "input": [{"type": "text", "text": text}]}
                      for text in ("补充说明", "more", "reject", "late")], steers
    turns = [r["params"] for r in rows if r.get("method") == "turn/start"]
    assert turns.pop(4)["input"][0]["text"] == "project B"
    resumed = turns.pop(3)
    assert resumed["threadId"] == "previous" and resumed["effort"] == "high"
    assert [t["model"] for t in turns] == ["gpt-test", "gpt-other", "gpt-test", "deepseek-flash", "deepseek-v4-pro"]
    assert turns[0]["effort"] == "max" and turns[0]["approvalsReviewer"] == "user"
    assert turns[0]["approvalPolicy"] == "untrusted"
    assert turns[1]["approvalsReviewer"] == "auto_review" and "effort" not in turns[1]
    assert turns[2]["approvalPolicy"] == "never" and turns[2]["effort"] == "high"
    assert turns[2]["serviceTierForTurn"] == "default"
    for turn in (turns[0], turns[2], turns[3]):
        image, = [part for part in turn["input"] if part["type"] == "image"]
        assert image["type"] == "image" and image["url"].startswith("data:image/png;base64,")
        assert base64.b64decode(image["url"].split(",", 1)[1], validate=True).startswith(b"\x89PNG")
    source = {"type": "text", "text": "File: lib/example.go\n\npackage example\n// 示例\n"}
    assert turns[3]["input"][-1] == source
    assert turns[4]["input"] == [source, {"type": "text", "text": "File: build output.log\n\ndiagnostic: 错误\n"}]
    assert turns[3]["effort"] == "high" and "approvalsReviewer" not in turns[3]
    assert turns[4]["effort"] == "low"
    assert turns[0]["serviceTierForTurn"] == "priority" and all("serviceTierForTurn" not in turn for turn in turns[3:])
    assert "connection=chatgpt" in config.read_text()
    launch(other, "chatgpt")
    assert "connection=deepseek" in config.read_text()
    launch(project, "deepseek")
    assert "connection=" not in config.read_text()
    assert (codex / "config.toml").read_bytes() == baseline
    assert "fontSize=9" in config.read_text()
    assert "test-session-key" not in config.read_text() + trace.read_text()
    print("AI panel passed text steering, Markdown, source links, tool output, image and text file attachments, model/effort/speed, approval routing, and session checks.")


if __name__ == "__main__":
    if Path(sys.argv[0]).name == "secret-tool":
        assert sys.argv[1:] == ["lookup", "application", "LiteIDE", "provider", "DeepSeek"]
        trace = Path(os.environ["LITEIDE_ASSISTANT_TRACE"])
        with trace.open("a") as file:
            print(json.dumps({"credentialLookup": "started"}), file=file)
        time.sleep(1.1)
        with trace.open("a") as file:
            print(json.dumps({"credentialLookup": "finished"}), file=file)
        print("test-session-key")
    elif "LITEIDE_ASSISTANT_TRACE" in os.environ:
        fixture()
    else:
        with tempfile.TemporaryDirectory(prefix="liteide-ai-") as directory:
            run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), Path(directory))
