"""Pictures from the running editor / PIE, no packaging. Start it first:
  python Tools/ue_mcp.py start -AntLab=B -AntArtOpen -AntNoMenu -AntFastVote -NOSTEAM -AntRaidNow -AntTime=0 -PTKOff
  python Tools/ue_shot.py play | stop
  python Tools/ue_shot.py cvar "r.Lumen.... 1" ...
  python Tools/ue_shot.py shot <name> <x> <y> <z> <yaw> <pitch>      -> Saved/ue_<name>.png"""
import sys, json, base64, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ue_mcp as u
E = "EditorToolset.EditorAppToolset"


def call(tool, a, ts=E):
    r = u.rpc("tools/call", {"name": "call_tool", "arguments": {"toolset_name": ts, "tool_name": tool, "arguments": a}}, timeout=125)
    return r.get("result", {}).get("content", []) or [{"type": "text", "text": json.dumps(r)[:600]}]


def shot(name, x, y, z, yaw, pitch):
    a = {"captureTransform": {"location": {"x": x, "y": y, "z": z}, "rotation": {"pitch": pitch, "yaw": yaw, "roll": 0}, "scale": {"x": 1, "y": 1, "z": 1}},
         "annotations": {"gridSpacing": 0, "gridExtent": 0, "gridHeight": 0, "maxLabelDistance": 0, "classFilter": {"refPath": ""}, "maxLabels": 0}, "bShowUI": False}
    for c in call("CaptureViewport", a):
        d = c.get("data")
        if c.get("type") == "text":
            try: d = json.loads(c["text"])["returnValue"]["image"]["data"]
            except Exception: print(c["text"][:600])
        if d:
            p = os.path.join(u.ROOT, "Saved", "ue_%s.png" % name); open(p, "wb").write(base64.b64decode(d)); print("saved", p, os.path.getsize(p))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8"); u.connect(); t = time.time(); c = sys.argv[1]
    if c == "play": print([x.get("text", "")[:300] for x in call("StartPIE", {"options": {"bSimulate": False, "playMode": "PlayMode_InViewPort", "warmupSeconds": 20}})])
    elif c == "stop": print([x.get("text", "")[:300] for x in call("StopPIE", {})])
    elif c == "shot": shot(sys.argv[2], *map(float, sys.argv[3:8]))
    print("%.1f s" % (time.time() - t))
