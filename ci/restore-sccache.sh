#!/usr/bin/env bash
# CI-side: pull a preset's sccache disk cache from GHCR → restore into
# SCCACHE_DIR. Runs BEFORE `cmake --preset` (Configure), i.e. before anything
# can start the sccache server, because the cache directory must not be swapped
# out from under a running server.
#
# On MISS it exits 0 and the build simply compiles everything, populating an
# empty cache that the seed step then publishes. A compiler cache that is down
# must NEVER redden a lane whose build and tests pass.
#
# Requires oras on PATH (oras-project/setup-oras@v2) and SCCACHE_DIR set.
#
# Usage (from the library root, as the workflow's working directory):
#   ci/restore-sccache.sh windows-msvc-debug
set -uo pipefail

PRESET="${1:?usage: restore-sccache.sh <preset>}"
IMAGE="ghcr.io/catalinserafimescu/fixpp-sccache"

# shellcheck source=ci/sccache-cache-key.sh
. "$(dirname "$0")/sccache-cache-key.sh"
# 108 (S-R100): each stage's wall time is a `sccache-cache restore timing` line
# (sccache_timing); the total line counts from here.
T_START=$SECONDS

emit() { [ -n "${GITHUB_OUTPUT:-}" ] && echo "hit=$1" >> "$GITHUB_OUTPUT"; }
note() { echo "$1"; [ -n "${GITHUB_STEP_SUMMARY:-}" ] && echo "$1" >> "$GITHUB_STEP_SUMMARY"; }

: "${SCCACHE_DIR:?SCCACHE_DIR must be set (the workflow sets it job-wide)}"
DIR_POSIX="$(posixpath "$SCCACHE_DIR")"
mkdir -p "$DIR_POSIX"

if ! sccache_cache_key "$PRESET"; then
  echo "sccache-cache MISS ($PRESET, toolset unidentified) → building with an empty cache"
  emit false
  exit 0
fi
TAG="$SCCACHE_CACHE_TAG"
echo "sccache-cache: toolset $SCCACHE_CACHE_TOOLSET folded into the tag"

# The HIT path below does `rm -rf "$DIR_POSIX"`. Everything protecting that call
# lives OUTSIDE this script — the workflow happens to set `C:\sccache`. Make the
# guard local instead: a drive root converts to `/c` (or `/c/`), which
# `rm --preserve-root` does NOT protect the way it protects `/`, so a one-line
# workflow edit would recursively delete the runner's system drive. Require at
# least two path components below the root before anything destructive runs.
# `C:\sccache` → `/c/sccache`: two components, fine. `C:\` → `/c`: one, refused.
DIR_TRIMMED="${DIR_POSIX%/}"
case "$DIR_TRIMMED" in
  */*/?*) : ;;   # at least two components AND a non-empty leaf
  *)
    echo "::error::SCCACHE_DIR=${SCCACHE_DIR} resolves to '${DIR_POSIX}', which is at or directly below a filesystem root. Refusing to run: this script removes that directory on a cache hit, and 'rm -rf /c' is not something --preserve-root stops."
    exit 1 ;;
esac
case "$DIR_TRIMMED" in
  *..*) echo "::error::SCCACHE_DIR=${SCCACHE_DIR} contains '..'; refusing to use an unnormalised path as a removable directory."; exit 1 ;;
esac

sccache_archive_names "$PRESET"

# STAGE sits beside SCCACHE_DIR, not under $WORK, so the swap-in below is a
# rename on the same volume rather than a multi-GB copy across one. $WORK, which
# holds the pulled parts, is on the workspace drive (sccache_archive_workdir).
STAGE="$(sccache_stage_dir "$DIR_POSIX")"
WORK="$(sccache_archive_workdir)" || WORK=""
trap 'rm -rf "$WORK" "$STAGE"' EXIT
rm -rf "$STAGE"

# check_manifest <manifest> <part-prefix> <format, or '' for none>: the manifest's
# parts, each checked against it. Sets PARTS (their paths, in order) and returns 0;
# prints a MISS reason and returns 1. Every part's sha256 is recomputed from the
# file pulled and compared with the manifest's, so a part that is corrupt,
# truncated, missing or out of place is refused before anything is extracted.
check_manifest() {
  local m="$1" prefix="$2" format="$3" line idx name digest want n=0 t
  local pat="${prefix//./\\.}"
  PARTS=()
  command -v sha256sum >/dev/null 2>&1 || { echo "\`sha256sum\` is not on PATH"; return 1; }
  t=$SECONDS
  # One stream: the format line, when the format has one, is read off its front
  # (#773: a format's manifest opens with the line naming it; the 103 format has
  # none), then the entries. The manifest comes from the registry: every name must
  # be the fixed pattern at its own index, in order from 000, which also rules out
  # any path in it.
  {
    if [ -n "$format" ]; then
      IFS= read -r line || line=""
      [ "$line" = "format $format" ] || { echo "the manifest's first line is '$line', not 'format $format'"; return 1; }
    fi
    while IFS= read -r line || [ -n "$line" ]; do
      if ! printf '%s\n' "$line" | grep -Eq "^[0-9]{3} ${pat}[0-9]{3} [0-9a-f]{64}\$"; then
        echo "the manifest is malformed at entry $((n + 1))"; return 1
      fi
      idx="${line%% *}"; name="${line#* }"; digest="${name#* }"; name="${name%% *}"
      want="$(printf '%03d' "$n")"
      if [ "$idx" != "$want" ] || [ "$name" != "${prefix}${want}" ]; then
        echo "the manifest lists $name at index $idx where part $want belongs"; return 1
      fi
      if [ ! -f "$WORK/$name" ]; then
        echo "part $name, listed in the manifest, was not pulled"; return 1
      fi
      if [ "$(sha256sum < "$WORK/$name" | cut -d' ' -f1)" != "$digest" ]; then
        echo "part $name does not match the manifest"; return 1
      fi
      PARTS+=("$WORK/$name"); n=$((n + 1))
    done
  } < "$m"
  [ "$n" -gt 0 ] || { echo "the manifest lists no part"; return 1; }
  sccache_timing restore "checksum" "$t"
  return 0
}

# extract_tar_parts — the format the seed writes (#773): each part a complete tar,
# extracted into STAGE on its own, straight from its file. Prints a MISS reason
# and returns 1 on any failure; STAGE is then discarded by the caller.
extract_tar_parts() {
  local p t bytes rc
  check_manifest "$WORK/$SCCACHE_ARCHIVE_MANIFEST" "$SCCACHE_ARCHIVE_PART_PREFIX" "$SCCACHE_ARCHIVE_FORMAT" || return 1
  bytes="$(sccache_bytes "${PARTS[@]}")"
  mkdir -p "$STAGE" || { echo "could not create the staging directory"; return 1; }
  t=$SECONDS
  for p in "${PARTS[@]}"; do
    tar -xf "$p" -C "$STAGE"
    rc=$?
    if [ "$rc" != 0 ]; then
      sccache_timing restore "tar extract" "$t"
      echo "part ${p##*/} did not extract cleanly (tar -x exited $rc)"; return 1
    fi
    # Free each part's space as soon as it is extracted.
    rm -f "$p"
  done
  sccache_timing restore "tar extract" "$t"
  sccache_sizes restore "$bytes" "${#PARTS[@]}" "$STAGE"
  return 0
}

# extract_zst_parts — the 103 format (tasks T160): the parts, checked against the
# manifest, concatenated in its order, decompressed and extracted into STAGE.
# #773: no separate `zstd -t` pass before the extraction. The manifest check above
# has already proved each part's bytes, and every stage of the extraction's
# pipeline is checked below, so a stream zstd cannot decode still fails here.
extract_zst_parts() {
  local t bytes
  command -v zstd >/dev/null 2>&1 || { echo "\`zstd\` is not on PATH"; return 1; }
  check_manifest "$WORK/$SCCACHE_ARCHIVE_ZST_MANIFEST" "$SCCACHE_ARCHIVE_ZST_PART_PREFIX" "" || return 1
  bytes="$(sccache_bytes "${PARTS[@]}")"
  mkdir -p "$STAGE" || { echo "could not create the staging directory"; return 1; }
  t=$SECONDS
  cat "${PARTS[@]}" | zstd -q -dc | tar -xf - -C "$STAGE"
  local -a pipe=("${PIPESTATUS[@]}")
  sccache_timing restore "decompress + tar extract" "$t"
  [ "${pipe[*]}" = "0 0 0" ] || { echo "the archive did not extract cleanly (cat | zstd -d | tar -x exited ${pipe[*]})"; return 1; }
  sccache_sizes restore "$bytes" "${#PARTS[@]}" "$STAGE"
  # The parts are no longer needed; free their space before the swap.
  rm -f "${PARTS[@]}"
  return 0
}

# Extract into STAGE and swap in only on success — never straight into the live
# directory. Without `set -e` an unchecked extraction failure was invisible: a
# truncated archive (whose OCI digest is perfectly valid for its truncated
# bytes) extracts a prefix, returns non-zero, and the old code went on to emit
# `HIT` and `hit=true` over a partial cache. That is worse than a MISS in both
# directions — the summary records a restore that did not happen, and sccache
# serves from a directory nobody verified. Every leg of the condition is
# checked: the pull, the archive's presence, and the extraction itself.
miss_reason=""
pulled=no
if [ -n "$WORK" ]; then
  t=$SECONDS
  oras pull "$IMAGE:$TAG" -o "$WORK" >/dev/null 2>&1 && pulled=yes
  sccache_timing restore "oras pull" "$t"
fi
if [ -z "$WORK" ]; then
  note "sccache-cache MISS \`$TAG\` — no work directory for the pull; compiling with an empty cache"
  emit false
elif [ "$pulled" != yes ]; then
  # MISS: no cache published for this preset+toolset yet, the package is not
  # readable from this context, or GHCR is unreachable. All three are the same
  # disposition — compile from scratch.
  #
  # Deliberately NOT a ::warning:: the way the Conan miss is. There, a miss
  # means every PR leg rebuilds the whole OTel chain until a maintainer
  # reseeds, so it has to be loud. Here a miss is the pre-seed steady state on
  # any new toolset and costs only the speedup, never correctness — and
  # `sccache --show-stats` reports the resulting 0% hit rate on the same run,
  # so nothing is hidden by staying quiet.
  note "sccache-cache MISS \`$TAG\` → compiling with an empty cache"
  emit false
else
  # Format detection, by the names each format's seed writes (ci/sccache-cache-key.sh,
  # sccache_archive_names): the #773 manifest; else the 103 manifest; else the
  # legacy single-layer uncompressed tar a pre-103 seed wrote, read as before;
  # else nothing usable.
  if [ -f "$WORK/$SCCACHE_ARCHIVE_MANIFEST" ]; then
    miss_reason="$(extract_tar_parts)" || true
    [ -z "$miss_reason" ] || miss_reason="pulled, but $miss_reason"
  elif [ -f "$WORK/$SCCACHE_ARCHIVE_ZST_MANIFEST" ]; then
    miss_reason="$(extract_zst_parts)" || true
    [ -z "$miss_reason" ] || miss_reason="pulled, but $miss_reason"
  elif [ -f "$WORK/$SCCACHE_ARCHIVE_LEGACY" ]; then
    t=$SECONDS
    if { mkdir -p "$STAGE" && tar -xf "$WORK/$SCCACHE_ARCHIVE_LEGACY" -C "$STAGE"; }; then
      sccache_timing restore "tar extract (legacy archive)" "$t"
      sccache_sizes restore "$(sccache_bytes "$WORK/$SCCACHE_ARCHIVE_LEGACY")" 1 "$STAGE"
    else
      sccache_timing restore "tar extract (legacy archive)" "$t"
      miss_reason="pulled, but the legacy archive did not extract cleanly"
    fi
  else
    miss_reason="pulled, but the archive was missing"
  fi
  if [ -n "$miss_reason" ]; then
    # Same disposition as a plain miss: a cache we could not verify is a cache we
    # do not have. The partial tree is discarded rather than swapped in.
    rm -rf "$STAGE"
    note "sccache-cache MISS \`$TAG\` — ${miss_reason}. Treated as no cache; compiling from scratch."
    emit false
  else
    t=$SECONDS
    rm -rf "$DIR_POSIX"
    swapped=no
    mv "$STAGE" "$DIR_POSIX" && swapped=yes
    sccache_timing restore "swap into SCCACHE_DIR" "$t"
    if [ "$swapped" = yes ]; then
      note "sccache-cache HIT  \`$TAG\`  ($(du -sh "$DIR_POSIX" | cut -f1) restored)"
      emit true
    else
      # DIR_POSIX has already been removed, so recreate it empty rather than let
      # the server below start against a directory that may not exist.
      mkdir -p "$DIR_POSIX"
      note "sccache-cache MISS \`$TAG\` — restored tree could not be moved into ${SCCACHE_DIR}; compiling with an empty cache"
      emit false
    fi
  fi
fi

# Start the server on a KNOWN-ZERO counter. Nothing before this point starts one
# (`sccache --version` does not), so today the counters would be zero anyway —
# but "would be anyway" is not a property worth resting the headline measurement
# on, and any future step that touches sccache earlier would silently carry its
# requests into the reported hit rate. --zero-stats also proves here, before an
# 80-minute Build, that the server can start against the directory just restored.
#
# This IS allowed to redden the lane, unlike every other failure in this script.
# A server that will not start is not "the cache is down" — every `sccache
# cl.exe` invocation in the Build step would fail, so the choice is between
# failing here with a step name that says why and failing 3235 times later.
sccache --zero-stats >/dev/null || {
  echo "::error::sccache server would not start against ${SCCACHE_DIR}. Every compile in the Build step invokes it, so this is fatal rather than a lost speedup."
  exit 1
}
sccache_timing restore "total" "$T_START"
