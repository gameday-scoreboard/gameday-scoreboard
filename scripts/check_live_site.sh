#!/usr/bin/env bash
# Fail when the install site isn't serving the manifests that were deployed.
# A Pages deploy can report success and change nothing (v1.4.3: the site kept
# serving v1.4.2, so no panel was offered the release), and another deploy can
# replace this one. Panels then stay on the old version with every job green.
#
# Every firmware/<variant>/manifest.json in the deployed folder, the beta
# channel's included, has to be on the site byte for byte. Comparing only the
# version would pass a release built again under the same number, whose
# checksums are new. The site's CDN may keep a copy for 10 minutes
# (Cache-Control: max-age=600), so it asks for 12.
# Usage: scripts/check_live_site.sh <deployed site dir>
#        scripts/check_live_site.sh --selftest
set -uo pipefail

url=https://install.gameday-scoreboard.com

# Run this script against a stub curl that serves a folder as the site.
selftest() {
  local t bad=0
  t=$(mktemp -d)
  trap 'rm -rf "$t"' RETURN
  mkdir -p "$t/bin"
  cat > "$t/bin/curl" <<'STUB'
#!/usr/bin/env bash
# curl -fsS --max-time N -o FILE URL. $LIVE.lag holds how many reads still get
# the site as it was before ($LIVE.old), $LIVE.down how many fail.
while [ $# -gt 0 ]; do
  case "$1" in -o) to=$2; shift ;; https://*) path=${1#https://*/}; path=${path%%\?*} ;; esac
  shift
done
from=$LIVE
for f in down lag; do
  n=$(cat "$LIVE.$f" 2>/dev/null || echo 0)
  [ "$n" -gt 0 ] || continue
  echo $((n - 1)) > "$LIVE.$f"
  if [ $f = down ]; then echo "connection reset" >&2; exit 56; fi
  from=$LIVE.old
  break
done
cp "$from/$path" "$to" 2>/dev/null || { echo "The requested URL returned error: 404" >&2; exit 22; }
STUB
  printf '#!/bin/sh\necho >> "$LIVE.waits"\n' > "$t/bin/sleep"
  chmod +x "$t/bin/curl" "$t/bin/sleep"

  # manifest <site> <variant> <version> <md5>
  manifest() {
    mkdir -p "$1/firmware/$2"
    echo "{\"version\":\"$3\",\"builds\":[{\"ota\":{\"path\":\"$3/a.ota.bin\",\"md5\":\"$4\"}}]}" > "$1/firmware/$2/manifest.json"
  }
  # try <name> <exit code> <waits> <pattern the log has>
  try() {
    local code=0 waits
    : > "$t/live.waits"
    PATH="$t/bin:$PATH" LIVE="$t/live" bash "$0" "$t/site" > "$t/log" 2>&1 || code=$?
    waits=$(wc -l < "$t/live.waits")
    if [ "$code" = "$2" ] && [ "$((waits))" = "$3" ] && grep -q "$4" "$t/log"; then
      echo "ok   $1"
    else
      echo "BAD  $1: exit $code after $((waits)) waits, want $2 after $3 and '$4'"
      cat "$t/log"
      bad=1
    fi
    rm -rf "$t/live" "$t"/live.*
    cp -r "$t/site" "$t/live"
  }

  local v
  for v in moonhub75 waveshare; do
    manifest "$t/site" $v 2026.12.2 new
    manifest "$t/before" $v 2026.12.1 old
  done
  manifest "$t/site" waveshare-beta 2026.12.3-beta.9 beta
  mkdir "$t/site/firmware/waveshare/2026.12.2"
  cp "$t/site/firmware/waveshare/manifest.json" "$t/site/firmware/waveshare/2026.12.2/"
  cp -r "$t/site" "$t/live"

  try "the deploy is live" 0 0 "Live: waveshare-beta 2026.12.3-beta.9"
  cp -r "$t/before" "$t/live.old"; echo 5 > "$t/live.lag"
  try "the CDN serves the version before for a while" 0 2 "Live: waveshare 2026.12.2"
  cp -r "$t/before" "$t/live.old"; echo 93 > "$t/live.lag"
  try "the CDN keeps the version before for all of its 10 minutes" 0 31 "Live: waveshare 2026.12.2"
  echo 1 > "$t/live.down"
  try "one read fails" 0 1 "Live: moonhub75 2026.12.2"
  rm -rf "$t/live"; cp -r "$t/before" "$t/live"
  try "the deploy changed nothing" 1 36 "::error::.*moonhub75 2026.12.1, not the 2026.12.2"
  manifest "$t/live" waveshare 2026.12.1 old
  try "one board stays on the version before" 1 36 "::error::.*waveshare 2026.12.1, not the 2026.12.2"
  manifest "$t/live" waveshare 2026.12.2 earlier-build
  try "an earlier build of the same version" 1 36 "::error::.*waveshare 2026.12.2, not the 2026.12.2"
  rm -r "$t/live/firmware/moonhub75"
  try "a board's folder is missing" 1 36 "::error::.*moonhub75 nothing, not the 2026.12.2"
  rm -rf "$t/site"; mkdir "$t/site"
  try "a folder with no manifests" 1 0 "::error::no firmware/"
  return $bad
}

if [ "$1" = --selftest ]; then
  selftest
  exit
fi

site=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
left=()
for m in "$site"/firmware/*/manifest.json; do
  [ -f "$m" ] || continue
  left+=("$(basename "$(dirname "$m")")")
done
if [ ${#left[@]} = 0 ]; then
  echo "::error::no firmware/<variant>/manifest.json under $site"
  exit 1
fi

for i in $(seq 1 37); do
  [ "$i" = 1 ] || sleep 20
  still=()
  for v in "${left[@]}"; do
    # The address panels read. A query string wouldn't get past the CDN's
    # cache: one never used before still got a copy 556 s old (2026-12-23).
    rm -f "$tmp/$v"
    curl -fsS --max-time 30 -o "$tmp/$v" "$url/firmware/$v/manifest.json"
    if cmp -s "$tmp/$v" "$site/firmware/$v/manifest.json"; then
      echo "Live: $v $(jq -r .version "$tmp/$v")"
    else
      still+=("$v")
    fi
  done
  left=("${still[@]}")
  [ ${#left[@]} -gt 0 ] || exit 0
done

for v in "${left[@]}"; do
  got=$(jq -r .version "$tmp/$v" 2>/dev/null) || got=""
  echo "::error::12 minutes after the deploy, ${url#https://} serves $v ${got:-nothing}, not the $(jq -r .version "$site/firmware/$v/manifest.json") that was deployed. Panels aren't offered it until this job is run again, which deploys the site again, and passes."
done
exit 1
