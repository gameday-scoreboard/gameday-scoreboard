#!/usr/bin/env bash
# Add the beta channel to an assembled site from the rolling beta-firmware
# prerelease, which publish-beta in build.yml refreshes from the beta branch:
# site/firmware/<variant>-beta/ for panels with "Follow beta" on.
#
# A site without a board's beta leaves its panels with Follow beta on
# finding no update, so when either board's beta is missing (no
# prerelease, GitHub not answering after retries, a zip that doesn't
# check out) this exits 1 with the reason and the site keeps its last
# deploy.
# --release is for a release's deploy, which must not wait on the beta:
# it exits 0 and the site goes out without the missing beta, and it puts
# the reason in the step's `missing` output, so a step after the release
# fails the run.
# Usage: scripts/add_beta_channel.sh [--release] <site dir>
#        scripts/add_beta_channel.sh --selftest
set -uo pipefail

here=$(cd "$(dirname "$0")" && pwd)

# Run this script against a stub gh that serves zips from a folder.
selftest() {
  local t bad=0
  t=$(mktemp -d)
  trap 'rm -rf "$t"' RETURN
  mkdir -p "$t/bin" "$t/good"
  cat > "$t/bin/gh" <<'STUB'
#!/usr/bin/env bash
# gh release view|download beta-firmware --repo R [-p FILE -D DIR ...]
echo "$*" >> "$ASSETS.calls"
[ -d "$ASSETS" ] || { echo "release not found" >&2; exit 1; }
if [ "$2" = view ]; then
  # $ASSETS.down holds how many more reads GitHub fails.
  n=$(cat "$ASSETS.down" 2>/dev/null || echo 0)
  [ "$n" -gt 0 ] || exit 0
  echo $((n - 1)) > "$ASSETS.down"
  echo "HTTP 502: Bad Gateway" >&2
  exit 1
fi
if [ -f "$ASSETS.blip" ]; then rm "$ASSETS.blip"; echo "connection reset" >&2; exit 1; fi
while [ $# -gt 0 ]; do
  case "$1" in -p) file=$2 ;; -D) to=$2 ;; esac
  shift
done
cp "$ASSETS/$file" "$to/" 2>/dev/null || { echo "no assets match the file pattern" >&2; exit 1; }
STUB
  # retry.sh's waits
  printf '#!/bin/sh\n' > "$t/bin/sleep"
  chmod +x "$t/bin/gh" "$t/bin/sleep"

  # pack <board> <version> <zip folder>
  pack() {
    local d="$t/pack/$1-beta" md5 sha
    rm -rf "$t/pack"
    mkdir -p "$d"
    echo "$1 $2" > "$d/a.ota.bin"
    md5=$(md5sum < "$d/a.ota.bin" | cut -d' ' -f1)
    sha=$(sha256sum < "$d/a.ota.bin" | cut -d' ' -f1)
    echo "{\"version\":\"$2\",\"builds\":[{\"ota\":{\"path\":\"a.ota.bin\",\"md5\":\"$md5\",\"sha256\":\"$sha\"}}]}" > "$d/manifest.json"
    (cd "$t/pack" && python3 -m zipfile -c "$3/firmware-$1-beta.zip" "$1-beta")
  }
  # try <name> <zip folder> <exit code> <boards on the site> <reason> [--release]
  # The reason is a pattern the log has, or "-" for a run with nothing missing.
  try() {
    local code=0 got said
    rm -rf "$t/site" "$t/out"
    mkdir -p "$t/site/firmware"
    PATH="$t/bin:$PATH" ASSETS=$2 GITHUB_REPOSITORY=o/r GITHUB_OUTPUT="$t/out" \
      bash "$here/add_beta_channel.sh" ${6:+"$6"} "$t/site" > "$t/log" 2>&1 || code=$?
    got=$(ls "$t/site/firmware" | xargs)
    # Every missing beta is an error with its reason, and a release's
    # deploy also hands the reason to the step that fails the run.
    if [ "$5" = - ]; then
      ! grep -q '::error::' "$t/log" && [ ! -s "$t/out" ] && said=1 || said=0
    elif [ -n "${6:-}" ]; then
      grep -q "::error::.*$5" "$t/log" && grep -q "^missing=.*$5" "$t/out" && said=1 || said=0
    else
      grep -q "::error::.*$5" "$t/log" && [ ! -s "$t/out" ] && said=1 || said=0
    fi
    if [ "$code" = "$3" ] && [ "$got" = "$4" ] && [ $said = 1 ]; then
      echo "ok   $1"
    else
      echo "BAD  $1: exit $code with '$got', want $3 with '$4' and the reason '$5'"
      cat "$t/log"
      cat "$t/out" 2>/dev/null
      bad=1
    fi
  }

  pack moonhub75 2026.12.0-beta.7 "$t/good"
  pack waveshare 2026.12.0-beta.7 "$t/good"
  cp -r "$t/good" "$t/no-waveshare" && rm "$t/no-waveshare/firmware-waveshare-beta.zip"
  cp -r "$t/good" "$t/no-moonhub75" && rm "$t/no-moonhub75/firmware-moonhub75-beta.zip"
  cp -r "$t/good" "$t/mixed"
  pack waveshare 2026.12.0-beta.6 "$t/mixed"

  local both="moonhub75-beta waveshare-beta"
  try "site deploy, both boards" "$t/good" 0 "$both" -
  try "site deploy, no Waveshare zip" "$t/no-waveshare" 1 "moonhub75-beta" "no beta for: waveshare"
  try "site deploy, no MoonHub75 zip" "$t/no-moonhub75" 1 "waveshare-beta" "no beta for: moonhub75"
  try "site deploy, boards on different betas" "$t/mixed" 1 "moonhub75-beta" "no beta for: waveshare"
  try "site deploy, no prerelease" "$t/none" 1 "" "release not found"
  touch "$t/good.blip"
  try "site deploy, one download fails once" "$t/good" 0 "$both" -
  [ ! -f "$t/good.blip" ] || { echo "BAD  the failed download never ran"; bad=1; }
  echo 3 > "$t/good.down"
  try "site deploy, GitHub fails the prerelease read 3 times" "$t/good" 0 "$both" -
  echo 4 > "$t/good.down"
  try "site deploy, GitHub fails the prerelease read every time" "$t/good" 1 "" "HTTP 502"
  try "release, both boards" "$t/good" 0 "$both" - --release
  try "release, no Waveshare zip" "$t/no-waveshare" 0 "moonhub75-beta" "no beta for: waveshare" --release
  try "release, no prerelease" "$t/none" 0 "" "release not found" --release
  echo 4 > "$t/good.down"
  try "release, GitHub fails the prerelease read every time" "$t/good" 0 "" "HTTP 502" --release
  return $bad
}

if [ "$1" = --selftest ]; then
  selftest
  exit
fi

release=0
if [ "$1" = --release ]; then
  release=1
  shift
fi
site=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# End the run when a board's beta is missing, saying why.
missing() {
  if [ $release = 1 ]; then
    echo "::error::This release's site goes out without the Follow beta channel, because $1. Panels with Follow beta on find no update until the site is deployed again: run the Site workflow on main."
    [ -z "${GITHUB_OUTPUT:-}" ] || echo "missing=$1" >> "$GITHUB_OUTPUT"
    exit 0
  fi
  echo "::error::The site would go out without the Follow beta channel, because $1. This deploy stops here and the site keeps its last deploy."
  exit 1
}

download() {
  bash "$here/retry.sh" gh release download beta-firmware --repo "$GITHUB_REPOSITORY" -p "firmware-$1-beta.zip" -D "$tmp" --clobber
}

# One failed read must not cost the site its beta, so it is retried.
if ! bash "$here/retry.sh" gh release view beta-firmware --repo "$GITHUB_REPOSITORY" --json tagName --jq .tagName 2> "$tmp/view.err"; then
  cat "$tmp/view.err" >&2
  missing "reading the beta-firmware prerelease failed 4 times ($(tail -n1 "$tmp/view.err"))"
fi
# unzip -d makes only the last directory, not firmware/ above it.
mkdir -p "$tmp/firmware"
ok=1
for v in moonhub75; do
  if ! download "$v" ||
     ! unzip -q -o "$tmp/firmware-$v-beta.zip" -d "$tmp/firmware"; then
    ok=0
  fi
done
if [ $ok = 1 ] && VARIANTS=moonhub75-beta bash "$here/check_site_firmware.sh" --follow-beta "$tmp"; then
  for v in moonhub75; do
    rm -rf "$site/firmware/$v-beta"
    cp -r "$tmp/firmware/$v-beta" "$site/firmware/$v-beta"
  done
  echo "Follow beta channel: $(jq -r .version "$site/firmware/moonhub75-beta/manifest.json")"
else
  echo "::warning::The beta-firmware prerelease has no Follow beta builds, or they don't check out; this deploy leaves them out."
fi

# Waveshare's Follow beta goes on by itself: prereleases published before
# publish-beta built it have no Waveshare file, and that mustn't take the
# other boards' channel down. It has to be the same beta as theirs.
want=$(jq -r .version "$tmp/firmware/moonhub75-beta/manifest.json" 2>/dev/null || true)
if download waveshare &&
   unzip -q -o "$tmp/firmware-waveshare-beta.zip" -d "$tmp/firmware" &&
   VARIANTS=waveshare-beta bash "$here/check_site_firmware.sh" --follow-beta "$tmp" "$want"; then
  rm -rf "$site/firmware/waveshare-beta"
  cp -r "$tmp/firmware/waveshare-beta" "$site/firmware/waveshare-beta"
  echo "Waveshare Follow beta channel: $(jq -r .version "$site/firmware/waveshare-beta/manifest.json")"
else
  echo "::warning::The beta-firmware prerelease has no Waveshare Follow beta build, or it doesn't check out; Waveshare panels with Follow beta on find no update."
fi
lost=""
for v in moonhub75 waveshare; do
  [ -f "$site/firmware/$v-beta/manifest.json" ] || lost="$lost $v"
done
[ -z "$lost" ] || missing "the site has no beta for:$lost"
exit 0
