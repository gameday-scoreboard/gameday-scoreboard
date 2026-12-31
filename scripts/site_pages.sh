#!/usr/bin/env bash
# Put the early page fixes on install.gameday-scoreboard.com.
#
# docs-current is main plus the few fixes that shouldn't wait for a release
# (docs/wiki/README.md, Publishing). Run from a full checkout of main: when
# docs-current has everything main has, docs/site is replaced with its copy.
# Nothing else is taken from it, so the firmware and these scripts stay main's.
#
# Otherwise docs/site stays main's, and each early fix to it that main lacks
# goes in $GITHUB_OUTPUT as missed: the live site loses those.
#
#   bash scripts/site_pages.sh
#   bash scripts/site_pages.sh --selftest
set -euo pipefail

BRANCH=docs-current

pick() {
  local code=0 ref=main missed="" sha source
  # 2 is "no such branch". Any other failure must stop the run.
  git ls-remote --exit-code --heads origin "refs/heads/$BRANCH" > /dev/null || code=$?
  if [ "$code" = 0 ]; then
    git fetch -q --no-tags origin "+refs/heads/$BRANCH:refs/remotes/origin/$BRANCH"
    if git merge-base --is-ancestor HEAD "origin/$BRANCH"; then
      ref=$BRANCH
      rm -rf docs/site
      git checkout -q "origin/$BRANCH" -- docs/site
    else
      for sha in $(git rev-list --no-merges --reverse "HEAD..origin/$BRANCH" -- docs/site); do
        # Each fix names the dev commit it was copied from (git cherry-pick -x).
        source=$(git log -1 --format=%B "$sha" | sed -nE 's/^\(cherry picked from commit ([0-9a-f]{40})\)$/\1/p' | tail -n1)
        if [ -n "$source" ] && git merge-base --is-ancestor "$source" HEAD 2> /dev/null; then continue; fi
        missed+="$(git log -1 --format='%h %s' "$sha"); "
      done
    fi
  elif [ "$code" != 2 ]; then
    echo "::error::Couldn't ask GitHub about $BRANCH (git ls-remote exited $code)."
    return 1
  fi
  echo "The pages are from $ref${missed:+, without: $missed}"
  echo "missed=$missed" >> "${GITHUB_OUTPUT:-/dev/null}"
}

selftest() {
  local bad=0 self
  self=$(realpath "$0")
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
  export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1

  # commit <file> <text> <message>
  commit() { mkdir -p "$(dirname "$1")"; echo "$2" > "$1"; git add -A; git commit -qm "$3"; }
  # check <what> <page wanted> <text the missed line has, or - for none>
  check() {
    local got page missed named=no code=0
    git clone -q -b main "$tmp/origin" "$tmp/run"
    : > "$tmp/out"
    # A process of its own: a function called before || ignores set -e.
    got=$(cd "$tmp/run" && GITHUB_OUTPUT="$tmp/out" bash "$self" 2>&1) || code=$?
    page=$(cat "$tmp/run/docs/site/index.html")
    missed=$(sed -n 's/^missed=//p' "$tmp/out")
    if [ "$3" = - ]; then [ -n "$missed" ] || named=yes; elif [[ "$missed" == *"$3"* ]]; then named=yes; fi
    if [ "$code" = 0 ] && grep -q '^missed=' "$tmp/out" && [ "$page" = "$2" ] && [ "$named" = yes ] && [ "$(cat "$tmp/run/firmware")" = main ] && [ ! -e "$tmp/run/docs/site/gone.html" ]; then
      echo "ok   $1"
    else
      echo "BAD  $1: exit $code, page $page, missed '$missed' ($got)"
      bad=1
    fi
    rm -rf "$tmp/run"
  }

  git init -q -b main "$tmp/origin"
  cd "$tmp/origin"
  echo main > firmware
  commit docs/site/index.html old "Release"
  check "no $BRANCH: main's pages" old -

  git checkout -qb dev
  commit docs/site/index.html fixed "Fix the price"
  local fix
  fix=$(git rev-parse HEAD)
  git checkout -qb "$BRANCH" main
  git cherry-pick -x "$fix" > /dev/null
  echo changed > firmware
  commit docs/wiki/page.md text "Fix a docs page"
  check "$BRANCH ahead of main: its pages, main's firmware" fixed -

  git checkout -q main
  commit other x "Hotfix"
  check "$BRANCH behind main: main's pages, the fix is named" old "Fix the price"

  git merge -q --no-edit dev
  check "a release with the fix: main's pages, nothing missed" fixed -

  git checkout -q "$BRANCH"
  git merge -q --no-edit main
  git rm -q docs/site/index.html
  commit docs/site/index.html again "Fix it again, copied by hand"
  git checkout -q main
  commit other y "Another hotfix"
  check "a fix with no source commit is named" fixed "copied by hand"

  git checkout -q "$BRANCH"
  git merge -q --no-edit main
  git checkout -q main
  check "$BRANCH caught up: its pages again" again -

  commit docs/site/gone.html x "A page"
  git checkout -q "$BRANCH"
  git merge -q --no-edit main
  git rm -q docs/site/gone.html
  git commit -qm "Take the page down"
  git checkout -q main
  check "a page $BRANCH took down is gone" again -

  git clone -q -b main "$tmp/origin" "$tmp/run"
  git -C "$tmp/run" remote set-url origin "$tmp/nowhere"
  if (cd "$tmp/run" && bash "$self" > "$tmp/out" 2>&1) || ! grep -q "Couldn't ask GitHub" "$tmp/out"; then
    echo "BAD  GitHub doesn't answer: the run must stop"
    bad=1
  else
    echo "ok   GitHub doesn't answer: the run stops"
  fi

  cd /
  return "$bad"
}

case "${1:-}" in
  --selftest) selftest ;;
  "") pick ;;
  *) echo "usage: site_pages.sh [--selftest]"; exit 2 ;;
esac
