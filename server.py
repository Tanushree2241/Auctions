# server.py - web server for AUCTION 2026
#
# The browser never decides anything itself: every bid of the computer teams
# comes from auction.c. The server only passes the moves in and the result out.
#
# Start:  python server.py         runs the C program in Docker (image auction:1.0)
#         AUCTION_MODE=local       runs the compiled program in this folder instead
#           Linux/Mac:   AUCTION_MODE=local python3 server.py
#           PowerShell:  $env:AUCTION_MODE="local"; python server.py
# Open:   http://localhost:8000

import csv
import json
import os
import subprocess
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

IMAGE = "auction:1.0"
PORT = 8000
HOST = os.environ.get("HOST", "localhost")
MODE = os.environ.get("AUCTION_MODE", "docker")      
HERE = os.path.dirname(os.path.abspath(__file__))

# on Windows gcc makes auction.exe, on Linux and Mac just auction
PROGRAM = "auction.exe" if os.name == "nt" else "auction"


def run_auction(seed, moves):
    if MODE == "local":
        command = [os.path.join(HERE, PROGRAM), seed]
    else:
        command = ["docker", "run", "--rm", IMAGE, seed]
    if moves:
        command.append(moves)
    return subprocess.run(command, capture_output=True, text=True, timeout=20, cwd=HERE)


def read_output(text):
    """Turns the lines printed by auction.c into a dictionary for the browser."""
    game = {"names": {}, "events": [], "waiting": None, "teams": [],
            "bought": [], "results": [], "winner": None}

    for line in text.splitlines():
        word = line.split()
        if not word:
            continue
        kind = word[0]

        if kind == "TEAMNAME":
            game["names"][int(word[1])] = line.split(" ", 2)[2]
        elif kind == "ROUND":
            game["events"].append({"type": "round", "round": int(word[1]),
                                   "player": int(word[2]), "base": float(word[3])})
        elif kind == "BID":
            game["events"].append({"type": "bid", "team": int(word[1]),
                                   "amount": float(word[2]), "delay": int(word[3])})
        elif kind == "SOLD":
            game["events"].append({"type": "sold", "player": int(word[1]),
                                   "team": int(word[2]), "price": float(word[3])})
        elif kind == "UNSOLD":
            game["events"].append({"type": "unsold", "player": int(word[1])})
        elif kind == "ACCELERATED":
            game["events"].append({"type": "accelerated", "count": int(word[1])})
        elif kind == "WAITING":
            # the last three numbers: which computer team is about to bid, how much, after how long
            game["waiting"] = {"round": int(word[1]), "player": int(word[2]),
                               "price": float(word[3]), "leader": int(word[4]),
                               "next": int(word[5]), "amount": float(word[6]), "delay": int(word[7])}
        elif kind == "TEAM":
            game["teams"].append({"team": int(word[1]), "money": float(word[2]),
                                  "players": [int(x) for x in word[4:]]})
        elif kind == "BOUGHT":
            game["bought"].append({"team": int(word[1]), "player": int(word[2]),
                                   "price": float(word[3])})
        elif kind == "RESULT":
            game["results"].append({"position": int(word[1]), "team": int(word[2]),
                                    "players": int(word[3]), "points": int(word[4]),
                                    "spent": float(word[5]), "left": float(word[6])})
        elif kind == "WINNER":
            game["winner"] = int(word[1])

    game["finished"] = game["winner"] is not None
    return game


class Handler(BaseHTTPRequestHandler):

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/":
            self.send_file("index.html", "text/html; charset=utf-8")
        elif url.path == "/players":
            self.send_players()
        elif url.path == "/game":
            self.send_game(parse_qs(url.query))
        elif url.path == "/health":
            self.send_text("ok")
        else:
            self.send_error(404)

    def send_bytes(self, body, content_type):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_text(self, text):
        self.send_bytes(text.encode(), "text/plain")

    def send_json(self, data):
        self.send_bytes(json.dumps(data).encode(), "application/json")

    def send_file(self, name, content_type):
        with open(os.path.join(HERE, name), "rb") as f:
            self.send_bytes(f.read(), content_type)

    def send_players(self):
        with open(os.path.join(HERE, "players.csv"), newline="", encoding="utf-8") as f:
            players = list(csv.DictReader(f))
        self.send_json({"players": players})

    def send_game(self, query):
        seed = query.get("seed", ["7"])[0]
        moves = query.get("moves", [""])[0]
        try:
            run = run_auction(seed, moves)
        except (FileNotFoundError, subprocess.TimeoutExpired) as problem:
            self.send_json({"ok": False, "error": "Could not run the auction program: %s" % problem})
            return

        if run.returncode != 0:
            self.send_json({"ok": False, "exit_code": run.returncode,
                            "error": run.stderr.strip() or "Something went wrong."})
            return

        game = read_output(run.stdout)
        game["ok"] = True
        self.send_json(game)

    def log_message(self, fmt, *args):
        print("[server] %s %s" % (self.command, self.path))


if __name__ == "__main__":
    print("Auction program runs in %s mode" % MODE)
    print("Open http://localhost:%d (Ctrl+C to stop)" % PORT)
    HTTPServer((HOST, PORT), Handler).serve_forever()
