#!/usr/bin/env bash
# Regression pin for the sccache archive and its background save (#773; 103,
# tasks T160 before it). ci/seed-sccache.sh writes the cache's files as parts,
# each a complete uncompressed tar of a disjoint subset, plus a manifest whose
# first line names the format; ci/restore-sccache.sh checks every part against
# the manifest and extracts each part on its own. The restore still reads the
# 103 format (a zstd-compressed tar split into parts, a manifest with no format
# line) and the pre-103 single tar. ci/sccache-save-background.sh runs the seed
# detached and reports it. Shims `oras` (a directory per tag stands in for GHCR)
# and `sccache`, and drives COPIES of the real scripts and of tier2.yml, so a
# mutant can be applied to a copy and never to the tree.
#
# Cells, on a fixture cache of incompressible files in nested directories:
#   single     one part: seed, then restore into a cache holding a sentinel → HIT,
#              the restored tree equals the fixture, the manifest opens with the
#              format line, the seed's size line keeps its shape;
#   multi      several parts (SCCACHE_ARCHIVE_PART_BYTES, the seed's test seam,
#              set small), each no larger than the part size → HIT, tree equal;
#   tight      a part size at which tar's padding decides whether two files share
#              a part → HIT, every part within the size;
#   names      the registry after a seed holds no file of a name the 103 or the
#              pre-103 restore reads as an archive;
#   zst        a tag in the 103 format → HIT through the current restore, tree
#              equal, and no `zstd test` stage;
#   legacy     a tag holding only the pre-103 uncompressed `sccache-<preset>.tar`
#              → HIT by format detection, tree equal;
#   pre103     the pre-103 restore script (ci/fixtures/sccache-pre-103/) pulling a
#              new archive → its "archive was missing" MISS, exit 0;
#   corrupt / truncated / reordered  a part's bytes changed in place, a part
#              truncated, or two parts' contents swapped → the manifest's MISS
#              naming the part (with independent tars a swap would extract the
#              same tree, so only the manifest check refuses it);
#   zstcorrupt a 103-format part changed in place → the same manifest MISS;
#   format     the manifest's format line changed → the format MISS;
# Each stage prints its timing line and the sizes line (archive bytes counted here
# from the registry; the fixture's file count and bytes spelled out below), on the
# log and in the step summary. One fault per stage, each requiring the script's
# own failure line:
#   pullfail     no tag in the registry                       → the plain MISS;
#   tarextract   a part that is not a tar, its digest rewritten → that part's MISS;
#   zstextract   a 103-format part corrupted, its digest rewritten → the
#                extraction pipeline's MISS (no separate zstd -t pass catches it);
#   extract      a valid zstd stream of a non-tar payload, 103 format → the
#                extraction MISS;
#   swapfail     mv refuses the swap-in                       → the swap MISS;
#   seedtar / seedhash / seedpush  tar -c, sha256sum or oras push failing →
#                that stage's SEED FAILED line, nothing pushed;
#   seedbig      a file larger than one part (only entry1, whatever find's
#                order)                                       → SEED FAILED naming it;
#   seedover     the group bound undercounting (a copy edited to count data
#                bytes only) → the part-size check's SEED FAILED, nothing pushed;
#   seedempty    a cache with no file                         → nothing published, exit 0;
#   paths        the work and staging directories sit under the fixed parents
#                tier2.yml's Defender exclusion step names, and that step names them;
#   bg           with a slow tar, `start` returns only after the seed's local
#                stages (the local-done marker and the tree-walk timing line
#                exist) and before the upload ends, and writes nothing to
#                GITHUB_ENV; `wait` waits for the save, prints its log, appends
#                its summary lines, exits 0, and the tag is published;
#   bgfail       the save's push fails → `wait` exits 1 with its error line;
#   bgtimeout    the save does not end before the job's bound → `wait` exits 1
#                with its warning, promptly (and `start`, whose bound on the
#                local stages ran out, warned and returned 0);
#   bgstep       the same, before the step's own bound;
#   bgnone       no save was started → `wait` exits 0 and says so;
#   wiring       tier2.yml: the wait step's SCCACHE_SAVE_JOB_TIMEOUT_MIN repeats
#                the job's timeout-minutes and its SCCACHE_SAVE_STEP_TIMEOUT_MIN its
#                own, the wait step runs under !cancelled(), both steps carry the
#                publish guard and call the script, and no step writes
#                SCCACHE_DIR or SCCACHE_SERVER_PORT.
# Every MISS cell asserts exit 0, `hit=false`, its own MISS line (spelled out
# here, not read from the script) and that the sentinel in SCCACHE_DIR survives:
# nothing partial was swapped in.
#
# Then each mutant is applied to a fresh copy (a mutation that changes nothing is
# refused, by cmp) and its named cell must go RED:
#   M1 the restore extracts only the first part                    → multi
#   M2 the seed pushes only the first part (a layer dropped)        → multi
#   M3 the restore's per-part digest check deleted                  → corrupt, truncated, reordered, zstcorrupt
#   M4 the restore reads the legacy name as zstd                    → legacy
#   M5 the restore's `tar extract` timing line deleted              → multi
#   M6 the 103 extraction times itself BEFORE capturing PIPESTATUS  → zst
#   M7 the seed ignores tar -c's status                             → seedtar
#   M8 sccache_timing writes to stdout (the restore's MISS reason)  → multi
#   M9 sccache_timing's step-summary write deleted                  → single
#   M10/M11/M12 a failed oras pull, mv swap-in or oras push read as success
#                                          → pullfail, swapfail, seedpush
#   M13 the staging directory back beside SCCACHE_DIR, not under its fixed parent → paths
#   M14 the restore's format-line check deleted                     → format
#   M15 the restore no longer reads the 103 format                  → zst
#   M16 the seed's one-file-too-big check deleted                   → seedbig
#   M17 the seed's part-size check deleted                          → seedover
#   M18 `start` does not wait for the local stages                  → bg
#   M27 the seed marks its local stages done before the tar          → bg
#   M28 `start` writes an SCCACHE_DIR redirect to GITHUB_ENV          → bg
#   M29 tier2.yml's launch step writes an SCCACHE_DIR redirect        → wiring
#   M19 `wait` reads any status as success                          → bgfail
#   M20 `wait` does not wait                                        → bg
#   M21 / M25 / M26 tier2.yml's wait step under the guard alone (an implicit
#                success()), always(), or success() instead of !cancelled() → wiring
#   M22 tier2.yml's wait-step job timeout differs from the job's     → wiring
#   M23 `wait` ignores the step's own bound                          → bgstep
#   M24 tier2.yml's wait-step step timeout differs from the step's   → wiring
#
# The pre-103 fixture is the pair of scripts at 103's merge-base, the key file with one
# `claim-ok` marker added to a comment for the comment-claim lint; re-derive with
# `git show "$(git merge-base HEAD origin/main)":ci/restore-sccache.sh` (and the key
# file beside it), then `diff` against the fixture.
#
# Needs bash, coreutils, tar, zstd, split and python3. No network, no build.
# Usage: bash ci/test-sccache-archive.sh
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PRESET=windows-msvc-asan
TOOLSET=14.44.35207
TAG="sccache-${PRESET}-${TOOLSET}"
IMAGE_REF="ghcr.io/catalinserafimescu/fixpp-sccache:${TAG}"
# The names and the format line, spelled out here rather than read from the key file.
PREFIX="sccache-${PRESET}.tar.part-"
MANIFEST="sccache-${PRESET}.tar.manifest"
FORMAT_LINE="format tar-parts-1"
ZPREFIX="sccache-${PRESET}.tar.zst.part-"
ZMANIFEST="sccache-${PRESET}.tar.zst.manifest"
LEGACY="sccache-${PRESET}.tar"

for tool in zstd tar sha256sum split cmp; do
  command -v "$tool" >/dev/null 2>&1 || { echo "FAIL: $tool is not on PATH" >&2; exit 2; }
done

root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
shims="$root/shims"
mkdir -p "$shims"

# Fake oras. `push <ref> [--artifact-type V] [--annotation V]... <file:type>...`
# copies the files into $FAKE_REGISTRY/<tag>/, replacing what was there; `pull
# <ref> -o <dir>` copies them out, and fails as a missing tag does when there is
# none. Any other argv is a SHIM-VIOLATION (exit 2), never a silent success.
cat > "$shims/oras" <<'SHIM'
#!/usr/bin/env bash
want="ghcr.io/catalinserafimescu/fixpp-sccache:"
case "${1:-}" in
  push)
    ref="${2:-}"; shift 2
    case "$ref" in "$want"*) ;; *) echo "SHIM-VIOLATION: oras push $ref" >&2; exit 2 ;; esac
    [ "${FAKE_PUSH_FAIL:-}" = 1 ] && { echo "Error: push refused (FAKE_PUSH_FAIL)" >&2; exit 1; }
    [ -z "${FAKE_PUSH_DELAY:-}" ] || sleep "$FAKE_PUSH_DELAY"
    tag="${ref#"$want"}"; dest="$FAKE_REGISTRY/$tag"
    rm -rf "$dest"; mkdir -p "$dest"
    while [ "$#" -gt 0 ]; do
      case "$1" in
        --artifact-type|--annotation) shift 2 ;;
        -*) echo "SHIM-VIOLATION: oras push flag $1" >&2; exit 2 ;;
        *) f="${1%%:*}"; [ -f "$f" ] || { echo "SHIM-VIOLATION: oras push of missing $f" >&2; exit 2; }
           cp "$f" "$dest/"; shift ;;
      esac
    done ;;
  pull)
    ref="${2:-}"
    [ "${3:-}" = "-o" ] && [ -n "${4:-}" ] || { echo "SHIM-VIOLATION: oras $*" >&2; exit 2; }
    case "$ref" in "$want"*) ;; *) echo "SHIM-VIOLATION: oras pull $ref" >&2; exit 2 ;; esac
    src="$FAKE_REGISTRY/${ref#"$want"}"
    [ -d "$src" ] || { echo "Error: not found" >&2; exit 1; }
    mkdir -p "$4" && cp "$src"/* "$4"/ ;;
  *) echo "SHIM-VIOLATION: oras $*" >&2; exit 2 ;;
esac
SHIM
# Fault shims, each put first on PATH by the one cell that wants it.
real_tar="$(command -v tar)"
mkdir -p "$root/fail-mv" "$root/fail-tarc" "$root/fail-sha" "$root/slow-tar"
printf '#!/usr/bin/env bash\necho "mv: refused by the swapfail shim" >&2\nexit 1\n' > "$root/fail-mv/mv"
printf '#!/usr/bin/env bash\ncase " $* " in *" -cf "*) "%s" "$@"; exit 2 ;; esac\nexec "%s" "$@"\n' "$real_tar" "$real_tar" > "$root/fail-tarc/tar"
printf '#!/usr/bin/env bash\ncat > /dev/null\necho "not-a-digest  -"\n' > "$root/fail-sha/sha256sum"
# A tar whose archive writes take 2 s each, so the seed's local stages are slow.
printf '#!/usr/bin/env bash\ncase " $* " in *" -cf "*) sleep 2 ;; esac\nexec "%s" "$@"\n' "$real_tar" > "$root/slow-tar/tar"
chmod +x "$root/fail-mv/mv" "$root/fail-tarc/tar" "$root/fail-sha/sha256sum" "$root/slow-tar/tar"

# Fake sccache: no server to stop; a server that starts.
cat > "$shims/sccache" <<'SHIM'
#!/usr/bin/env bash
case "${1:-}" in
  --stop-server) echo "sccache: error: couldn't connect to server" >&2; exit 2 ;;
  --zero-stats) exit 0 ;;
  *) echo "SHIM-VIOLATION: sccache $*" >&2; exit 2 ;;
esac
SHIM
chmod +x "$shims/oras" "$shims/sccache"

# The fixture cache: incompressible files in nested directories, large enough
# that a small part size gives several parts.
fixture="$root/fixture"
mkdir -p "$fixture/a/b" "$fixture/c"
head -c 70000 /dev/urandom > "$fixture/a/b/entry1"
head -c 50000 /dev/urandom > "$fixture/a/entry2"
head -c 30000 /dev/urandom > "$fixture/c/entry3"
printf 'small\n' > "$fixture/top"
# The fixture's regular files and their total bytes, as the sizes line must report them.
FIXTURE_FILES=4
FIXTURE_BYTES=150006

# A scripts directory: copies of the scripts, a prune stub, and tier2.yml.
make_scripts() {
  local d="$1"
  mkdir -p "$d"
  cp "$repo_root/ci/seed-sccache.sh" "$repo_root/ci/restore-sccache.sh" \
     "$repo_root/ci/sccache-cache-key.sh" "$repo_root/ci/sccache-save-background.sh" \
     "$repo_root/.github/workflows/tier2.yml" "$d/"
  printf '#!/usr/bin/env bash\necho "prune: stub"\n' > "$d/prune-sccache.sh"
  chmod +x "$d"/*.sh
}

# apply_edit <file> <old> <new>: the exact replacement, refused unless <old> is found once.
apply_edit() {
  OLD="$2" NEW="$3" python3 - "$1" <<'PY'
import os, sys
p = sys.argv[1]; s = open(p).read(); old = os.environ["OLD"]
if s.count(old) != 1:
    sys.exit(f"edit anchor found {s.count(old)} times in {p}")
open(p, "w").write(s.replace(old, os.environ["NEW"]))
PY
}

# run_script <scripts-dir> <seed|restore> <case-dir> [VAR=value...]
# Runs the script with the shims first on PATH and a per-case environment; its
# output goes to <case-dir>/out, its status to <case-dir>/rc.
run_script() {
  local d="$1" which="$2" c="$3"; shift 3
  mkdir -p "$c/rt"
  : > "$c/output"; : > "$c/summary"
  set +e
  ( cd "$c" && env PATH="$shims:$PATH" VCToolsVersion="$TOOLSET" \
      SCCACHE_DIR="$c/cache" FAKE_REGISTRY="$c/registry" RUNNER_TEMP="$c/rt" \
      GITHUB_OUTPUT="$c/output" GITHUB_STEP_SUMMARY="$c/summary" "$@" \
      bash "$d/$which-sccache.sh" "$PRESET" ) > "$c/out" 2>&1
  echo $? > "$c/rc"
  set -e
}

# run_bg <scripts-dir> <case-dir> <start|wait> [VAR=value...]: the background
# script's subcommand, same environment plus GITHUB_ENV; output to <case-dir>/<sub>.out,
# status to <case-dir>/<sub>.rc.
run_bg() {
  local d="$1" c="$2" sub="$3"; shift 3
  mkdir -p "$c/rt"
  set +e
  ( cd "$c" && env PATH="$shims:$PATH" VCToolsVersion="$TOOLSET" \
      SCCACHE_DIR="$c/cache" FAKE_REGISTRY="$c/registry" RUNNER_TEMP="$c/rt" \
      GITHUB_ENV="$c/env" GITHUB_STEP_SUMMARY="$c/$sub.summary" "$@" \
      bash "$d/sccache-save-background.sh" "$sub" $([ "$sub" = start ] && echo "$PRESET") ) > "$c/$sub.out" 2>&1
  echo $? > "$c/$sub.rc"
  set -e
}

# Checks; each prints its reason and returns 1.
want_rc()     { [ "$(cat "$1/rc")" = "$2" ] || { echo "  rc $(cat "$1/rc"), want $2"; return 1; }; }
want_line()   { grep -qF -- "$2" "$1/out" || { echo "  no line: $2"; return 1; }; }
want_hit()    { grep -qx "hit=$2" "$1/output" || { echo "  no hit=$2 in GITHUB_OUTPUT"; return 1; }; }
want_tree()   { diff -r "${2:-$fixture}" "$1/cache" >/dev/null 2>&1 || { echo "  restored tree differs from the fixture"; return 1; }; }
# want_timing <case-dir> <seed|restore> <stage>...: each stage's line, with a
# whole number of seconds, on the log and in the step summary.
want_timing() {
  local c="$1" side="$2" s f; shift 2
  for s in "$@"; do
    for f in out summary; do
      grep -Eq ': [0-9]+ s$' <<<"$(grep -F -- "sccache-cache $side timing — $s: " "$c/$f")" \
        || { echo "  no $side timing line for '$s' in $f"; return 1; }
    done
  done
}
no_timing() {
  ! grep -qF -- "sccache-cache $2 timing — $3: " "$1/out" || { echo "  a $2 timing line for '$3' is still printed"; return 1; }
}
# want_sizes <case-dir> <seed|restore> <archive-bytes> <parts>: the sizes line, on
# the log and in the step summary.
want_sizes() {
  local c="$1" line="sccache-cache $2 sizes — archive $3 bytes in $4 part(s); cache tree $FIXTURE_FILES files, $FIXTURE_BYTES bytes" f
  for f in out summary; do
    grep -qxF -- "$line" "$c/$f" || { echo "  no sizes line in $f: $line"; return 1; }
  done
}
# parts_bytes <case-dir> [prefix]: the registry's parts, counted here.
parts_bytes() { cat "$1/registry/$TAG/${2:-$PREFIX}"[0-9][0-9][0-9] | wc -c | tr -d ' '; }
nparts() { ls "$1/registry/$TAG" | grep -c "^${2:-$PREFIX}" | tr -d ' ' || true; }
SEED_STAGES=("list + group" "tar" "checksum" "tree walk (sizes)" "oras push" "prune" "total")
RESTORE_STAGES=("oras pull" "checksum" "tar extract" "tree walk (sizes)" "swap into SCCACHE_DIR" "total")
want_seed_report() {
  local c="$1"
  want_timing "$c" seed "${SEED_STAGES[@]}" && want_sizes "$c" seed "$(parts_bytes "$c")" "$(nparts "$c")"
}
want_sentinel() { [ -f "$1/cache/sentinel" ] || { echo "  the sentinel in SCCACHE_DIR is gone: a partial restore was swapped in"; return 1; }; }
# want_manifest <case-dir>: the pushed manifest opens with the format line, then one
# entry per part in order, each part's digest as computed here.
want_manifest() {
  local r="$1/registry/$TAG" want i=0 p
  want="$(printf '%s\n' "$FORMAT_LINE"
          for p in $(cd "$r" && ls | grep "^${PREFIX}[0-9][0-9][0-9]\$" | sort); do
            printf '%03d %s %s\n' "$i" "$p" "$(sha256sum < "$r/$p" | cut -d' ' -f1)"; i=$((i + 1))
          done)"
  [ "$(cat "$r/$MANIFEST")" = "$want" ] || { echo "  the manifest is not the format line plus one entry per part"; return 1; }
}
# want_parts_within <case-dir> <bytes>: every pushed part is a tar no larger than <bytes>.
want_parts_within() {
  local p
  for p in "$1/registry/$TAG/$PREFIX"[0-9][0-9][0-9]; do
    [ "$(wc -c < "$p")" -le "$2" ] || { echo "  ${p##*/} is $(wc -c < "$p") bytes, over $2"; return 1; }
    tar -tf "$p" >/dev/null 2>&1 || { echo "  ${p##*/} is not a tar on its own"; return 1; }
  done
}

# seed_into <scripts-dir> <case-dir> [VAR=value...]: seed from the fixture.
seed_into() {
  local d="$1" c="$2"; shift 2
  rm -rf "$c"; mkdir -p "$c"; cp -r "$fixture" "$c/cache"
  run_script "$d" seed "$c" "$@"
  want_rc "$c" 0 && want_line "$c" "sccache-cache SEEDED \`$TAG\`"
}
# fresh_cache <case-dir>: an SCCACHE_DIR holding only the sentinel.
fresh_cache() { rm -rf "$1/cache"; mkdir -p "$1/cache"; printf 'sentinel\n' > "$1/cache/sentinel"; }
want_miss() { want_rc "$1" 0 && want_hit "$1" false && want_sentinel "$1" && want_line "$1" "$2"; }
MISS="sccache-cache MISS \`$TAG\` — pulled, but"

cell_single() {
  local d="$1" c="$root/case-single"
  seed_into "$d" "$c" || return 1
  [ "$(nparts "$c")" = 1 ] || { echo "  $(nparts "$c") parts, want 1"; return 1; }
  want_manifest "$c" || return 1
  grep -Eq "^sccache-cache archive \`$TAG\` — [^ ]+ archive, [^ ]+ on disk \(cap \`[^\`]+\`\)\$" "$c/out" \
    || { echo "  the size line lost its shape"; return 1; }
  want_seed_report "$c" || return 1
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_rc "$c" 0 && want_hit "$c" true && want_line "$c" "sccache-cache HIT  \`$TAG\`" && want_tree "$c" \
    && want_timing "$c" restore "${RESTORE_STAGES[@]}" && want_sizes "$c" restore "$(parts_bytes "$c")" 1
}

cell_multi() {
  local d="$1" c="$root/case-multi"
  seed_into "$d" "$c" SCCACHE_ARCHIVE_PART_BYTES=90000 || return 1
  [ "$(nparts "$c")" -ge 3 ] || { echo "  $(nparts "$c") parts, want at least 3"; return 1; }
  want_manifest "$c" && want_parts_within "$c" 90000 && want_seed_report "$c" || return 1
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_rc "$c" 0 && want_hit "$c" true && want_line "$c" "sccache-cache HIT  \`$TAG\`" && want_tree "$c" \
    && want_timing "$c" restore "${RESTORE_STAGES[@]}" && want_sizes "$c" restore "$(parts_bytes "$c")" "$(nparts "$c")"
}

# Two files of 40000 bytes. Counted with tar's headers and padding they do not
# share a part of 92000 bytes; counted by data bytes alone they would, and their
# shared tar, padded to a record, is over 92000. Order-independent by having two.
pair_cache() {
  rm -rf "$1/cache"; mkdir -p "$1/cache/x"
  head -c 40000 /dev/urandom > "$1/cache/x/p1"; head -c 40000 /dev/urandom > "$1/cache/x/p2"
}
cell_tight() {
  local d="$1" c="$root/case-tight" keep
  rm -rf "$c"; mkdir -p "$c"; pair_cache "$c"; keep="$c/pair"; cp -r "$c/cache" "$keep"
  run_script "$d" seed "$c" SCCACHE_ARCHIVE_PART_BYTES=92000
  want_rc "$c" 0 && want_line "$c" "sccache-cache SEEDED \`$TAG\`" || return 1
  [ "$(nparts "$c")" = 2 ] || { echo "  $(nparts "$c") parts, want 2"; return 1; }
  want_parts_within "$c" 92000 || return 1
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_rc "$c" 0 && want_hit "$c" true && want_tree "$c" "$keep"
}

cell_names() {
  local c="$root/case-names"
  seed_into "$root/scripts-clean" "$c" SCCACHE_ARCHIVE_PART_BYTES=90000 || { echo "  setup: seed failed"; return 1; }
  [ ! -e "$c/registry/$TAG/$ZMANIFEST" ] && [ ! -e "$c/registry/$TAG/$LEGACY" ] \
    && ! ls "$c/registry/$TAG" | grep -q "^$ZPREFIX" \
    || { echo "  the registry holds a name an older restore reads as an archive"; return 1; }
}

# zst_registry <case-dir>: a tag in the 103 format, built here: the fixture as
# one tar, zstd-compressed, split into parts of 40000 bytes, and a manifest of
# index, name and sha256 with no format line.
zst_registry() {
  local r="$1/registry/$TAG" i=0 p
  rm -rf "$1"; mkdir -p "$r"
  tar -cf - -C "$fixture" . | zstd -q -3 -c | ( cd "$r" && split -b 40000 -d -a 3 - "$ZPREFIX" )
  for p in $(cd "$r" && ls | grep "^${ZPREFIX}[0-9][0-9][0-9]\$" | sort); do
    printf '%03d %s %s\n' "$i" "$p" "$(sha256sum < "$r/$p" | cut -d' ' -f1)"; i=$((i + 1))
  done > "$r/$ZMANIFEST"
  [ "$i" -ge 3 ] || { echo "  setup: $i parts in the 103-format registry, want at least 3"; return 1; }
}

cell_zst() {
  local d="$1" c="$root/case-zst"
  zst_registry "$c" || return 1
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_rc "$c" 0 && want_hit "$c" true && want_line "$c" "sccache-cache HIT  \`$TAG\`" && want_tree "$c" \
    && want_timing "$c" restore "oras pull" "checksum" "decompress + tar extract" "tree walk (sizes)" "swap into SCCACHE_DIR" "total" \
    && no_timing "$c" restore "zstd test" \
    && want_sizes "$c" restore "$(parts_bytes "$c" "$ZPREFIX")" "$(nparts "$c" "$ZPREFIX")"
}

cell_legacy() {
  local d="$1" c="$root/case-legacy"
  rm -rf "$c"; mkdir -p "$c/registry/$TAG"
  tar -cf "$c/registry/$TAG/$LEGACY" -C "$fixture" .
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_rc "$c" 0 && want_hit "$c" true && want_line "$c" "sccache-cache HIT  \`$TAG\`" && want_tree "$c" \
    && want_timing "$c" restore "oras pull" "tar extract (legacy archive)" "tree walk (sizes)" "swap into SCCACHE_DIR" "total" \
    && want_sizes "$c" restore "$(wc -c < "$c/registry/$TAG/$LEGACY" | tr -d ' ')" 1
}

# A registry holding a multi-part archive, written by the in-tree seed.
multi_registry() {
  seed_into "$root/scripts-clean" "$1" SCCACHE_ARCHIVE_PART_BYTES=90000 >/dev/null || { echo "  setup: seed failed"; return 1; }
}

cell_pre103() {
  local c="$root/case-pre103" d="$root/scripts-pre103"
  multi_registry "$c" || return 1
  rm -rf "$d"; mkdir -p "$d"
  cp "$repo_root/ci/fixtures/sccache-pre-103/restore-sccache.sh" \
     "$repo_root/ci/fixtures/sccache-pre-103/sccache-cache-key.sh" "$d/"
  [ -s "$d/restore-sccache.sh" ] && [ -s "$d/sccache-cache-key.sh" ] || { echo "  the pre-103 fixture is missing"; return 1; }
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "sccache-cache MISS \`$TAG\` — pulled, but the archive was missing or did not extract cleanly."
}

# corrupt_in_place <file>: 16 bytes overwritten at offset 2000, size unchanged.
corrupt_in_place() { printf 'XXXXXXXXXXXXXXXX' | dd of="$1" bs=1 seek=2000 conv=notrunc status=none; }

cell_corrupt() {
  local d="$1" c="$root/case-corrupt"
  multi_registry "$c" || return 1
  corrupt_in_place "$c/registry/$TAG/${PREFIX}001"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS part ${PREFIX}001 does not match the manifest. Treated as no cache; compiling from scratch."
}

cell_truncated() {
  local d="$1" c="$root/case-truncated" p
  multi_registry "$c" || return 1
  p="$c/registry/$TAG/${PREFIX}001"
  head -c 1000 "$p" > "$p.short" && mv "$p.short" "$p"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS part ${PREFIX}001 does not match the manifest. Treated as no cache; compiling from scratch."
}

cell_reordered() {
  local d="$1" c="$root/case-reordered" r
  multi_registry "$c" || return 1
  r="$c/registry/$TAG"
  mv "$r/${PREFIX}000" "$r/swap" && mv "$r/${PREFIX}001" "$r/${PREFIX}000" && mv "$r/swap" "$r/${PREFIX}001"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS part ${PREFIX}000 does not match the manifest. Treated as no cache; compiling from scratch."
}

cell_zstcorrupt() {
  local d="$1" c="$root/case-zstcorrupt"
  zst_registry "$c" || return 1
  corrupt_in_place "$c/registry/$TAG/${ZPREFIX}001"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS part ${ZPREFIX}001 does not match the manifest. Treated as no cache; compiling from scratch."
}

cell_format() {
  local d="$1" c="$root/case-format"
  multi_registry "$c" || return 1
  sed -i "1s/.*/format tar-parts-0/" "$c/registry/$TAG/$MANIFEST"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS the manifest's first line is 'format tar-parts-0', not '$FORMAT_LINE'. Treated as no cache; compiling from scratch."
}

cell_pullfail() {
  local d="$1" c="$root/case-pullfail"
  rm -rf "$c"; mkdir -p "$c/registry"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "sccache-cache MISS \`$TAG\` → compiling with an empty cache" \
    && want_timing "$c" restore "oras pull" "total"
}

# rewrite_digest <manifest> <part-prefix> <index>: that part's digest recomputed
# from the part as it now is.
rewrite_digest() {
  local m="$1" prefix="$2" i="$3" digest
  digest="$(sha256sum < "${m%/*}/${prefix}$i" | cut -d' ' -f1)"
  sed -i "s/^$i \(${prefix//./\\.}$i\) [0-9a-f]*\$/$i \1 $digest/" "$m"
}

cell_tarextract() {
  local d="$1" c="$root/case-tarextract" r
  multi_registry "$c" || return 1
  r="$c/registry/$TAG"
  head -c 5000 /dev/urandom > "$r/${PREFIX}001"
  rewrite_digest "$r/$MANIFEST" "$PREFIX" 001
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS part ${PREFIX}001 did not extract cleanly (tar -x exited 2). Treated as no cache; compiling from scratch." \
    && want_timing "$c" restore "oras pull" "checksum" "tar extract" "total"
}

cell_zstextract() {
  local d="$1" c="$root/case-zstextract" r
  zst_registry "$c" || return 1
  r="$c/registry/$TAG"
  corrupt_in_place "$r/${ZPREFIX}001"
  rewrite_digest "$r/$ZMANIFEST" "$ZPREFIX" 001
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS the archive did not extract cleanly (cat | zstd -d | tar -x exited " || return 1
  # The statuses vary with where the pipe breaks; zstd's must be non-zero.
  grep -Eq "\(cat \| zstd -d \| tar -x exited [0-9]+ [1-9][0-9]* [0-9]+\)" "$c/out" || { echo "  zstd's status is not the non-zero one"; return 1; }
  want_timing "$c" restore "oras pull" "checksum" "decompress + tar extract" "total"
}

cell_extract() {
  local d="$1" c="$root/case-extract" r
  rm -rf "$c"; r="$c/registry/$TAG"; mkdir -p "$r"
  head -c 5000 /dev/urandom | zstd -q -c > "$r/${ZPREFIX}000"
  printf '000 %s000 %s\n' "$ZPREFIX" "$(sha256sum < "$r/${ZPREFIX}000" | cut -d' ' -f1)" > "$r/$ZMANIFEST"
  fresh_cache "$c"; run_script "$d" restore "$c"
  want_miss "$c" "$MISS the archive did not extract cleanly (cat | zstd -d | tar -x exited 0 0 2). Treated as no cache; compiling from scratch." \
    && want_timing "$c" restore "oras pull" "checksum" "decompress + tar extract" "total"
}

cell_swapfail() {
  local d="$1" c="$root/case-swapfail"
  multi_registry "$c" || return 1
  fresh_cache "$c"; run_script "$d" restore "$c" PATH="$root/fail-mv:$shims:$PATH"
  want_rc "$c" 0 && want_hit "$c" false \
    && want_line "$c" "sccache-cache MISS \`$TAG\` — restored tree could not be moved into $c/cache; compiling with an empty cache" \
    && want_timing "$c" restore "swap into SCCACHE_DIR" "total" \
    && { [ -d "$c/cache" ] && [ -z "$(ls -A "$c/cache")" ] || { echo "  SCCACHE_DIR is not the empty directory the MISS promises"; return 1; }; }
}

# seed_fault <case> <scripts-dir> <error-line> <timing-stage or ''> [VAR=value...]
seed_fault() {
  local c="$root/case-$1" d="$2" line="$3" stage="$4"; shift 4
  [ -d "$c/cache" ] || { rm -rf "$c"; mkdir -p "$c"; cp -r "$fixture" "$c/cache"; }
  run_script "$d" seed "$c" "$@"
  want_rc "$c" 1 && want_line "$c" "$line" || return 1
  ! grep -qF "sccache-cache SEEDED" "$c/out" || { echo "  a SEEDED line was printed"; return 1; }
  [ ! -e "$c/registry/$TAG" ] || { echo "  something was pushed"; return 1; }
  [ -z "$stage" ] || want_timing "$c" seed "$stage"
}
cell_seedtar() {
  rm -rf "$root/case-seedtar"
  seed_fault seedtar "$1" "::error::sccache-cache SEED FAILED for \`$TAG\` — could not archive $root/case-seedtar/cache into ${PREFIX}000 (tar -c exited 2)." "tar" \
    PATH="$root/fail-tarc:$shims:$PATH"
}
cell_seedhash() {
  rm -rf "$root/case-seedhash"
  seed_fault seedhash "$1" "::error::sccache-cache SEED FAILED for \`$TAG\` — could not hash ${PREFIX}000. Nothing was published." \
    "" PATH="$root/fail-sha:$shims:$PATH"
}
cell_seedpush() {
  rm -rf "$root/case-seedpush"
  seed_fault seedpush "$1" "::error::sccache-cache SEED FAILED for \`$TAG\` — the cache was NOT published." "oras push" FAKE_PUSH_FAIL=1
}
cell_seedbig() {
  rm -rf "$root/case-seedbig"
  seed_fault seedbig "$1" "::error::sccache-cache SEED FAILED for \`$TAG\` — ./a/b/entry1 does not fit in one part of 70000 bytes. Nothing was published." \
    "list + group" SCCACHE_ARCHIVE_PART_BYTES=70000
}
# The part-size check is reached only when the group bound undercounts, so this
# cell edits a copy of the seed to count data bytes alone, then requires the check.
cell_seedover() {
  local d="$1" e="$root/scripts-seedover-$RANDOM" c="$root/case-seedover"
  rm -rf "$e" "$c"; cp -r "$d" "$e"
  apply_edit "$e/seed-sccache.sh" 'cost = 1536 + int(($1 + 511) / 512) * 512' 'cost = $1' || { echo "  setup: edit failed"; return 1; }
  mkdir -p "$c"; pair_cache "$c"
  seed_fault seedover "$e" "::error::sccache-cache SEED FAILED for \`$TAG\` — ${PREFIX}000 is 92160 bytes, over the part size of 92000. Nothing was published." \
    "tar" SCCACHE_ARCHIVE_PART_BYTES=92000
}
cell_seedempty() {
  local d="$1" c="$root/case-seedempty"
  rm -rf "$c"; mkdir -p "$c/cache/empty-dir"
  run_script "$d" seed "$c"
  want_rc "$c" 0 && want_line "$c" "seed: $c/cache holds no file — nothing to publish." \
    && [ ! -e "$c/registry/$TAG" ] || { echo "  an empty cache was not a no-publish exit 0"; return 1; }
}

# The Defender exclusion step in tier2.yml runs before these directories exist, so
# it names their fixed parents; both halves are checked here, each spelled out.
step_text() { awk -v n="$2" 'index($0, "      - name: " n) == 1 { on = 1; print; next }
                             on && /^      - name:/ { exit } on { print }' "$1"; }
cell_paths() {
  local d="$1" c="$root/case-paths" w s step
  rm -rf "$c"; mkdir -p "$c/rt"
  w="$(RUNNER_TEMP="$c/rt" bash -c '. "$1/sccache-cache-key.sh" && sccache_archive_workdir' _ "$d")" || { echo "  sccache_archive_workdir failed"; return 1; }
  case "$w" in "$c/rt/sccache-archive/"?*) ;; *) echo "  work directory $w is not under $c/rt/sccache-archive/"; return 1 ;; esac
  s="$(bash -c '. "$1/sccache-cache-key.sh" && sccache_stage_dir /x/sccache/' _ "$d")"
  case "$s" in /x/sccache.restore/?*) ;; *) echo "  staging directory $s is not under /x/sccache.restore/"; return 1 ;; esac
  step="$(step_text "$d/tier2.yml" "Windows Defender exclusion for the sccache directories")"
  [ -n "$step" ] || { echo "  tier2.yml has no Defender exclusion step"; return 1; }
  for want in "\$env:SCCACHE_DIR" "\"\$(\$env:SCCACHE_DIR).restore\"" "Join-Path \$env:RUNNER_TEMP 'sccache-archive'"; do
    grep -qF -- "$want" <<<"$step" || { echo "  the Defender step does not name $want"; return 1; }
  done
}

# bg_case <case-dir>: a fixture cache and an empty GITHUB_ENV. Each background
# cell takes a fresh case directory: a save a failing cell leaves running must
# not write into the next cell's state.
bg_case() { rm -rf "$1"; mkdir -p "$1"; cp -r "$fixture" "$1/cache"; : > "$1/env"; }
WAIT_ENV=(SCCACHE_SAVE_JOB_TIMEOUT_MIN=10 SCCACHE_SAVE_STEP_TIMEOUT_MIN=10 SCCACHE_SAVE_RESERVE_S=0 SCCACHE_SAVE_POLL_S=1)

cell_bg() {
  local d="$1" c
  c="$(mktemp -d "$root/case-bg.XXXXXX")"
  bg_case "$c"
  run_bg "$d" "$c" start PATH="$root/slow-tar:$shims:$PATH" FAKE_PUSH_DELAY=4
  # Read at the moment start returned: the local stages are done, the upload is not.
  local done_then=no walked_then=no ended_then=no
  [ -e "$c/rt/sccache-save/local-done" ] && done_then=yes
  grep -qF "sccache-cache seed timing — tree walk (sizes): " "$c/rt/sccache-save/save.log" 2>/dev/null && walked_then=yes
  [ -e "$c/rt/sccache-save/status" ] && ended_then=yes
  [ "$(cat "$c/start.rc")" = 0 ] || { echo "  start exited $(cat "$c/start.rc")"; cat "$c/start.out"; return 1; }
  [ "$done_then" = yes ] || { echo "  start returned before the local-done marker"; return 1; }
  [ "$walked_then" = yes ] || { echo "  start returned before the seed's last local stage"; return 1; }
  [ "$ended_then" = no ] || { echo "  start returned only after the whole save, upload included"; return 1; }
  [ ! -s "$c/env" ] || { echo "  start wrote to GITHUB_ENV: $(cat "$c/env")"; return 1; }
  run_bg "$d" "$c" wait FIXPP_JOB_START_EPOCH="$(date +%s)" "${WAIT_ENV[@]}"
  [ "$(cat "$c/wait.rc")" = 0 ] || { echo "  wait exited $(cat "$c/wait.rc")"; cat "$c/wait.out"; return 1; }
  grep -qF "sccache-cache SEEDED \`$TAG\`" "$c/wait.out" || { echo "  wait did not print the save's log"; return 1; }
  grep -qF "sccache-cache SEEDED \`$TAG\`" "$c/wait.summary" && grep -qF "sccache-cache seed timing — tar: " "$c/wait.summary" \
    || { echo "  wait did not append the save's summary lines"; return 1; }
  [ -f "$c/registry/$TAG/$MANIFEST" ] || { echo "  nothing was published"; return 1; }
}

cell_bgfail() {
  local d="$1" c
  c="$(mktemp -d "$root/case-bgfail.XXXXXX")"
  bg_case "$c"
  run_bg "$d" "$c" start FAKE_PUSH_FAIL=1
  run_bg "$d" "$c" wait FIXPP_JOB_START_EPOCH="$(date +%s)" "${WAIT_ENV[@]}"
  [ "$(cat "$c/wait.rc")" = 1 ] || { echo "  wait exited $(cat "$c/wait.rc"), want 1"; return 1; }
  grep -qF "::error::sccache save: the background save exited 1 (its log is above)." "$c/wait.out" || { echo "  no error line"; return 1; }
}

# A seed that does not end in time: the copy's seed is replaced by a sleep.
cell_bgtimeout() {
  local d="$1" e="$root/scripts-bgtimeout-$RANDOM" c t
  c="$(mktemp -d "$root/case-bgtimeout.XXXXXX")"
  rm -rf "$e"; cp -r "$d" "$e"
  printf '#!/usr/bin/env bash\nsleep 8\n' > "$e/seed-sccache.sh"
  bg_case "$c"
  run_bg "$e" "$c" start SCCACHE_SAVE_LOCAL_WAIT_S=1
  [ "$(cat "$c/start.rc")" = 0 ] && grep -qF "::warning::sccache save: the seed's local stages had not finished after 1s" "$c/start.out" \
    || { echo "  start on an expired bound did not warn and return 0"; return 1; }
  t=$SECONDS
  run_bg "$e" "$c" wait FIXPP_JOB_START_EPOCH=$(( $(date +%s) - 600 )) "${WAIT_ENV[@]}"
  [ "$(cat "$c/wait.rc")" = 1 ] || { echo "  wait exited $(cat "$c/wait.rc"), want 1"; return 1; }
  [ $(( SECONDS - t )) -lt 5 ] || { echo "  wait waited past its bound"; return 1; }
  grep -qF "::warning::sccache save: the background save did not end within the job's remaining time." "$c/wait.out" \
    || { echo "  no warning line"; return 1; }
}

# The job's bound is far off; the step's own, one minute less its one-minute
# margin, has already passed.
cell_bgstep() {
  local d="$1" e="$root/scripts-bgstep-$RANDOM" c t
  c="$(mktemp -d "$root/case-bgstep.XXXXXX")"
  rm -rf "$e"; cp -r "$d" "$e"
  printf '#!/usr/bin/env bash\nsleep 8\n' > "$e/seed-sccache.sh"
  bg_case "$c"
  run_bg "$e" "$c" start SCCACHE_SAVE_LOCAL_WAIT_S=1
  t=$SECONDS
  run_bg "$e" "$c" wait FIXPP_JOB_START_EPOCH="$(date +%s)" "${WAIT_ENV[@]}" SCCACHE_SAVE_STEP_TIMEOUT_MIN=1
  [ "$(cat "$c/wait.rc")" = 1 ] || { echo "  wait exited $(cat "$c/wait.rc"), want 1"; return 1; }
  [ $(( SECONDS - t )) -lt 5 ] || { echo "  wait waited past the step's bound"; return 1; }
  grep -qF "::warning::sccache save: the background save did not end within the job's remaining time." "$c/wait.out" \
    || { echo "  no warning line"; return 1; }
}

cell_bgnone() {
  local d="$1" c="$root/case-bgnone"
  rm -rf "$c"; mkdir -p "$c/rt"
  run_bg "$d" "$c" wait FIXPP_JOB_START_EPOCH="$(date +%s)" "${WAIT_ENV[@]}"
  [ "$(cat "$c/wait.rc")" = 0 ] && grep -qF "the background save was not started" "$c/wait.out" \
    || { echo "  wait with no save did not exit 0 saying so"; return 1; }
}

cell_wiring() {
  local d="$1" y="$1/tier2.yml" job_to step_to launch wait guard
  guard="github.event_name == 'push' || (github.event_name == 'workflow_dispatch' && github.ref == 'refs/heads/main')"
  job_to="$(awk '/^  windows:/ { on = 1 } on && /^    timeout-minutes: / { sub(/^    timeout-minutes: /, ""); print; exit }' "$y")"
  [ -n "$job_to" ] || { echo "  no job timeout-minutes in the windows job"; return 1; }
  launch="$(step_text "$y" "Save sccache to GHCR — start in the background")"
  wait="$(step_text "$y" "Wait for the background sccache save")"
  [ -n "$launch" ] && [ -n "$wait" ] || { echo "  a save step is missing"; return 1; }
  grep -qxF "        if: $guard" <<<"$launch" && grep -qxF "          ci/sccache-save-background.sh start \${{ matrix.preset }}" <<<"$launch" \
    || { echo "  the launch step lost its guard or its call"; return 1; }
  grep -qxF "        if: \${{ !cancelled() && ($guard) }}" <<<"$wait" || { echo "  the wait step is not under !cancelled() with the guard"; return 1; }
  grep -qxF "        run: ci/sccache-save-background.sh wait" <<<"$wait" || { echo "  the wait step does not call the script"; return 1; }
  grep -qxF "          SCCACHE_SAVE_JOB_TIMEOUT_MIN: $job_to" <<<"$wait" \
    || { echo "  the wait step's SCCACHE_SAVE_JOB_TIMEOUT_MIN is not the job's timeout-minutes ($job_to)"; return 1; }
  step_to="$(sed -n 's/^        timeout-minutes: //p' <<<"$wait")"
  [ -n "$step_to" ] && grep -qxF "          SCCACHE_SAVE_STEP_TIMEOUT_MIN: $step_to" <<<"$wait" \
    || { echo "  the wait step's SCCACHE_SAVE_STEP_TIMEOUT_MIN is not its own timeout-minutes ('$step_to')"; return 1; }
  ! grep -nE 'SCCACHE_DIR=|SCCACHE_SERVER_PORT' "$y" || { echo "  tier2.yml writes an SCCACHE_DIR or SCCACHE_SERVER_PORT redirect"; return 1; }
}

failures=0
run_cell() {
  local name="$1" d="$2" why
  if why="$("cell_$name" "$d" 2>&1)"; then echo "ok   $name"; return 0; fi
  echo "FAIL $name"; printf '%s\n' "$why"; return 1
}

make_scripts "$root/scripts-clean"
CELLS=(single multi tight names zst legacy pre103 corrupt truncated reordered zstcorrupt format
       pullfail tarextract zstextract extract swapfail seedtar seedhash seedpush seedbig seedover
       seedempty paths bg bgfail bgtimeout bgstep bgnone wiring)
for cell in "${CELLS[@]}"; do
  run_cell "$cell" "$root/scripts-clean" || failures=$((failures + 1))
done

# mutate <id> <file> <old> <new> [<old> <new>...]: a fresh copy with each exact
# replacement made; a replacement whose text is not found exactly once is refused,
# and so is a mutant that leaves the file byte-identical.
mutate() {
  local id="$1" file="$2" d="$root/scripts-$1"; shift 2
  rm -rf "$d"; make_scripts "$d"
  cp "$d/$file" "$d/$file.orig"
  while [ "$#" -ge 2 ]; do
    apply_edit "$d/$file" "$1" "$2" || return 1
    shift 2
  done
  if cmp -s "$d/$file" "$d/$file.orig"; then echo "mutant $id changed nothing" >&2; return 1; fi
  echo "$d"
}

# expect_red <id> <dir> <cell...>: each named cell must fail on the mutant.
expect_red() {
  local id="$1" d="$2"; shift 2
  for cell in "$@"; do
    if why="$("cell_$cell" "$d" 2>&1)"; then
      echo "FAIL mutant $id: cell $cell stayed GREEN"; failures=$((failures + 1))
    elif printf '%s\n' "$why" | grep -q 'setup:'; then
      echo "FAIL mutant $id: cell $cell failed in its setup, not at the property"; printf '%s\n' "$why"
      failures=$((failures + 1))
    else
      echo "ok   mutant $id: cell $cell RED:$(printf '%s' "$why" | head -1)"
    fi
  done
}

# mutant <id> <file> <old> <new> -- <cell...>
mutant() {
  local id="$1" file="$2" old="$3" new="$4" d; shift 4; [ "$1" = -- ] && shift
  if d="$(mutate "$id" "$file" "$old" "$new")"; then
    expect_red "$id" "$d" "$@"
  else
    echo "FAIL mutant $id did not apply"; failures=$((failures + 1))
  fi
}

mutant M1 restore-sccache.sh '  for p in "${PARTS[@]}"; do
    tar -xf' '  for p in "${PARTS[0]}"; do
    tar -xf' -- multi
mutant M2 seed-sccache.sh 'for f in "${parts[@]}"; do push_files+=("$f:application/x-tar"); done' \
  'push_files+=("${parts[0]}:application/x-tar")' -- multi
mutant M3 restore-sccache.sh '      if [ "$(sha256sum < "$WORK/$name" | cut -d'"' '"' -f1)" != "$digest" ]; then
        echo "part $name does not match the manifest"; return 1
      fi
' '' -- corrupt truncated reordered zstcorrupt
mutant M4 restore-sccache.sh 'tar -xf "$WORK/$SCCACHE_ARCHIVE_LEGACY" -C "$STAGE"' \
  'zstd -q -dc "$WORK/$SCCACHE_ARCHIVE_LEGACY" | tar -xf - -C "$STAGE"' -- legacy
mutant M5 restore-sccache.sh '  sccache_timing restore "tar extract" "$t"
  sccache_sizes' '  sccache_sizes' -- multi
mutant M6 restore-sccache.sh '  local -a pipe=("${PIPESTATUS[@]}")
  sccache_timing restore "decompress + tar extract" "$t"
' '  sccache_timing restore "decompress + tar extract" "$t"
  local -a pipe=("${PIPESTATUS[@]}")
' -- zst
mutant M7 seed-sccache.sh '  tar_rc=$?' '  tar_rc=0' -- seedtar
mutant M8 sccache-cache-key.sh '  local line="sccache-cache $1 timing — $2: $(( SECONDS - $3 )) s"
  echo "$line" >&2' '  local line="sccache-cache $1 timing — $2: $(( SECONDS - $3 )) s"
  echo "$line"' -- multi
mutant M9 sccache-cache-key.sh "  if [ -n \"\${GITHUB_STEP_SUMMARY:-}\" ]; then printf '\\n%s\\n\\n' \"\$line\" >> \"\$GITHUB_STEP_SUMMARY\"; fi
  return 0
}

# sccache_sizes" "  return 0
}

# sccache_sizes" -- single
mutant M10 restore-sccache.sh 'oras pull "$IMAGE:$TAG" -o "$WORK" >/dev/null 2>&1 && pulled=yes' \
  'oras pull "$IMAGE:$TAG" -o "$WORK" >/dev/null 2>&1; pulled=yes' -- pullfail
mutant M11 restore-sccache.sh 'mv "$STAGE" "$DIR_POSIX" && swapped=yes' 'mv "$STAGE" "$DIR_POSIX"; swapped=yes' -- swapfail
mutant M12 seed-sccache.sh '    "${push_files[@]}" ) && pushed=yes' '    "${push_files[@]}" ); pushed=yes' -- seedpush
mutant M13 sccache-cache-key.sh "printf '%s.restore/%s'" "printf '%s.restore.%s'" -- paths
mutant M14 restore-sccache.sh '      [ "$line" = "format $format" ] || {' '      true || {' -- format
mutant M15 restore-sccache.sh '  elif [ -f "$WORK/$SCCACHE_ARCHIVE_ZST_MANIFEST" ]; then' \
  '  elif false; then' -- zst
mutant M16 seed-sccache.sh '    if (cost > budget - 11264) { print $2 > big; toobig = 1; exit }' '' -- seedbig
mutant M17 seed-sccache.sh '  if [ "$size" -gt "$PART_BYTES" ]; then' '  if false; then' -- seedover
mutant M18 sccache-save-background.sh '  while [ ! -e "$state/local-done" ] && [ ! -e "$state/status" ] && [ "$waited" -lt "$bound" ]; do' \
  '  while false; do' -- bg
if d="$(mutate M27 seed-sccache.sh \
      '[ -z "${SCCACHE_SEED_LOCAL_DONE_FILE:-}" ] || : > "$SCCACHE_SEED_LOCAL_DONE_FILE"
' '' \
      '( cd "$DIR_POSIX" && find . -type f' \
      '[ -z "${SCCACHE_SEED_LOCAL_DONE_FILE:-}" ] || : > "$SCCACHE_SEED_LOCAL_DONE_FILE"
( cd "$DIR_POSIX" && find . -type f')"; then
  expect_red M27 "$d" bg
else
  echo "FAIL mutant M27 did not apply"; failures=$((failures + 1))
fi
mutant M28 sccache-save-background.sh '  state="$(state_dir)"
  { rm -rf' '  state="$(state_dir)"
  echo "SCCACHE_DIR=${SCCACHE_DIR}.post-save" >> "$GITHUB_ENV"
  { rm -rf' -- bg
mutant M29 tier2.yml '          ci/sccache-save-background.sh start ${{ matrix.preset }}' \
  '          ci/sccache-save-background.sh start ${{ matrix.preset }}
          echo "SCCACHE_DIR=${SCCACHE_DIR}.post-save" >> "$GITHUB_ENV"' -- wiring
mutant M19 sccache-save-background.sh '  [ "$rc" = 0 ] && return 0' '  return 0' -- bgfail
mutant M20 sccache-save-background.sh '    deadline=$(( start + job_min * 60 - reserve ))' '    deadline=0' -- bg
mutant M21 tier2.yml "        if: \${{ !cancelled() && (github.event_name == 'push'" "        if: \${{ (github.event_name == 'push'" -- wiring
mutant M25 tier2.yml "        if: \${{ !cancelled() && (github.event_name == 'push'" "        if: \${{ always() && (github.event_name == 'push'" -- wiring
mutant M26 tier2.yml "        if: \${{ !cancelled() && (github.event_name == 'push'" "        if: \${{ success() && (github.event_name == 'push'" -- wiring
mutant M22 tier2.yml "          SCCACHE_SAVE_JOB_TIMEOUT_MIN: \${{ matrix.preset == 'windows-msvc-asan' && 300" \
  "          SCCACHE_SAVE_JOB_TIMEOUT_MIN: \${{ matrix.preset == 'windows-msvc-asan' && 310" -- wiring
mutant M23 sccache-save-background.sh '    if [ "$step_deadline" -lt "$deadline" ]; then deadline=$step_deadline; fi' '' -- bgstep
mutant M24 tier2.yml "          SCCACHE_SAVE_STEP_TIMEOUT_MIN: \${{ matrix.preset == 'windows-msvc-asan' && 110" \
  "          SCCACHE_SAVE_STEP_TIMEOUT_MIN: \${{ matrix.preset == 'windows-msvc-asan' && 120" -- wiring

if [ "$failures" -ne 0 ]; then
  echo "test-sccache-archive: $failures failure(s)" >&2
  exit 1
fi
echo "test-sccache-archive: all cells and mutants as expected"
