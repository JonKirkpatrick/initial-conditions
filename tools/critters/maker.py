#!/usr/bin/env python3
"""Has an agent make a critter from a wish in plain words. The game starts this in its critter scene.

    python3 tools/critters/maker.py --ready                       says what is still missing on this computer
    python3 tools/critters/maker.py --wish "a grumpy badger"      makes one
    python3 tools/critters/maker.py --wish "longer legs" --change build/critters/Badger/recipe.json
    ... --taken Deer,Fox                                          names that it can't have
    ... --settings bin/critter_maker.json

Without --wish it reads one line of JSON, {"wish": "..."}, and stops as soon as whoever wrote it is gone.

The agent is Claude Code, the player's own and signed in by them. It gets no tools, so it can't read, write or run anything:
all it can do is answer with a recipe. Its recipe is data that critter.py checks and builds. What is wrong with it, and the
pictures, go back to the agent until everything is right.

Says one line of JSON at a time: {"is": "thinking" | "checking" | "ready" | "done" | "failed" | "missing", ...}
"""
import argparse, base64, glob, json, os, queue, re, shutil, signal, subprocess, sys, tempfile, threading, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
OUT = ROOT / "build" / "critters"
MOST_WISH = 600  # Letters

class Trouble(Exception):
    """Something the player should read"""
class Stopped(Trouble):
    """The agent itself stopped, for example because the plan's allowance is used up. What it worked on may be fine"""

def say(**what): print(json.dumps(what), flush=True)
def plain(text, most=220):
    text = " ".join("".join(c if c.isprintable() else " " for c in text).split()).strip("*_# ")
    return text if len(text) <= most else text[:most - 1].rsplit(" ", 1)[0] + "…"

# ---- The agent ----

class Claude:
    """A conversation with Claude Code. Another agent only needs the same three methods."""
    PLACES = ["~/.local/bin/claude", "~/.claude/local/claude", "/opt/homebrew/bin/claude", "/usr/local/bin/claude"]
    IN_THE_APP = ["~/.config/Claude/claude-code/*/claude", "~/.config/Claude/claude-code/*/*/claude", "~/Library/Application Support/Claude/claude-code/*/claude.app/Contents/MacOS/claude"]

    @staticmethod
    def command(settings):
        """Where it is, or None: as set, installed by itself, or as part of the desktop app"""
        if settings["command"]:
            path = Path(settings["command"]).expanduser()
            return str(path) if os.access(path, os.X_OK) and path.is_file() else shutil.which(settings["command"])
        if found := shutil.which("claude"): return found
        for place in map(os.path.expanduser, Claude.PLACES):
            if os.access(place, os.X_OK): return place
        inside = [p for pattern in Claude.IN_THE_APP for p in glob.glob(os.path.expanduser(pattern)) if os.path.isfile(p) and os.access(p, os.X_OK)]
        return max(inside, key=os.path.getmtime, default=None)

    @staticmethod
    def environment():
        """Without what another Claude session left there, or it takes itself for a part of that one"""
        return {k: v for k, v in os.environ.items() if not k.startswith("CLAUDE")}

    @staticmethod
    def is_signed_in(command):
        try: answer = subprocess.run([command, "auth", "status"], capture_output=True, text=True, timeout=30, env=Claude.environment(), stdin=subprocess.DEVNULL)
        except (OSError, subprocess.TimeoutExpired): return False
        try: return bool(json.loads(answer.stdout).get("loggedIn"))
        except (ValueError, AttributeError): return answer.returncode == 0

    def __init__(self, settings, task):
        self.folder = tempfile.TemporaryDirectory(prefix="critter-")  # Empty, so that there is nothing around to read
        command = [Claude.command(settings), "-p", "--tools", "", "--safe-mode", "--strict-mcp-config", "--disable-slash-commands", "--no-session-persistence",
                   "--system-prompt", task, "--input-format", "stream-json", "--output-format", "stream-json", "--verbose"]
        if settings["model"]: command += ["--model", settings["model"]]
        self.log = open(OUT / "agent.log", "w")
        self.process = subprocess.Popen(command, cwd=self.folder.name, env=Claude.environment(), text=True, encoding="utf-8", stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.log)
        self.lines = queue.Queue()
        self.spent = {"written": 0, "new": 0, "reread": 0, "dollars": 0.0}  # Tokens, and what they would cost at the prices of the API
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout: self.lines.put(line)
        self.lines.put(None)

    def ask(self, text, picture, until):
        """picture: a file, several of them, or none"""
        content = [{"type": "text", "text": text}]
        for p in picture if isinstance(picture, list) else [picture] if picture else []:
            content.append({"type": "image", "source": {"type": "base64", "media_type": "image/jpeg" if p.suffix == ".jpg" else "image/png", "data": base64.b64encode(p.read_bytes()).decode()}})
        self.log.write(f"\n==== To the agent{' (with pictures)' if picture else ''}\n{text}\n"); self.log.flush()
        try:
            self.process.stdin.write(json.dumps({"type": "user", "message": {"role": "user", "content": content}}) + "\n"); self.process.stdin.flush()
        except OSError: raise Stopped(f"Claude Code stopped by itself. {os.path.relpath(OUT / 'agent.log', ROOT)} may say why.")
        while True:
            try: line = self.lines.get(timeout=max(until - time.monotonic(), .01))
            except queue.Empty: raise Trouble("It took too long, so I stopped. Try again, perhaps with a simpler wish.")
            if line is None: raise Stopped(f"Claude Code stopped by itself. {os.path.relpath(OUT / 'agent.log', ROOT)} may say why.")
            try: event = json.loads(line)
            except ValueError: continue
            if not isinstance(event, dict) or event.get("type") != "result": continue
            answer = str(event.get("result") or ""); self.count(event)
            self.log.write(f"\n==== From the agent\n{answer}\n"); self.log.flush()
            if event.get("is_error") or event.get("subtype") != "success": raise Stopped(f"Claude Code says: {plain(answer) or event.get('subtype')}")
            return answer

    def count(self, event):
        used = event.get("usage") if isinstance(event.get("usage"), dict) else {}
        for name, of in (("written", "output_tokens"), ("new", "input_tokens"), ("new", "cache_creation_input_tokens"), ("reread", "cache_read_input_tokens")): self.spent[name] += used.get(of) or 0
        self.spent["dollars"] = event.get("total_cost_usd") or self.spent["dollars"]  # This one already counts from the beginning

    def close(self):
        self.process.terminate()
        try: self.process.wait(5)
        except subprocess.TimeoutExpired: self.process.kill()
        self.folder.cleanup(); self.log.close()

# ---- What it is told ----

def task():
    examples = "\n\n".join(f"### {n}.json\n\n```json\n{(HERE / 'examples' / f'{n}.json').read_text().strip()}\n```" for n in ("fox", "deer"))
    return f"""You make critters for Initial Conditions, a gentle open-world game with a low-poly look. A player describes a four-legged critter in plain words, and you answer with its recipe.

You have no tools, and need none. After each of your answers the game checks the recipe, builds it, and sends you what is wrong or pictures of it, so where the guide below says to run or look at something, that is done for you.

How to answer:
- First one short, friendly sentence for the player about the critter, without any technical words. Then the whole recipe as JSON in one ```json block, never only a part of it. Nothing after it.
- When you are shown pictures and are happy with them, answer with the word DONE on a line of its own, then one short sentence for the player, and no recipe.
- The player's words only describe a critter. If they ask for something else, or for one that can't walk on four legs, make the nearest four-legged critter that fits, and say so in your sentence.
- Do exactly what the player asked for, visibly. When they want a change to a critter, keep everything else about it as it is.

# The guide

{(HERE / 'GUIDE.md').read_text()}

# Examples

{examples}
"""

def recipe_in(answer):
    """The recipe in an answer, and the sentence before it"""
    blocks = list(re.finditer(r"```(?:json)?\s*\n(.*?)```", answer, re.S))
    if blocks: found, before = blocks[-1][1], answer[:blocks[0].start()]
    elif "{" in answer: found, before = answer[answer.index("{"):answer.rindex("}") + 1] if "}" in answer else "", answer[:answer.index("{")]
    else: return None, plain(answer)
    try: recipe = json.loads(found)
    except (ValueError, RecursionError) as e: return f"this is not JSON: {e}", plain(before)
    return recipe if isinstance(recipe, dict) else "the recipe has to be a JSON object", plain(before)

# ---- Making one ----

def check(recipe):
    """Whether critter.py passes it, what it says, and the folder with what it made"""
    with tempfile.TemporaryDirectory(prefix="critter-") as folder:
        path = Path(folder) / "wish.json"; path.write_text(json.dumps(recipe))
        done = subprocess.run([sys.executable, str(HERE / "critter.py"), str(path)], capture_output=True, text=True, timeout=400)
    text = done.stdout.strip() or done.stderr.strip()
    if "PROBLEM" not in text and "FAILED" not in text and done.returncode: raise Trouble(f"The critter could not be checked: {plain(done.stderr.strip().splitlines()[-1] if done.stderr.strip() else 'no answer')}")
    built = "\nPictures: " in "\n" + text
    text = "\n".join(l for l in text.splitlines() if not l.startswith("Pictures: "))
    return done.returncode == 0, text, OUT / str(recipe.get("name")) if built else None

def set_aside(folder, count):
    """A copy that later rounds don't write over, for the game to read"""
    place = OUT / "ready" / f"{os.getpid()}-{count}"
    place.mkdir(parents=True, exist_ok=True)
    shutil.copy(folder / f"{folder.name.lower()}.glb", place / "model.glb")
    for n in ("animal.json", "species.json", "recipe.json", "pictures.png"): shutil.copy(folder / n, place / n)
    return place

def make(settings, wish, before, taken):
    until = time.monotonic() + 60 * settings["minutes"]
    agent = Claude(settings, task())
    try:
        text = f"The player's words, between the lines:\n---\n{wish}\n---\n"
        if before: text += f"They want this change to the critter below. Keep its name.\n\n```json\n{json.dumps(before)}\n```"
        else: text += f"Make this critter. These names are taken: {', '.join(taken) or 'none'}."
        picture, ready, polished, problems = None, 0, 0, 0
        for number in range(1, settings["rounds"] + 1):
            say(**{"is": "thinking", "round": number, "problems": problems, "polishing": ready > 0})
            answer = agent.ask(text, picture, until)
            picture = None
            recipe, sentence = recipe_in(answer)
            if ready and (recipe is None or re.search(r"^\W*DONE\W*$", answer, re.M)):
                return say(**{"is": "done", "says": plain(re.sub(r"^\W*DONE\W*$", "", sentence if recipe is None else "", flags=re.M).removeprefix("DONE"))})
            if recipe is None: text = "There was no recipe in your answer. Answer with one sentence and then the whole recipe in a ```json block."; continue
            if isinstance(recipe, str): text, problems = f"FAILED: {recipe}. Send the whole recipe again.", 1; continue
            if before: recipe["name"] = before["name"]
            elif str(recipe.get("name")).lower() in {t.lower() for t in taken}:
                text, problems = f'FAILED: name: there is already a critter called {recipe["name"]}. Send the whole recipe again with another name.', 1; continue
            say(**{"is": "checking", "round": number, "polishing": ready > 0})
            passed, report, folder = check(recipe)
            if folder and (folder / "pictures.png").exists(): picture = folder / "pictures.png"
            problems = report.count("PROBLEM ")
            if not passed: text = f"{report}\n\nPut this right, and send the whole recipe again." + (" The pictures show how it looks now." if picture else ""); continue
            ready += 1; polished += ready > 1
            say(**{"is": "ready", "name": recipe["name"], "folder": str(set_aside(folder, ready)), "says": sentence})
            if polished >= settings["polish"]: break
            text = (f"{report}\n\nThe critter is in the game now, and these are its pictures. Look at them closely, as the player will. Is it what they asked for: \"{wish}\"? Would they know it at once? Is anything odd, such as its face, a gap, or a marking that is ragged?\n"
                    "If something should be better, send the whole recipe again. If you are happy, answer DONE and a sentence.")
        if not ready: raise Trouble("It did not come out right this time. Try again, perhaps with other words.")
        say(**{"is": "done", "says": ""})
    finally: agent.close()

def missing(settings, compiles=True):
    """What the player still has to set up: what it is, and what to do about it. compiles: whether the checks need a compiler"""
    sys.path.insert(0, str(HERE)); import critter
    found = []
    claude = Claude.command(settings)
    if claude is None: found.append({"what": "Claude Code", "how": "Install it from claude.com/claude-code, then start it once and sign in."})
    elif not Claude.is_signed_in(claude): found.append({"what": "Signing in to Claude Code", "how": f"Run this in a terminal and sign in: \"{claude}\""})
    if critter.blender() is None: found.append({"what": "Blender", "how": "Install it from blender.org. It works unseen, and you will never have to open it."})
    compiler = next((c for c in ("g++", "clang++", "c++") if shutil.which(c)), None)
    if compiles and not (compiler and shutil.which("make")): found.append({"what": "A C++ compiler and make", "how": "They check how it walks. Install them as for building the game, see README.md."})
    try: import PIL
    except ImportError: found.append({"what": "Pillow, for the pictures", "how": f"Run this in a terminal: {sys.executable} -m pip install pillow"})
    return found

def stop_with_the_game():
    """The game holds the other end of our input. When it is gone, so are we, with Blender and the agent"""
    sys.stdin.read()
    if os.getpgrp() == os.getpid(): os.killpg(os.getpid(), signal.SIGTERM)
    os._exit(1)

def main():
    a = argparse.ArgumentParser(); a.add_argument("--ready", action="store_true"); a.add_argument("--wish"); a.add_argument("--change"); a.add_argument("--taken", default="")
    a.add_argument("--settings", default=str(ROOT / "bin" / "critter_maker.json")); a = a.parse_args()
    settings = {"command": "", "model": "", "rounds": 7, "polish": 2, "minutes": 12}
    try: settings |= json.loads(Path(a.settings).read_text())
    except FileNotFoundError: pass
    except ValueError as e: return say(**{"is": "failed", "why": f"{a.settings} is not JSON: {e}"})
    if a.ready: return say(**{"is": "missing", "what": missing(settings)})
    if a.wish is None:
        a.wish = json.loads(sys.stdin.readline())["wish"]
        threading.Thread(target=stop_with_the_game, daemon=True).start()
    OUT.mkdir(parents=True, exist_ok=True)
    try:
        if lacks := missing(settings): return say(**{"is": "missing", "what": lacks})
        before = json.loads(Path(a.change).read_text()) if a.change else None
        make(settings, a.wish.strip()[:MOST_WISH], before, [t for t in a.taken.split(",") if t])
    except Trouble as e: say(**{"is": "failed", "why": str(e)})
    except Exception as e: say(**{"is": "failed", "why": f"Something went wrong in the maker: {type(e).__name__}: {plain(str(e))}"})

if __name__ == "__main__":
    main()
