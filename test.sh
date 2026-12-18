#!/bin/sh
# test.sh - tests the Docker image of AUCTION 2026

# Usage: sh test.sh [image]          (default image: auction:1.0)
#
# These tests do not look inside auction.c. They run the real container,
# give it a game, and check what it prints and the exit code it ends with:
#   0 = ok, 1 = wrong arguments, 2 = invalid bid, 3 = problem with players.csv


IMAGE="${1:-auction:1.0}"
FAILED=0

# stop straight away if Docker is not running or the image was not built,
# otherwise every test would fail for the wrong reason
if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
  echo "Image $IMAGE not found. Is Docker running? Build it with: docker build -t $IMAGE ."
  exit 1
fi

# a whole game where SDO Warriors never bids (P = out of the round)
ALLPASS="P/P/P/P/P/P/P/P/P/P/P/P/P/P/P"

# checkOutput "<name>" "<arguments>" "<text that must be in the output>"
checkOutput() {
  out=$(docker run --rm "$IMAGE" $2 2>&1)
  if echo "$out" | grep -qF -- "$3"; then
    echo "PASS: $1"
  else
    echo "FAIL: $1 -> expected to find '$3'"
    FAILED=1
  fi
}

# checkCode "<name>" "<arguments>" <expected exit code>
checkCode() {
  docker run --rm "$IMAGE" $2 > /dev/null 2>&1
  code=$?
  if [ "$code" -eq "$3" ]; then
    echo "PASS: $1 (exit code $code)"
  else
    echo "FAIL: $1 -> exit code $code, expected $3"
    FAILED=1
  fi
}

# ---------- normal games ----------

checkOutput "[smoke] a new game starts with player 1" "7" "ROUND 1 1 2.00"
checkOutput "[functional] the program stops and waits for SDO Warriors" "7" "WAITING 1 1"
checkOutput "[system] a full game ends with a winner" "7 $ALLPASS" "WINNER"
checkOutput "[system] the result lists every team" "7 $ALLPASS" "RESULT 3"
checkOutput "[functional] SDO Warriors can open the bidding at the base price" "7 2" "BID 0 2.00 0"
checkOutput "[functional] small letters work for moves" "7 p/p" "ROUND 3"
checkCode   "[functional] a valid game ends with exit code 0" "7 $ALLPASS" 0

# ---------- the money adds up ----------

# every RESULT line is: position team players points spent left
# spent + left must always be 35 million
out=$(docker run --rm "$IMAGE" 42 "$ALLPASS")
# (counted in cents, because adding decimals like 34.70 + 0.30 is not always exact)
sums=$(echo "$out" | awk '$1 == "RESULT" { if (int(($6 + $7) * 100 + 0.5) != 3500) print "wrong" }')
if [ -z "$sums" ] && echo "$out" | grep -q "RESULT"; then
  echo "PASS: [functional] spent + left is 35 million for every team"
else
  echo "FAIL: [functional] spent + left is not 35 million for every team"
  FAILED=1
fi

# the same seed and moves always give the same game
first=$(docker run --rm "$IMAGE" 5 "$ALLPASS")
second=$(docker run --rm "$IMAGE" 5 "$ALLPASS")
if [ -n "$first" ] && [ "$first" = "$second" ] && echo "$first" | grep -q "WINNER"; then
  echo "PASS: [regression] the same seed gives the same game"
else
  echo "FAIL: [regression] the same seed gave two different games"
  FAILED=1
fi

# ---------- invalid input ----------

checkCode   "[functional] a seed with letters is refused" "abc" 1
checkCode   "[functional] too many arguments are refused" "7 P extra" 1
checkCode   "[functional] a bid below the base price is refused" "7 0.5" 2
checkCode   "[functional] a bid with two decimals is refused" "7 2.25" 2
checkCode   "[functional] a bid of more than 35 million is refused" "7 36" 2
checkOutput "[functional] a second player for the same role is refused" "7 35,P/1.5" "already has a player for WK"
checkCode   "[functional] ...and it ends with exit code 2" "7 35,P/1.5" 2

# ---------- security ----------

# shell commands hidden in a move must be treated as a wrong bid, never run
checkCode   "[security] a move with a shell command inside is refused" "7 2;ls" 2
checkCode   "[security] a negative bid is refused" "7 -5" 2

user=$(docker inspect --format '{{.Config.User}}' "$IMAGE")
if [ "$user" = "65534:65534" ]; then
  echo "PASS: [security] the image does not run as root (user $user)"
else
  echo "FAIL: [security] the image should run as user 65534:65534, not '$user'"
  FAILED=1
fi

# ---------- performance and stress ----------

start=$(date +%s)
docker run --rm "$IMAGE" 7 "$ALLPASS" > /dev/null
seconds=$(( $(date +%s) - start ))
if [ "$seconds" -le 5 ]; then
  echo "PASS: [performance] a whole game takes $seconds seconds (limit 5)"
else
  echo "FAIL: [performance] a whole game took $seconds seconds (limit 5)"
  FAILED=1
fi

# far more moves than the program accepts: it must refuse them, not crash
many=$(printf 'W,%.0s' $(seq 1 80))
checkCode   "[stress] 80 moves in one round are refused with exit code 1" "7 $many" 1

# ---------- terminal game ----------

# without arguments the game starts in the terminal; with no keyboard input it says goodbye
out=$(docker run --rm "$IMAGE" < /dev/null)
if echo "$out" | grep -q "WELCOME TO AUCTION 2026"; then
  echo "PASS: [smoke] without arguments the terminal game starts"
else
  echo "FAIL: [smoke] without arguments the terminal game did not start"
  FAILED=1
fi

if [ "$FAILED" -eq 0 ]; then
  echo "All tests passed"
else
  echo "Some tests failed"
fi
exit $FAILED
