#!/usr/bin/env python3
"""Stands in for Claude Code in tests/engine/MakeLandmark.cpp. It only knows the chapel of tools/landmarks: it gets it wrong
first, then right, then is happy with the pictures. The name of the landmark says what else should go wrong.
"""
import json, re, sys, time
from pathlib import Path

CHAPEL = json.loads((Path(__file__).resolve().parents[2] / "tools/landmarks/examples/Chapel/recipe.json").read_text())

if sys.argv[1:] == ["auth", "status"]: print(json.dumps({"loggedIn": True})); sys.exit()
assert sys.argv[sys.argv.index("--tools") + 1] == "" and "--strict-mcp-config" in sys.argv and "--safe-mode" in sys.argv, "it must have no tools"

rounds = 0
for line in sys.stdin:
    content = json.loads(line)["message"]["content"]; text, pictures = content[0]["text"], len(content) - 1
    rounds += 1; time.sleep(.5)  # Long enough to see what the game shows meanwhile
    if rounds == 1:
        about = json.loads(text.split("\n\n")[1]); chapel = CHAPEL | {"name": about["name"]}
        assert pictures == 1; answer = "PHOTOS 1, 2"
    elif "gives up" in about["title"]: sys.exit(3)
    elif rounds == 2:
        assert pictures == 2; answer = "```json\n" + json.dumps(chapel | {"front": "up"}) + "\n```"
    elif rounds == 3:
        assert "PROBLEM" in text; answer = "It has a tower.\n\n```json\n" + json.dumps(chapel) + "\n```"
    elif "stops late" in about["title"]: sys.exit(3)
    else: assert pictures == 1; answer = "DONE"
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": answer}), flush=True)
