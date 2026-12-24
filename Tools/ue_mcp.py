"""Talk to the running Unreal Editor through Epic's ModelContextProtocol plugin.
  python Tools/ue_mcp.py start [game flags]         start the editor with the server on 127.0.0.1:8000
  python Tools/ue_mcp.py list                       toolsets
  python Tools/ue_mcp.py describe <toolset>
  python Tools/ue_mcp.py call <toolset> <tool> <args.json | ->
The plugins are enabled by the command line only: in the .uproject AllToolsets pulls GameFeatures in and the cook fails."""
import json, os, subprocess, sys, urllib.request

URL = "http://127.0.0.1:8000/mcp"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EDITOR = r"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
_sid = None


def rpc(method, params=None, note=False, timeout=110):
    global _sid
    body = {"jsonrpc": "2.0", "method": method}
    if params is not None: body["params"] = params
    if not note: body["id"] = 1
    h = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
    if _sid: h["Mcp-Session-Id"] = _sid
    with urllib.request.urlopen(urllib.request.Request(URL, json.dumps(body).encode(), h), timeout=timeout) as r:
        _sid = r.headers.get("Mcp-Session-Id") or _sid
        raw = r.read().decode("utf-8", "replace")
    if note or not raw.strip(): return None
    if raw.lstrip().startswith("{"): return json.loads(raw)
    out = None
    for line in raw.splitlines():
        if line.startswith("data:"):
            m = json.loads(line[5:])
            if "result" in m or "error" in m: out = m
    return out


def connect():
    r = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "ue_mcp.py", "version": "1"}})
    rpc("notifications/initialized", {}, note=True)
    return r


def tool(name, args):
    r = rpc("tools/call", {"name": name, "arguments": args})
    if "error" in r: raise SystemExit("ERROR " + json.dumps(r["error"], ensure_ascii=False))
    res = r["result"]
    return ("TOOL ERROR " if res.get("isError") else "") + "\n".join(c.get("text", "<%s>" % c.get("type")) for c in res.get("content", []))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    cmd = sys.argv[1]
    if cmd == "start":
        p = subprocess.Popen([EDITOR, os.path.join(ROOT, "AntKitchen.uproject"), "-EnablePlugins=ModelContextProtocol,AllToolsets", "-ModelContextProtocolStartServer", "-nosplash"] + sys.argv[2:], creationflags=0x8)
        print("editor pid", p.pid); sys.exit()
    info = connect()
    if cmd == "info": print(json.dumps(info, ensure_ascii=False)[:3000])
    elif cmd == "list": print(tool("list_toolsets", {}))
    elif cmd == "describe": print(tool("describe_toolset", {"toolset_name": sys.argv[2]}))
    elif cmd == "call":
        a = json.load(sys.stdin if sys.argv[4] == "-" else open(sys.argv[4], encoding="utf-8-sig"))
        print(tool("call_tool", {"toolset_name": sys.argv[2], "tool_name": sys.argv[3], "arguments": a}))
