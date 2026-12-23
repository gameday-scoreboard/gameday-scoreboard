#!/usr/bin/env bash
# Refuse to publish a site that would break updates: every variant's manifest
# must exist, match the release tag, name an update file, and point only at
# files that are there, whose md5 and sha256 match the manifest's and that
# were built for the board whose folder they are in.
# Usage: scripts/check_site_firmware.sh <site dir> <tag, e.g. v1.5.4>
#        scripts/check_site_firmware.sh --follow-beta <site dir> [version]
#        scripts/check_site_firmware.sh --selftest
# --follow-beta checks the beta for panels with "Follow beta" on
# (site/firmware/<variant>-beta/) instead: their versions end in
# -beta.<build>, the same for every variant, and match the given version if
# there is one. Set VARIANTS to check only some
# of a mode's folders (add_beta_channel.sh checks each Follow beta board alone).
set -euo pipefail

selftest() {
  local t bad=0
  t=$(mktemp -d)
  trap 'rm -rf "$t"' RETURN

  # image <file> <board>: the update addresses are all a real image is read for
  image() {
    printf '\351\0https://i.example/firmware/%s/manifest.json\0https://i.example/firmware/%s-beta/manifest.json\0' \
      "$2" "$2" > "$1"
  }
  # site <version> <folder suffix>: both boards, each with its own images
  site() {
    local v d
    rm -rf "$t/site"
    for v in moonhub75 waveshare; do
      d="$t/site/firmware/$v$2"
      mkdir -p "$d"
      image "$d/g.ota.bin" "$v"
      image "$d/g.factory.bin" "$v"
      manifest "$d" "$1"
    done
  }
  # manifest <folder> <version>: names the folder's files as they are now
  manifest() {
    local f md5=() sha=()
    for f in g.ota.bin g.factory.bin; do
      md5+=("$(md5sum "$1/$f" | cut -d' ' -f1)")
      sha+=("$(sha256sum "$1/$f" | cut -d' ' -f1)")
    done
    jq -n --arg v "$2" --arg m0 "${md5[0]}" --arg s0 "${sha[0]}" --arg m1 "${md5[1]}" --arg s1 "${sha[1]}" \
      '{version: $v, builds: [{ota: {path: "g.ota.bin", md5: $m0, sha256: $s0},
        parts: [{path: "g.factory.bin", offset: 0, md5: $m1, sha256: $s1}]}]}' > "$1/manifest.json"
  }
  # try <name> <exit code> <pattern the log has> <arguments>
  try() {
    local name=$1 want=$2 say=$3 code=0
    shift 3
    bash "$0" "$@" > "$t/log" 2>&1 || code=$?
    if [ "$code" = "$want" ] && grep -q -- "$say" "$t/log"; then
      echo "ok   $name"
    else
      echo "BAD  $name: exit $code, want $want and '$say'"
      cat "$t/log"
      bad=1
    fi
  }

  local w="$t/site/firmware/waveshare" m
  site 2026.12.2 ""
  try "a release, each board's own images" 0 "waveshare: manifest 2026.12.2" "$t/site" v2026.12.2
  try "the version before under the new tag" 1 "is version 2026.12.2, the release is 2026.12.3" "$t/site" v2026.12.3
  image "$w/g.ota.bin" moonhub75; manifest "$w" 2026.12.2
  try "the other board's update file" 1 "g.ota.bin in waveshare wasn't built for waveshare" "$t/site" v2026.12.2
  site 2026.12.2 ""; image "$w/g.factory.bin" moonhub75; manifest "$w" 2026.12.2
  try "the other board's factory image" 1 "g.factory.bin in waveshare wasn't built for waveshare" "$t/site" v2026.12.2
  for m in 'del(.builds[0].ota)' '.builds = []'; do
    site 2026.12.2 ""; jq "$m" "$w/manifest.json" > "$t/m"; mv "$t/m" "$w/manifest.json"
    try "a manifest after $m" 1 "waveshare/manifest.json names no update file" "$t/site" v2026.12.2
  done
  site 2026.12.2 ""; echo cut > "$w/g.ota.bin"
  try "a file that changed after its manifest" 1 "g.ota.bin in waveshare has md5" "$t/site" v2026.12.2
  site 2026.12.2 ""; rm "$w/g.ota.bin"
  try "a file that isn't there" 1 "points at g.ota.bin, which is not in the site" "$t/site" v2026.12.2
  site 2026.12.3-beta.9 -beta
  try "a beta, each board's own images" 0 "waveshare-beta: manifest" --follow-beta "$t/site" 2026.12.3-beta.9
  image "$w-beta/g.ota.bin" moonhub75; manifest "$w-beta" 2026.12.3-beta.9
  try "a beta with the other board's update file" 1 "wasn't built for waveshare" --follow-beta "$t/site"
  return $bad
}

case "$1" in
  --selftest)
    selftest
    exit
    ;;
  --follow-beta)
    site=$2
    dir="$site/firmware"
    variants="moonhub75-beta waveshare-beta"
    beta_mode=1
    want=${3:-}
    ;;
  *)
    site=$1
    dir="$site/firmware"
    variants="moonhub75 waveshare"
    beta_mode=0
    want=${2#v}
    ;;
esac
variants=${VARIANTS:-$variants}
fail=0

for v in $variants; do
  m="$dir/$v/manifest.json"
  if [ ! -f "$m" ]; then
    echo "::error::$m is missing"
    fail=1
    continue
  fi
  bad=0
  got=$(jq -r .version "$m")
  if [ $beta_mode = 1 ]; then
    # Beta: the given version, or else the first variant's, is the one
    # every variant must have.
    if ! [[ "$got" =~ -beta\.[0-9]+$ ]]; then
      echo "::error::$m is version $got, not a beta (<release>-beta.<build>)"
      bad=1
    fi
    beta=${beta:-${want:-$got}}
    if [ "$got" != "$beta" ]; then
      echo "::error::$m is version $got, not $beta"
      bad=1
    fi
  elif [ "$got" != "$want" ]; then
    echo "::error::$m is version $got, the release is $want"
    bad=1
  fi
  # Without one a panel finds no update, and the file checks below pass over nothing.
  if ! jq -e '(.builds | length > 0) and all(.builds[]; .ota.path)' "$m" > /dev/null; then
    echo "::error::$m names no update file"
    bad=1
  fi
  # One line per file: path, md5, sha256 ("-" when the manifest has none).
  files=$(jq -r '.builds[] | (.ota // empty), (.parts[]? // empty) | select(.path)
    | "\(.path) \(.md5 // "-") \(.sha256 // "-")"' "$m")
  while read -r f md5 sha; do
    [ -n "$f" ] || continue
    if [ ! -f "$dir/$v/$f" ]; then
      echo "::error::$m points at $f, which is not in the site"
      bad=1
      continue
    fi
    if [ "$md5" = - ] || [ "$sha" = - ]; then
      echo "::error::$m has no md5 or sha256 for $f"
      bad=1
      continue
    fi
    has=$(md5sum "$dir/$v/$f" | cut -d' ' -f1)
    if [ "$has" != "${md5,,}" ]; then
      echo "::error::$f in $v has md5 $has, $m says $md5"
      bad=1
    fi
    has=$(sha256sum "$dir/$v/$f" | cut -d' ' -f1)
    if [ "$has" != "${sha,,}" ]; then
      echo "::error::$f in $v has sha256 $has, $m says $sha"
      bad=1
    fi
    # Every image carries the address its board reads updates from. One built
    # with another board's name would drive the wrong pins here, or run and
    # then take that board's firmware as its next update.
    if ! grep -aqF "/firmware/${v%-beta}/manifest.json" "$dir/$v/$f"; then
      echo "::error::$f in $v wasn't built for ${v%-beta}: it doesn't read firmware/${v%-beta}/manifest.json"
      bad=1
    fi
  done <<< "$files"
  if [ $bad = 0 ]; then
    echo "$v: manifest $got, all files present with matching checksums"
  fi
  fail=$((fail | bad))
done

exit $fail
