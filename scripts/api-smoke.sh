#!/usr/bin/env bash
# =====================================================================
#  api-smoke.sh — exercises the SOCIALY HTTP API end to end.
#
#  Boots the real C++ core on a free port and asserts, through HTTP only,
#  that every data structure is reachable: hash table (auth/lookup), graph
#  (friendships, BFS degrees, DFS components), linked lists (likes,
#  comments), max heap (feed/trending/popular), trie (autocomplete),
#  BST (directory), bubble sort (leaderboards), linear search, and the
#  undo stack.
#
#  Usage: bash scripts/api-smoke.sh
# =====================================================================
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT" || exit 1

PORT="${SMOKE_PORT:-8099}"
BIN="cpp/core/socialy_core"
BASE="http://127.0.0.1:${PORT}/api/v1"
JAR_A="$(mktemp)"; JAR_B="$(mktemp)"; LOG="$(mktemp)"
FAILED=0

pass() { printf '  ok    %s\n' "$1"; }
fail() { printf '  FAIL  %s\n' "$1"; FAILED=1; }
check() { if [ "$2" = "$3" ]; then pass "$1"; else fail "$1 (got '$2', want '$3')"; fi }
checktrue() { if [ "$2" = "true" ]; then pass "$1"; else fail "$1 (got '$2')"; fi }

if [ ! -x "$BIN" ]; then
  echo "building core..."
  make -C cpp/core >/dev/null || { echo "core build failed"; exit 1; }
fi

# ---- boot -----------------------------------------------------------
unset DATABASE_URL
PORT="$PORT" CORE_PORT="$PORT" "$BIN" >"$LOG" 2>&1 &
SRV=$!
cleanup() { kill "$SRV" 2>/dev/null; wait "$SRV" 2>/dev/null; rm -f "$JAR_A" "$JAR_B" "$LOG"; }
trap cleanup EXIT

for _ in $(seq 1 60); do
  curl -fsS "$BASE/healthz" >/dev/null 2>&1 && break
  sleep 0.2
done

# ---- health + meta --------------------------------------------------
check "healthz reports the C++ core" "$(curl -fsS "$BASE/healthz" | jq -r '.core')" "c++17"
check "meta exposes 13 data structures" "$(curl -fsS "$BASE/meta" | jq -r '.structures | length')" "13"

# ---- auth (hash table + PBKDF2) -------------------------------------
A_ID=$(curl -fsS -c "$JAR_A" -X POST "$BASE/auth/signup" -H 'Content-Type: application/json' \
  -d '{"handle":"alice","name":"Alice Moreau","password":"secret123"}' | jq -r '.user.id')
[ -n "$A_ID" ] && [ "$A_ID" != "null" ] && pass "signup creates alice" || fail "signup creates alice"

B_ID=$(curl -fsS -c "$JAR_B" -X POST "$BASE/auth/signup" -H 'Content-Type: application/json' \
  -d '{"handle":"bob","name":"Bob Idris","password":"secret123"}' | jq -r '.user.id')
[ -n "$B_ID" ] && [ "$B_ID" != "null" ] && pass "signup creates bob" || fail "signup creates bob"

DUP=$(curl -s -o /dev/null -w '%{http_code}' -X POST "$BASE/auth/signup" -H 'Content-Type: application/json' \
  -d '{"handle":"alice","name":"Impostor","password":"secret123"}')
[ "$DUP" != "201" ] && pass "duplicate handle rejected ($DUP)" || fail "duplicate handle rejected"

BAD=$(curl -s -o /dev/null -w '%{http_code}' -X POST "$BASE/auth/login" -H 'Content-Type: application/json' \
  -d '{"handle":"alice","password":"wrong"}')
check "wrong password rejected" "$BAD" "401"

# ---- graph: friendship ----------------------------------------------
check "add friend returns ok" "$(curl -fsS -b "$JAR_A" -X POST "$BASE/friends/bob" | jq -r '.ok')" "true"
check "friendship is symmetric" "$(curl -fsS -b "$JAR_B" "$BASE/friends" | jq -r '.friends | length')" "1"
check "self-friend rejected" "$(curl -s -o /dev/null -w '%{http_code}' -b "$JAR_A" -X POST "$BASE/friends/alice")" "422"

# ---- posts, likes, comments (dynamic array + linked lists) ----------
PID=$(curl -fsS -b "$JAR_A" -X POST "$BASE/posts" -H 'Content-Type: application/json' \
  -d '{"content":"First light over the harbour."}' | jq -r '.post.id')
[ -n "$PID" ] && [ "$PID" != "null" ] && pass "post created (id $PID)" || fail "post created"

check "like registered" "$(curl -fsS -b "$JAR_B" -X POST "$BASE/posts/$PID/like" | jq -r '.likes')" "1"
check "duplicate like ignored" "$(curl -fsS -b "$JAR_B" -X POST "$BASE/posts/$PID/like" | jq -r '.likes')" "1"
check "comment stored" "$(curl -fsS -b "$JAR_B" -X POST "$BASE/posts/$PID/comments" -H 'Content-Type: application/json' \
  -d '{"text":"Beautiful shot."}' | jq -r '.comments')" "1"

# ---- feed (max heap over friend posts) ------------------------------
check "friend feed contains the post" "$(curl -fsS -b "$JAR_B" "$BASE/feed" | jq -r --argjson id "$PID" '[.posts[] | select(.id==$id)] | length')" "1"
check "feed marks the post liked" "$(curl -fsS -b "$JAR_B" "$BASE/feed" | jq -r --argjson id "$PID" '[.posts[] | select(.id==$id)][0].liked')" "true"

# ---- trending / popular / suggestions (max heap) --------------------
check "trending ranks the liked post first" "$(curl -fsS "$BASE/posts/trending?limit=3" | jq -r '.posts[0].id')" "$PID"
check "popular users ranked" "$(curl -fsS "$BASE/users/popular?limit=2" | jq -r '.users | length')" "2"

# ---- BFS degrees ----------------------------------------------------
check "degrees of separation = 1" "$(curl -fsS -b "$JAR_A" "$BASE/users/alice/degrees?to=bob" | jq -r '.steps')" "1"
check "BFS path endpoints" "$(curl -fsS -b "$JAR_A" "$BASE/users/alice/degrees?to=bob" | jq -r '.path | join(">")')" "alice>bob"

# ---- DFS components -------------------------------------------------
check "DFS finds one component" "$(curl -fsS "$BASE/graph/components" | jq -r '.groups[0].size')" "2"

# ---- trie + BST -----------------------------------------------------
check "trie autocomplete for 'ali'" "$(curl -fsS "$BASE/users/autocomplete?q=ali" | jq -r '.users[0].handle')" "alice"
check "BST directory sorted" "$(curl -fsS "$BASE/users/directory" | jq -r '.users[0].handle')" "alice"

# ---- linear search --------------------------------------------------
check "linear search counts comparisons" "$(curl -fsS "$BASE/users/search?q=bob" | jq -r '.comparisons')" "2"
check "linear search finds bob" "$(curl -fsS "$BASE/users/search?q=bob" | jq -r '.users[0].handle')" "bob"

# ---- bubble sort leaderboards ---------------------------------------
check "user leaderboard rows" "$(curl -fsS "$BASE/leaderboard/users?order=desc" | jq -r '.rows | length')" "2"
checktrue "bubble sort reports descending" "$(curl -fsS "$BASE/leaderboard/posts?order=desc" | jq -r '.descending')"

# ---- notifications (queue) ------------------------------------------
check "queue delivered friend notification" "$(curl -fsS -b "$JAR_B" "$BASE/notifications" | jq -r '.notifications | length > 0')" "true"

# ---- undo stack -----------------------------------------------------
UNDO=$(curl -fsS -b "$JAR_B" -X POST "$BASE/undo" | jq -r '.message')
[ -n "$UNDO" ] && [ "$UNDO" != "null" ] && pass "undo popped: $UNDO" || fail "undo popped"
check "undo emptied bob's stack" "$(curl -fsS -b "$JAR_B" -X POST "$BASE/undo" | jq -r '.remaining')" "0"

# ---- post edit + delete ---------------------------------------------
check "edit post" "$(curl -fsS -b "$JAR_A" -X PATCH "$BASE/posts/$PID" -H 'Content-Type: application/json' \
  -d '{"content":"Edited: first light over the harbour."}' | jq -r '.post.edited > 0')" "true"
check "delete post" "$(curl -fsS -b "$JAR_A" -X DELETE "$BASE/posts/$PID" | jq -r '.ok')" "true"
check "deleted post is gone" "$(curl -s -o /dev/null -w '%{http_code}' -b "$JAR_A" "$BASE/posts/$PID/comments")" "404"

# ---- session lifecycle ----------------------------------------------
check "session resolves /me" "$(curl -fsS -b "$JAR_A" "$BASE/me" | jq -r '.user.handle')" "alice"
curl -fsS -b "$JAR_A" -X POST "$BASE/auth/logout" >/dev/null
check "logout clears the session" "$(curl -s -o /dev/null -w '%{http_code}' -b "$JAR_A" "$BASE/me")" "401"

echo
if [ "$FAILED" -eq 0 ]; then echo "API SMOKE OK"; else echo "API SMOKE FAILED"; fi
exit "$FAILED"
