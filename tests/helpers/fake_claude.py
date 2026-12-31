#!/usr/bin/env python3
"""Stands in for Claude Code in tests/engine/MakeCritter.cpp. It speaks as `claude -p --input-format stream-json` does, but
only knows the fox of tools/critters: it gets it wrong first, then right, then is happy with the pictures.
"""
import json, sys, time
from pathlib import Path

FOX = json.loads((Path(__file__).resolve().parents[2] / "tools/critters/examples/fox.json").read_text())

if sys.argv[1:] == ["auth", "status"]: print(json.dumps({"loggedIn": True})); sys.exit()
assert sys.argv[sys.argv.index("--tools") + 1] == "" and "--strict-mcp-config" in sys.argv and "--safe-mode" in sys.argv, "it must have no tools"

def recipe(words, r): return f"{words}\n\n```json\n{json.dumps(r)}\n```"
rounds = 0
for line in sys.stdin:
    content = json.loads(line)["message"]["content"]
    text, pictures = content[0]["text"], len(content) - 1
    if not rounds: wish = text.split("---")[1].strip(); change = "They want this change" in text
    rounds += 1; time.sleep(.5) # Long enough to see what the game shows meanwhile
    fox = json.loads(json.dumps(FOX)); fox["name"] = "Deer" if wish == "a name that is taken" and rounds == 1 else "Testling"
    if wish == "a name that is taken" and rounds == 2: assert "already" in text
    if wish == "wait for ever": time.sleep(600)
    if wish == "give up": sys.exit(3)
    if change: fox["colours"] = {k: "#4060c0" if k in ("mid", "dark", "light") else v for k, v in fox["colours"].items()}
    if pictures: answer = "DONE\nIt is just as you wanted: “small”."
    elif not change and rounds == 1:
        if fox["name"] == "Testling": del fox["body"]["Tail"]
        answer = recipe("Here is a first try.", fox)
    else:
        assert change or "PROBLEM" in text or "FAILED" in text
        answer = recipe("Now it is blue." if change else "A small fox with a big heart.", fox)
    print(json.dumps({"type": "assistant", "message": {}})); print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": answer}), flush=True)
