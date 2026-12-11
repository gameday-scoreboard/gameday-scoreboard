#!/usr/bin/env bash
# Add the beta channel to an assembled site from the rolling beta-firmware
# prerelease, which publish-beta in build.yml refreshes from the beta branch:
# site/firmware/<variant>-beta/ for panels with "Follow beta" on.
#
# Never fails a stable release or a docs change, which must not wait on the
# beta. With no beta yet, or one that doesn't check out, the site goes
# out without it (its panels then find no update) and the run shows a
# warning. Waveshare's goes on or stays off by itself.
# --required is for a deploy that a beta publish started: it exits 1 when
# either board's beta is missing, so the site keeps its last deploy.
# Usage: scripts/add_beta_channel.sh [--required] <site dir>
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
[ "$2" = view ] && exit 0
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
  # try <name> <zip folder> <exit code> <boards on the site> [--required]
  try() {
    local code=0 got
    rm -rf "$t/site"
    mkdir -p "$t/site/firmware"
    PATH="$t/bin:$PATH" ASSETS=$2 GITHUB_REPOSITORY=o/r \
      bash "$here/add_beta_channel.sh" ${5:+"$5"} "$t/site" > "$t/log" 2>&1 || code=$?
    got=$(ls "$t/site/firmware" | xargs)
    if [ "$code" = "$3" ] && [ "$got" = "$4" ]; then
      echo "ok   $1"
    else
      echo "BAD  $1: exit $code with '$got', want $3 with '$4'"
      cat "$t/log"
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
  try "beta publish, both boards" "$t/good" 0 "$both" --required
  try "beta publish, no Waveshare zip" "$t/no-waveshare" 1 "moonhub75-beta" --required
  try "beta publish, no MoonHub75 zip" "$t/no-moonhub75" 1 "waveshare-beta" --required
  try "beta publish, boards on different betas" "$t/mixed" 1 "moonhub75-beta" --required
  try "beta publish, no prerelease" "$t/none" 1 "" --required
  touch "$t/good.blip"
  try "beta publish, one download fails once" "$t/good" 0 "$both" --required
  [ ! -f "$t/good.blip" ] || { echo "BAD  the failed download never ran"; bad=1; }
  try "other deploy, both boards" "$t/good" 0 "$both"
  try "other deploy, no Waveshare zip" "$t/no-waveshare" 0 "moonhub75-beta"
  try "other deploy, no MoonHub75 zip" "$t/no-moonhub75" 0 "waveshare-beta"
  try "other deploy, no prerelease" "$t/none" 0 ""
  return $bad
}

if [ "$1" = --selftest ]; then
  selftest
  exit
fi

required=0
if [ "$1" = --required ]; then
  required=1
  shift
fi
site=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# End the run when a board's beta is missing: an error with --required.
missing() {
  if [ $required = 1 ]; then
    echo "::error::This deploy is for the beta and $1, so it stops here and the site stays as it is."
    exit 1
  fi
  exit 0
}

download() {
  bash "$here/retry.sh" gh release download beta-firmware --repo "$GITHUB_REPOSITORY" -p "firmware-$1-beta.zip" -D "$tmp" --clobber
}

if ! gh release view beta-firmware --repo "$GITHUB_REPOSITORY" >/dev/null 2>&1; then
  echo "No beta-firmware prerelease yet; the site has no beta channel."
  missing "there is no beta-firmware prerelease"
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
