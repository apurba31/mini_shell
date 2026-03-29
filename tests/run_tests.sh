#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MSHELL="${ROOT}/mshell"

die() {
  echo "FAIL: $*" >&2
  exit 1
}

pass() {
  echo "ok: $*"
}

[[ -x "$MSHELL" ]] || die "mshell not built at $MSHELL"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# 1) echo
out="$(printf '%s\n' 'echo hello' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q hello || die "echo hello — expected hello in: $out"
pass "echo"

# 2) pipeline
out="$(printf '%s\n' 'echo pipe | cat' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q pipe || die "pipe — expected pipe in: $out"
pass "pipe"

# 3) stdout redirect
f="$tmp/out.txt"
printf '%s\n' "echo redir > $f" | "$MSHELL" >/dev/null 2>&1 || true
grep -q redir "$f" || die "redirect out — file missing content"
pass "redirect >"

# 4) append
fa="$tmp/a.txt"
printf '%s\n' "echo line1 > $fa" "echo line2 >> $fa" | "$MSHELL" >/dev/null 2>&1 || true
grep -q line1 "$fa" && grep -q line2 "$fa" || die "append >>"
pass "append >>"

# 5) stdin redirect
echo fromfile >"$tmp/in.txt"
out="$(printf '%s\n' "cat < $tmp/in.txt" | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q fromfile || die "redirect <"
pass "redirect <"

# 6) cd
out="$(printf '%s\n' "cd $tmp" '/bin/pwd' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q "$tmp" || die "cd — expected $tmp in: $out"
pass "cd"

# 7) quoted argument with space (double quotes)
out="$(printf '%s\n' 'echo "a b"' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q "a b" || die "quoted args"
pass "quotes"

# 8) parse error (unclosed quote) — shell prints error and keeps reading until EOF
out="$(printf '%s\n' 'echo "broken' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q 'parse error' || die "parse error — expected message in: $out"
pass "parse error unclosed quote"

# 9) multi-stage pipeline
out="$(printf '%s\n' 'echo x | cat | cat' | "$MSHELL" 2>&1)" || true
echo "$out" | grep -q x || die "multi pipe"
pass "multi pipe"

echo "All tests passed."
