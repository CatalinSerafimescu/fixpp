#!/usr/bin/env bash
# Single source of truth for the fixpp-sccache OCI tag.
#
# SOURCED (not executed) by BOTH seed-sccache.sh and restore-sccache.sh, for the
# same reason ci/conan-cache-key.sh exists: a key the two sides compute
# DIFFERENTLY is silently a permanent MISS, and a permanent MISS on a compiler
# cache is indistinguishable from "sccache didn't help" — the exact conclusion
# this probe is trying to measure.
#
# No `set` here on purpose: this is sourced, and a library must not mutate the
# caller's shell options.

# winpath / posixpath — sccache.exe and tar disagree about path syntax.
#
# sccache is a NATIVE Windows binary and needs `C:\...`; the msys `tar` that
# ships with Git Bash needs `/c/...`. These scripts run under Git Bash on the
# runner, so both conversions are needed and neither is optional. No-ops
# wherever cygpath is absent (i.e. every non-Windows lane), which keeps the
# scripts readable rather than branching on the platform.
winpath()   { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else printf '%s' "$1"; fi; }
posixpath() { if command -v cygpath >/dev/null 2>&1; then cygpath -u "$1"; else printf '%s' "$1"; fi; }

# sccache_cache_key <preset>
#
# Sets: SCCACHE_CACHE_TAG, SCCACHE_CACHE_TOOLSET.
# Returns 1 if the MSVC toolset cannot be identified.
#
# ── WHY THE TAG IS COARSE (preset + toolset) AND NOT CONTENT-HASHED ──────────
#
# The Conan tag hashes conanfile.py + the profile because a Conan package is
# opaque: a wrong HIT relinks against a foreign STL, which is what forced the
# 2026-07-19 revert (main 327d7665). sccache has no such failure mode. Its own
# entry hash covers the compiler binary, the full argument list and the
# PREPROCESSED source, so a stale entry cannot be mistakenly reused — it simply
# does not match, and the TU recompiles. Correctness is sccache's job here, not
# the tag's.
#
# That inverts the design goal. A content-hashed tag would MISS on every commit
# that touches the source, i.e. exactly the commits this cache exists to speed
# up. The tag therefore has to be as STABLE as possible so a PR leg can pull the
# cache main last published; sccache then decides, per TU, what still applies.
#
# ── WHY THE TOOLSET IS STILL IN THE TAG ──────────────────────────────────────
#
# Not for correctness — for cost. After a GitHub image bump, EVERY entry in a
# cache built by the old toolset misses internally (the compiler binary is part
# of sccache's hash), so restoring it downloads multiple GB to achieve nothing.
# Folding VCToolsVersion into the tag converts that slow useless HIT into a fast
# MISS, and the next push:main / dispatch republishes under the new tag.
#
# Note the asymmetry with Conan, and that it is deliberate: there, an
# unidentifiable toolset is a SAFETY failure and seed aborts. Here it is only an
# efficiency question, so both sides degrade to "no cache this run" — never
# fatal, because a compiler cache that is down must never redden a lane whose
# build and tests pass.
sccache_cache_key() {
  local preset="$1"

  # VCToolsVersion is the MSVC toolset (ships the STL, drives the ABI);
  # VSCMD_VER is the coarser VS *instance* version and is the fallback. Both are
  # exported by vcvars, so this must run AFTER egor-tensin/vs-shell — the same
  # ordering constraint ci/conan-cache-key.sh documents.
  SCCACHE_CACHE_TOOLSET="${VCToolsVersion:-${VSCMD_VER:-}}"

  if [ -z "$SCCACHE_CACHE_TOOLSET" ]; then
    echo "sccache-cache: neither VCToolsVersion nor VSCMD_VER is set for '$preset'." >&2
    echo "sccache-cache: run this AFTER egor-tensin/vs-shell." >&2
    return 1
  fi

  # OCI tags allow [A-Za-z0-9._-] and must not lead with '.' or '-', so a
  # dotted toolset (14.44.35207) needs no sanitizing. Kept as literal text
  # rather than hashed so the tag list in GHCR is readable: `sccache-
  # windows-msvc-asan-14.44.35207` says what it is without a lookup table.
  SCCACHE_CACHE_TAG="sccache-${preset}-${SCCACHE_CACHE_TOOLSET}"
}

# sccache_archive_names <preset>
#
# Sets: SCCACHE_ARCHIVE_FORMAT, SCCACHE_ARCHIVE_PART_PREFIX, SCCACHE_ARCHIVE_MANIFEST
# (the format the seed writes), SCCACHE_ARCHIVE_ZST_PART_PREFIX,
# SCCACHE_ARCHIVE_ZST_MANIFEST (the 103 format) and SCCACHE_ARCHIVE_LEGACY (the
# pre-103 single tar), which the restore still reads.
#
# The archive is split into parts, one OCI layer each, so that no layer passes
# GHCR's per-layer limit. The names live here because the seed and the restore
# must agree on them, for the same reason the tag does. The parts are
# `<prefix>000`, `<prefix>001`, …; the manifest lists each part's index, name and
# sha256, one per line, in that order.
#
# #773 — the format the seed writes: each part is a complete, uncompressed tar
# of a disjoint subset of the cache's files, so each part extracts on its own and
# nothing is piped. Its manifest's first line is `format <SCCACHE_ARCHIVE_FORMAT>`,
# so the manifest names the format it describes.
#
# 103 (tasks T160) — the format before it: one zstd-compressed tar, split into
# parts that only make a stream when concatenated in the manifest's order. A leg
# reads a tag in that format until a seed of the current format replaces it.
#
# Each format's names differ from every other format's, and from the pre-103
# single-layer name `sccache-<preset>.tar`, so a restore script that does not
# know a format finds no file of a name it reads and takes its "archive was
# missing" MISS rather than misreading the archive.
sccache_archive_names() {
  local preset="$1"
  SCCACHE_ARCHIVE_FORMAT="tar-parts-1"
  SCCACHE_ARCHIVE_PART_PREFIX="sccache-${preset}.tar.part-"
  SCCACHE_ARCHIVE_MANIFEST="sccache-${preset}.tar.manifest"
  SCCACHE_ARCHIVE_ZST_PART_PREFIX="sccache-${preset}.tar.zst.part-"
  SCCACHE_ARCHIVE_ZST_MANIFEST="sccache-${preset}.tar.zst.manifest"
  SCCACHE_ARCHIVE_LEGACY="sccache-${preset}.tar"
}

# sccache_archive_workdir
#
# Prints a new empty directory for the archive's parts. Under RUNNER_TEMP when the
# runner sets it (the workspace drive on the Windows runner, not the system drive
# that holds SCCACHE_DIR), else under the default temporary directory.
#
# 108 (S-R100): under the FIXED parent `<RUNNER_TEMP>/sccache-archive`, so that a
# step running before this directory exists can name it. tier2.yml's Windows
# Defender exclusion step names this parent and sccache_stage_dir's; a rename here
# is a rename there, and ci/test-sccache-archive.sh's `paths` cell checks both.
sccache_archive_workdir() {
  if [ -n "${RUNNER_TEMP:-}" ]; then
    local parent
    parent="$(posixpath "$RUNNER_TEMP")/sccache-archive"
    mkdir -p "$parent" && mktemp -d "$parent/XXXXXX"
  else
    mktemp -d
  fi
}

# sccache_stage_dir <sccache-dir-posix>
#
# Prints the restore's staging directory: under the fixed sibling
# `<SCCACHE_DIR>.restore`, on the same volume as SCCACHE_DIR so the swap-in is a
# rename, and a fixed name for the same reason as sccache_archive_workdir's parent.
sccache_stage_dir() {
  printf '%s.restore/%s' "${1%/}" "$$"
}

# sccache_timing <seed|restore> <stage> <start, in $SECONDS>
#
# 108 (S-R100): one wall-time line per stage, to stderr (never stdout: the restore
# calls it inside a command substitution whose stdout is its MISS reason) and to
# the step summary. A step cut by its timeout may not flush the summary; the log
# keeps the lines up to the cut. Seconds, from bash's $SECONDS.
sccache_timing() {
  local line="sccache-cache $1 timing — $2: $(( SECONDS - $3 )) s"
  echo "$line" >&2
  # Blank lines around it: the summary is markdown, where adjacent lines join.
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then printf '\n%s\n\n' "$line" >> "$GITHUB_STEP_SUMMARY"; fi
  return 0
}

# sccache_sizes <seed|restore> <archive-bytes> <parts> <cache-tree-dir>
#
# One line, to stderr and the step summary: the archive's bytes (the parts as
# pulled or pushed) and the cache tree it holds (regular files and the sum of
# their sizes, one walk). A failed walk is said, not read as 0.
sccache_sizes() {
  local tree t=$SECONDS
  tree="$(set -o pipefail; find "$4" -type f -printf '%s\n' | awk '{ n++; b += $1 } END { printf "%d files, %.0f bytes", n, b }')" \
    || tree="(not measured: the walk of $4 failed)"
  sccache_timing "$1" "tree walk (sizes)" "$t"
  local line="sccache-cache $1 sizes — archive $2 bytes in $3 part(s); cache tree $tree"
  echo "$line" >&2
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then printf '\n%s\n\n' "$line" >> "$GITHUB_STEP_SUMMARY"; fi
  return 0
}

# sccache_bytes <file>...: the files' total size in bytes.
sccache_bytes() {
  local f total=0
  for f in "$@"; do total=$(( total + $(wc -c < "$f") )); done
  printf '%s' "$total"
}
