#!/bin/sh
# test-web.sh - tests the website of AUCTION 2026

# start the server first (python server.py), then: sh test-web.sh

# These tests act like the browser: they send a request with curl and check
# the answer. A /game request goes through the whole chain:
#   curl -> server.py -> docker run -> auction (the C program) -> back to curl

# Types of testing:
#   smoke        does the website open at all?
#   api          do the server's addresses answer the way they should?
#   integration  do server.py, Docker and the C program work together?
#   functional   are the game rules applied through the website?
#   security     is dangerous input refused?
#   performance  is the answer fast enough?
#   load         many requests one after the other

URL="http://localhost:8000"
FAILED=0
ALLPASS="P/P/P/P/P/P/P/P/P/P/P/P/P/P/P"

# stop straight away if the server is not running
if ! curl -s "$URL/health" > /dev/null; then
  echo "The server is not running. Start it with: python server.py"
  exit 1
fi

# check "<name>" "<address>" "<text that must be in the answer>"
check() {
  answer=$(curl -s "$URL$2")
  if echo "$answer" | grep -qF -- "$3"; then
    echo "PASS: $1"
  else
    echo "FAIL: $1 -> expected to find '$3'"
    FAILED=1
  fi
}

# ---------- smoke ----------

check "[smoke] the home page opens" "/" "AUCTION 2026"
check "[smoke] the health check answers ok" "/health" "ok"

# ---------- api ----------

check "[api] /players sends the player list" "/players" "Jos Buttler"
check "[api] /players includes the base price" "/players" "\"base_price\""

players=$(curl -s "$URL/players" | grep -o '"id"' | wc -l)
if [ "$players" -eq 11 ]; then
  echo "PASS: [api] /players sends all 11 players"
else
  echo "FAIL: [api] /players sent $players players, expected 11"
  FAILED=1
fi

code=$(curl -s -o /dev/null -w "%{http_code}" "$URL/nothing-here")
if [ "$code" = "404" ]; then
  echo "PASS: [api] an unknown address answers 404"
else
  echo "FAIL: [api] an unknown address answered $code, expected 404"
  FAILED=1
fi

# ---------- integration ----------

check "[integration] a new game comes back from the C program" "/game?seed=7" "\"ok\": true"
check "[integration] the game waits for SDO Warriors" "/game?seed=7" "\"waiting\": {"
check "[integration] a full game has a winner" "/game?seed=7&moves=$ALLPASS" "\"finished\": true"

# ---------- functional ----------

check "[functional] SDO Warriors can bid the base price" "/game?seed=7&moves=2" "\"team\": 0, \"amount\": 2.0"
check "[functional] a bid below the base price is refused" "/game?seed=7&moves=0.5" "at least 2.00 million"
check "[functional] a second wicketkeeper is refused" "/game?seed=7&moves=35,P/1.5" "already has a player for WK"

# ---------- security ----------

# %3B is ; and %20 is a space: a shell command hidden in the moves must not run
check "[security] a shell command in the moves is refused" "/game?seed=7&moves=2%3Bls%20-la" "\"ok\": false"
check "[security] a seed with letters is refused" "/game?seed=abc" "\"ok\": false"

# ---------- performance ----------

seconds=$(curl -s -o /dev/null -w "%{time_total}" "$URL/game?seed=7&moves=$ALLPASS")
if awk "BEGIN { exit !($seconds < 3) }"; then
  echo "PASS: [performance] a full game is answered in $seconds seconds (limit 3)"
else
  echo "FAIL: [performance] a full game took $seconds seconds (limit 3)"
  FAILED=1
fi

# ---------- load ----------

ok=0
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
  if curl -s "$URL/game?seed=$i" | grep -q "\"ok\": true"; then
    ok=$((ok + 1))
  fi
done
if [ "$ok" -eq 20 ]; then
  echo "PASS: [load] 20 games in a row all answered"
else
  echo "FAIL: [load] only $ok of 20 games answered"
  FAILED=1
fi

if [ "$FAILED" -eq 0 ]; then
  echo "All website tests passed"
else
  echo "Some website tests failed"
fi
exit $FAILED
