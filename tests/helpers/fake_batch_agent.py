#!/usr/bin/env python3
"""Stands in for Claude Code in tools/landmarks/test_batch.py. What it does depends on the name of the landmark. While there is a
file called `empty` next to the log of its calls, its allowance is used up.
"""
import json, os, re, sys
from pathlib import Path

CHAPEL = json.loads((Path(__file__).resolve().parents[2] / "tools/landmarks/examples/Chapel/recipe.json").read_text())
HERE = Path(os.environ["FAKE_AGENT"])

if sys.argv[1:] == ["auth", "status"]: print(json.dumps({"loggedIn": True})); sys.exit()
assert sys.argv[sys.argv.index("--tools") + 1] == "", "it must have no tools"

def say(text, error=False): print(json.dumps({"type": "result", "subtype": "success", "is_error": error, "result": text, "total_cost_usd": .5, "usage": {"input_tokens": 10, "cache_creation_input_tokens": 90, "cache_read_input_tokens": 1000, "output_tokens": 200}}), flush=True)

task, name, turns = sys.argv[sys.argv.index("--system-prompt") + 1], "", 0
for line in sys.stdin:
    content = json.loads(line)["message"]["content"]; text, pictures = content[0]["text"], len(content) - 1; turns += 1
    if found := re.search(r'"title": "(.*?)"', text): name = found[1]
    kind = "check" if "You check photos" in task else "model" if "You model" in task else "probe"
    with open(HERE / "calls", "a") as log: log.write(f"{kind} {name} {turns} {pictures}\n")
    if (HERE / "empty").exists(): say("You've hit your session limit", True)
    elif kind == "probe": say("OK")
    elif kind == "check":
        if "Mumbling" in name and turns == 1: say("Well, I think they are fine.")
        else: say(json.dumps({"verdict": "poor" if "Dark" in name else "fair" if "Mumbling" in name else "good", "photos": [] if "Dark" in name else [2], "why": "Because"}))
    elif "Breaking" in name: say("This can't be read", True)
    elif turns == 1:
        assert pictures == 1, "only the photo that was chosen"
        say("```json\n" + json.dumps(CHAPEL | {"name": json.loads(text.split("\n\n")[1])["name"]}) + "\n```")
    else: say("DONE")
