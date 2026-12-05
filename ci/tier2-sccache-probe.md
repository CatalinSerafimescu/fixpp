# Tier 2 (MSVC) compiler cache — sccache probe

**Status:** WIRED and **MEASURED, both halves.** Cold run [31114098100] (2026-08-06), warm run
[31121588649] (2026-08-07, **all three legs green**). Issue [#231].

> ✅ **KEEP** — on the hit rate, which is controlled evidence, not on the wall-clock ratios, which
> are not (*Keep-or-revert* states this as provisional; the two must not drift apart).
> Warm `Build` on the two seeded legs came back at a **100.00 % hit rate, 1456/1456,
> 0 cache errors**, with observed `Build` times of `windows-msvc-release` **93m52s → 6m47s** and
> `windows-msvc-debug` **75m26s → 10m07s**. The hit rate is controlled evidence; the wall-clock
> ratios are **observational** — see *Why AC2 cannot be fully met here*. `windows-msvc-asan` had never seeded (its cold Build was cancelled),
> so this run *was* its cold pass — 1456 misses, **0 non-cacheable, 0 failures**, and it seeded at
> the end. Its warm number is the only measurement still outstanding, and it arrives free on the
> first `push:main` after merge.

> **Amended 2026-11-16 (103, tasks T159 and T160).** The cap is set per leg in `tier2.yml`
> (16G on `windows-msvc-asan` and `windows-msvc-debug`, 8G on `windows-msvc-release`; the
> workflow comment states each value's condition). The archive is a zstd-compressed tar split
> into parts, one OCI layer each, with a manifest of their digests (`ci/seed-sccache.sh`,
> `ci/restore-sccache.sh`, pinned by `ci/test-sccache-archive.sh`); the restore still reads a
> tag holding the old single uncompressed tar. The sections below describe the archive and the
> cap as they were when measured.

> **Amended for #773.** Each part is now a complete, uncompressed tar of a subset of the cache's
> files, and the manifest's first line names that format; the restore still reads the 103
> `.tar.zst` parts and the old single tar. The save's upload runs in the background beside the test steps
> (`ci/sccache-save-background.sh`), and the step "Wait for the background sccache save" near the
> end of the job prints its log and copies its summary lines, the `SEEDED` marker below included,
> into that step's summary.

## MEASURED — warm run, 2026-08-07 ([31121588649])

| leg | restore | `Build` cold → warm | observed ratio *(not controlled)* | requests | hits | non-cacheable | failures | seed |
|---|---|---:|---:|---:|---:|---:|---:|---|
| `windows-msvc-release` | HIT (10 s) | 93m52s → **6m47s** | ~13.8× | 1456 | **1456 (100.00 %)** | 0 | 0 | 17 s |
| `windows-msvc-debug` | HIT (40 s) | 75m26s → **10m07s** | ~7.5× | 1456 | **1456 (100.00 %)** | 0 | 0 | 65 s |
| `windows-msvc-asan` | MISS (3 s) | — → 86m54s *(cold)* | — | 1456 | 0 (0.00 %) | **0** | **0** | 50 s |

All three legs **`success`**, including the full `ctest` phase — that is AC4 in full, which the
cold run could not answer. `Build packages` ran green on `windows-msvc-release`.

Transfer overhead, arithmetic only, from the table above:

| leg | restore + seed | observed `Build` delta |
|---|---:|---:|
| `windows-msvc-debug` | 40 s + 65 s = **105 s** | 65m19s |
| `windows-msvc-release` | 10 s + 17 s = **27 s** | 87m05s |

Those are **observations, not an apportionment.** The cross-host comparison cannot say how much of
each delta the cache caused, so no net time/storage saving is claimed here — see *Why AC2 cannot be
fully met here*. What the 100 % hit rate does establish is that the mechanism works and the transfer
cost is small in absolute terms; the trade is therefore judged worth keeping **provisionally**, and
the quantitative case stays open until a directly-measured saving exists.

### Why AC2 cannot be fully met here, and what is claimed instead

AC2 asks for a warm/cold pair **"back-to-back on the same PR in the same session"**. That control was
not obtained, and this file does **not** mark AC2 met. Two separate reasons, worth keeping apart:

1. **Circumstantial** — the 2026-08-06 capacity event killed the same-day warm dispatch, so the pair
   landed ~14 h apart.
2. **Structural, and the more important one** — GitHub-hosted runners are **ephemeral**. Two runs are
   never the same host, so on this infrastructure the criterion as written is *unobtainable in
   principle*, not merely missed this once. Re-running it would not upgrade the evidence; it would
   only spend another ~4.5 h of Windows minutes to get a second uncontrolled pair.

So the ratios are **observational**. A slow cold host and a fast warm host would inflate 13.8×, and
nothing here excludes that; the uncached `-scanDependencies` pass, linking, disk I/O and process
startup are all inside the measured `Build` step and none of them is cache-served.

**What IS controlled** is the mechanism, and it is controlled on the same commit and the same
preset: the restore step ends with `--zero-stats`, so each rate is measured from a known-zero
baseline, and the warm legs report **1456 of 1456 compiles served from cache, 0 misses, 0 errors**.
Host drift moves a wall time by tens of percent; it cannot move a hit rate from 0 % to 100 %. The
defensible claim is therefore: *the cache demonstrably serves every compile, and the observed build
times fell by roughly an order of magnitude* — not *the speedup is 13.8×*.

## MEASURED — cold run, 2026-08-06

Dispatched on `ci/231-tier2-sccache`. ⚠️ **Two of the three legs were cancelled externally**
(`windows-msvc-debug` in `ctest`, `windows-msvc-asan` mid-`Build`; `windows-msvc-release` finished
green) during a window that also took the longest-running job out of Tier 1, Tier 2 and Tier 3 on
`main` — cause under separate investigation, unrelated to this change and not something this file
should guess at. The debug cancellation landed **after** Build, stats and seed, so the
compiler-cache evidence survived intact on two legs.

| leg | AC3 gate | restore | compile requests | hits | **non-cacheable** | **failures** | seeded |
|---|---|---|---:|---:|---:|---:|---|
| `windows-msvc-debug` | ✅ | MISS | 1456 | 0 (0.00 %) | **0** | **0** | ✅ 1.1 G |
| `windows-msvc-release` | ✅ | MISS | 1456 | 0 (0.00 %) | **0** | **0** | ✅ 205 M |
| `windows-msvc-asan` | ✅ | MISS | 894 *(partial — Build cancelled at 65m)* | 0 | **0** | **0** | ❌ |

**The `0 non-cacheable / 0 failures` column is the headline, not the 0 % hit rate.** A cold run is
*supposed* to be 0 %. What was genuinely unknown is whether the `/Z7` prerequisite holds across the
whole build rather than on the one TU the AC3 gate samples — and 3806 compiles produced
**zero** non-cacheable compilations and **zero** compilation failures. That retires the failure mode
#231 was most worried about, and it does so on every leg including asan.

`windows-msvc-release` **completed green**, so it also answers the half of AC4 that names it:
`registered packaging witnesses: 8 (expected 8)`.

The cache-size split is the `/Z7` signature and worth keeping as a sanity anchor: **1 GiB** on
debug against **203 MiB** on release, from an identical 1456-TU compile set — embedded debug info
makes Debug objects several times larger, and Release carries none. A future run where those two
converge means the genex stopped discriminating by config.

AC3's gate printed, on all three legs:

```
OK: launcher present
OK: /Z7 (embedded debug info)
OK: no /Zi
```

Other cold-run facts worth keeping:

- **`Build` step ≈ 75m26s** on `windows-msvc-debug` (15:08:14 → 16:23:40), against the 80m13s
  baseline — i.e. the launcher itself costs nothing measurable.
- **Publishing is cheap.** 1.1 GB archive, `oras push` 16:24:11 → 16:24:28 = **17 s**. The
  upload-cost worry does not survive contact with the measurement. `SCCACHE_CACHE_SIZE=8G` is
  comfortable against a measured 1.1 G and needs no tuning yet. *(Superseded by 103: the cap
  is per leg; see the amendment at the top.)*
- **The package was created by CI**, with `GITHUB_TOKEN` and no bootstrap — and came out
  `visibility: public`, `repository: CatalinSerafimescu/fixpp`, matching the other three packages.
  Both of this file's earlier worries on that point (that the first push might be refused, and that
  the package would land private and 401 fork PRs) were **wrong**; the `oras login` in the restore
  step is therefore belt-and-braces rather than load-bearing.

---

Sibling of [`ctest-parallelism-probe.md`](ctest-parallelism-probe.md), and deliberately the same
shape: a change that is kept only if a measurement says to keep it.

Tier 1 / Tier 3 keep `hendrikmuhs/ccache-action`. This is not a proposal to unify them — sccache is
here because ccache's MSVC support is still experimental while sccache has treated `cl.exe` as a
first-class compiler for years.

---

## What this addresses, and what it does not

Tier 2 had **no compiler cache at all**: every leg recompiled every TU on every run. Measured, run
[30880318695] (all three legs green):

| leg | Configure | **Build** | Test | job total |
|---|---|---|---|---|
| `windows-msvc-debug` | 1m17s | **80m13s** | 21m20s | 104m |
| `windows-msvc-release` | 1m05s | **92m15s** | (rest) | 104m |
| `windows-msvc-asan` | 3m53s | **84m43s** | 80m57s | 171m |

**AC5 — stated explicitly, because it is the easy thing to lose:** this changes the **Build** half
only. The **`ctest` half is not improved at all** — 81 minutes of the asan leg's 171, which sccache
does not touch. That is [#229]'s territory. In particular this is **not** a fix for the asan leg's
171m/180m proximity to `timeout-minutes`, which is test-dominated; the stale *"the MSVC matrix runs
~45 min cold"* comment at the `timeout-minutes` declaration was corrected in the same change, and
the backstop was deliberately **not** raised.

---

## Prerequisites — verified before wiring, not inferred

#231 flagged its own `/Zi` claim as *"an inference, not a measurement"*. It has been measured.

### 1. `/Zi` → `/Z7` — CONFIRMED, and the failure mode is worse than predicted

Baseline, from a real configured Debug tree's `build.ninja` (local MSVC sandbox, OTel-ON, toolset
`14.44.35207` — the same toolset the runner reports):

```
total FLAGS lines: 3235   distinct: 4
  2904  /DWIN32 /D_WINDOWS /EHsc /Ob0 /Od /RTC1 -std:c++latest -MDd -Zi
   325  /DWIN32 /D_WINDOWS /EHsc /Ob0 /Od /RTC1 -MDd -Zi
     4  /DWIN32 /D_WINDOWS /EHsc /Ob0 /Od /RTC1 -std:c++latest -MDd -Zi /bigobj
     2  /DWIN32 /D_WINDOWS /Ob0 /Od /RTC1 -MDd -Zi
```

**3235 of 3235 carry `-Zi`; zero carry `/Z7`.** CMP0141 is `NEW` (`cmake_minimum_required(3.28)`) and
nothing in `CMakeLists.txt` or `cmake/*.cmake` overrides `MSVC_DEBUG_INFORMATION_FORMAT`, so the
CMake default `$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>` applies, exactly as #231 predicted.

⚠️ **Correction to #231's expected failure shape.** The issue expected a missed `/Z7` to show up as
*"a near-zero hit rate with a large non-cacheable bucket"*. It does not. Measured on a 3-TU control
project (§3 below, step 7) — `sccache` + `/Zi`, everything else identical:

```
C:\temp\sccache-probe\b.cpp: fatal error C1041: cannot open program database
  '...\probe.pdb'; if multiple CL.EXE write to the same .PDB file, please use /FS
```

with `/FS` **already on the command line**. `Non-cacheable compilations 0`, `Compilation failures 2`.
So `/Zi` under sccache does not degrade to slow-but-green — **it goes red**. Better than a silent
false-green, but it means the `/Z7` prerequisite is load-bearing for the lane building at all, not
merely for it being fast. That is why the workflow asserts it (§4) instead of trusting it.

### 2. No PCH — confirmed

`grep -rn target_precompile_headers` over the CMake tree returns nothing. sccache's MSVC PCH handling
is a known rough edge; it is not in play here.

### 3. Launcher-vs-Conan ordering — made unrepresentable, not merely ordered

`tier1.yml`'s coverage-job `env:` block records the trap: a **job-level** `CMAKE_{C,CXX}_COMPILER_LAUNCHER` makes
`conan install --build=missing` run a dependency's compiler probe through the launcher, and a
launcher not yet on `PATH` fails that probe with **exit 127**. `abseil/20260107.1` made it concrete
on Tier 1; the same fix later landed on Tier 3 ([#177]).

Tier 2 passes the launcher with `-D` **on the Configure step only**, so Conan's dependency builds
never see it. Deps arrive prebuilt from GHCR on this lane by design, so caching them would buy
little, and `-D` scoping makes the exit-127 shape unrepresentable rather than ordered-around. The
`env:` block on the `windows` job carries a comment saying so, because the natural "fix" for a future
reader is to hoist the launcher into it.

---

## The mechanism, proven end-to-end locally before spending CI minutes

3-TU standalone project, MSVC `14.44.35207`, Ninja, the **exact quoted argument string** the
Configure step passes. Full run: `sccache v0.17.0`.

| step | result |
|---|---|
| Configure **Debug** | `... -MDd -Z7 ... /FdCMakeFiles\probe.dir\probe.pdb /FS -c ...` — genex → `Embedded` |
| Configure **Release** | `... /O2 /Ob2 /DNDEBUG -std:c++20 -MD ...` — **no** debug-info flag; genex left it alone |
| launcher on the line | `sccache "…\cl.exe" /nologo /TP …` |
| **cold** build | `Compile requests 3 · Cache hits 0 · Cache misses 3 · 0.00 %` |
| **warm** build (objects wiped, cache kept) | `Compile requests 3 · Cache hits 3 · Cache misses 0 · **100.00 %**` |
| **tar round-trip**: cache archived, directory **deleted**, restored from the archive, rebuilt | `Cache hits 3 · Cache misses 0 · **100.00 %**` |
| **control**: same, `/Zi` (no override) | **build FAILS**, `C1041` ×2 — see §Prerequisites 1 |

The round-trip row is there because the row above it does **not** imply it. A warm build against a
cache directory that was never moved proves sccache caches; it does not prove a cache survives
`tar -cf … -C $SCCACHE_DIR .` → delete → `tar -xf`, which is the only form CI ever sees. A local
disk cache with an LRU index, absolute paths or a stale lock file could have failed exactly there,
after the 104-minute leg rather than before it.

Two things this settles that a CI run would have settled more expensively:

- **The `cmd` quoting survives.** `"-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"`
  reaches CMake intact; the surrounding double quotes are what stop `cmd` reading `<`/`>` as
  redirection. The value is CMake's own default genex with `ProgramDatabase` swapped for `Embedded`,
  **not** a bare `Embedded` — a bare value would put `/Z7` on `windows-msvc-release`, which emits no
  debug info today, and silently starting to would change what *ships*, not just how fast it builds.
- **`/Fd` and `/FS` stay on the command line under `/Z7`, and caching works anyway.** CMake emits
  them regardless of the debug-information format; with `/Z7` `cl` does not actually write the PDB,
  so there is no out-of-band side effect for sccache to fail to reproduce. Worth recording because
  seeing `/Fd…probe.pdb` on a cached compile looks wrong and is not.

### ⚠️ Ceiling: the module-dependency scan is NOT cached

`ninja -t commands` on a real fixpp `.obj` is **85 lines**, and the launcher is on exactly one of
them. The `-scanDependencies` pass — one `cl.exe` invocation per TU, emitting the `.ddi` that feeds
`cmake -E cmake_ninja_dyndep` — runs **without** the launcher:

```
"…\cl.exe" … -std:c++20 -MDd -Z7 a.cpp -nologo -TP -showIncludes -scanDependencies …a.cpp.obj.ddi -Fo…
sccache "…\cl.exe" /nologo /TP … -Z7 /showIncludes @…a.cpp.obj.modmap /Fo… /Fd… /FS -c a.cpp
```

CI build directories are not persisted, so **every** run pays a full 3235-TU dependency scan that
sccache cannot recover, warm or cold. This is a hard ceiling on the achievable Build-step saving and
must be read off the measured numbers rather than modelled. Whether that pass is needed at all
(`CMAKE_CXX_SCAN_FOR_MODULES` — fixpp ships no C++20 modules) is a **separate** question worth its
own issue; it is deliberately not bundled here.

---

## Design — storage backend

**GHCR/oras, mirroring the Conan package** (`ci/restore-sccache.sh`, `ci/seed-sccache.sh`,
`ci/sccache-cache-key.sh` — the same three-file split as the Conan trio, and for the same stated
reason: a key the two sides compute differently is silently a permanent MISS).

Explicitly **not** the GHA backend that `mozilla-actions/sccache-action` enables by default.
`tier2.yml`'s *"the `actions/cache` Conan step that used to sit HERE is gone"* note records it was *deliberately deleted* from this
lane: it wrote ~790 MB per PR into the repo-wide **10 GB** Actions-cache pool, under a
`refs/pull/<n>/merge` scope nothing can read once the PR closes. `SCCACHE_GHA_ENABLED=true` would put
this lane straight back into that pool with a larger payload.

#231 sanctioned a throwaway GHA spike to get a hit-rate number cheaply. It was **not** taken, because
`workflow_dispatch` bypasses the `filter` job's gate check outright (*"Event … is not a
pull_request — Tier 2 runs unconditionally"*), so the cold→warm A/B is reachable on the branch
against the **mergeable** design directly. The spike would have cost the same runner hours and
produced a number about a configuration that was never going to ship.

### Why the tag is coarse where the Conan tag is content-hashed

`sccache-<preset>-<VCToolsVersion>`, e.g. `sccache-windows-msvc-asan-14.44.35207`.

The Conan tag hashes `conanfile.py` + the profile because a Conan package is opaque and a wrong HIT
relinks against a foreign STL — the failure that forced the 2026-07-19 revert (main `327d7665`).
sccache has no such mode: its entry hash covers the compiler binary, the full argument list and the
**preprocessed source**, so a stale entry cannot be wrongly reused, only missed. Correctness is
sccache's job here, not the tag's — which inverts the goal, because a content-hashed tag would miss
on exactly the commits this cache exists to speed up.

The toolset is still in the tag, for **cost** rather than safety: after a VS image bump every entry
misses internally anyway, so restoring would download multiple GB to achieve nothing. Folding
`VCToolsVersion` in turns that slow useless HIT into a fast MISS.

### The honest consequence, stated up front

Seeding is gated to `push:main` / `workflow_dispatch` — never a PR. **PR legs therefore get a
read-only cache whose provenance is main**, and a header-churning PR gets partial benefit at best.
Same bargain the Conan package already makes (*"MISS is never fatal"*).

Publishing happens **after Build and before `ctest`**: the cache is a compilation artifact, and
withholding it because an unrelated test went red would make the next run pay a full cold build.

### ⚠️ Storage: CI cannot reclaim what a rolling tag orphans

The tag rolls, so **every republish orphans an untagged version of several GB** — and the prune that
would delete it **cannot run from CI**. `GITHUB_TOKEN`'s `packages: write` is read+write; deleting a
package version needs `delete:packages`, and this repo has no PAT secret (`gh secret list` →
`CODECOV_TOKEN` only).

Measured on the sibling package rather than assumed:

```
2026-08-02  windows-msvc-release-f73256440a9ef613
2026-08-03  windows-msvc-release-e2fcc26591580ae9   <- the 08-02 tag was never deleted
```

All three `fixpp-conan-cache` **MSVC** profiles hold **two** tags. The prune runs unconditionally at
the end of every seed, so it ran and did not delete.

⚠️ The Linux profiles hold exactly **one** tag each, and that is **not** evidence that pruning works
locally — it only means each was seeded once. The maintainer's own `gh` token carries
`write:packages` but **not** `delete:packages`; probed non-destructively against a nonexistent
version id:

```
DELETE /user/packages/container/fixpp-conan-cache/versions/999999999
403  "You need at least delete:packages and read:packages scopes to delete a package version."
```

So the prune has never deleted anything, from anywhere. `prune-conan-cache.sh`'s header — *"`gh`
authenticated locally, or GH_TOKEN in CI (needs delete perms on the package — fixpp has Admin)"* —
conflates repository Admin with token scope; package deletion is gated on the **token's** scope, and
neither token in play has it.

Conan barely pays for this: its tag is content-hashed, so each push mints a *new* tag and orphans no
manifest (zero untagged versions in that package today). A **rolling** tag has no such luck, which is
the one real cost of choosing stability over content-hashing.

**RESOLVED 2026-08-06.** A classic PAT with `delete:packages` + `read:packages` is now stored as the
repo secret **`GHCR_PAT`**, and the backlog was reclaimed: the three stale 2026-08-02
`fixpp-conan-cache` MSVC versions were deleted, leaving each profile on its single live tag and the
package with zero untagged versions. The keep-tag for each was not assumed — it was **computed** with
`ci/conan-cache-key.sh` at `VCToolsVersion=14.44.35207`, and that toolset was in turn confirmed from
the runner rather than from the local sandbox: on the cold run, `Save Conan cache to GHCR` reports
**`skipped`**, and its condition is `steps.conan_restore.outputs.hit == 'false'` — a skip therefore
means the restore HIT, so the runner computed a tag that exists. All eleven Linux profiles dry-ran
clean (each one's single tag *is* its current tag), which also confirms they were never evidence that
pruning worked.

Handling, since it cannot be fixed from inside the workflow:

- Both seed steps now read `GH_TOKEN` from **`secrets.GHCR_PAT || secrets.GITHUB_TOKEN`**, so
  supplying a `delete:packages` PAT as a repo secret turns pruning on with no further change. Absent
  the secret the expression falls back to `GITHUB_TOKEN` and behaviour is exactly as before — the
  wiring is inert until the secret exists.
- `ci/prune-sccache.sh <preset> <current-tag>` is **standalone**, so a backlog can also be reclaimed
  by hand with `GH_TOKEN=<pat>`. `DRY_RUN=1` lists without deleting.
- `seed-sccache.sh` counts the refusals and writes **"dead version(s) could not be reclaimed"**
  into the job summary. The previous shape logged `delete FAILED (non-fatal)` per version, which is
  exactly the sort of line that let the sibling package double its MSVC tag count unnoticed.

#### ⚠️ The 2026-08-07 finding: reporting *nothing* is the worse failure

The warm run was the **first republish over an existing tag**, so it was the first exercise of the
prune path — and on both seeded legs the step printed **not one line**. Not `deleted`, not
`PENDING`, not `jq not found`. The job summary therefore carried no backlog note, which reads as a
clean package. It was not: `fixpp-sccache` was holding **two orphaned untagged versions** (~1.3 GB),
and running the *same script* locally deleted both immediately.

The cause was structural, not a token problem. The listing was piped straight into `jq` with
`2>/dev/null`, so a failed `gh api` and a genuinely clean package produce the **same** empty result —
and the caller then recorded `pending=0`. A reclaim path that says "nothing to do" when it could not
even ask is worse than one that reports a backlog, because the second is visible.

Fixed by listing and parsing as separate steps: a failed list now emits
`prune: PENDING ? — could not LIST … nothing was examined, let alone deleted` plus the API's own
message, and `seed-sccache.sh` matches the `PENDING` marker **without requiring a numeric count** (a
`[0-9]*` parse silently dropped exactly the loudest case). Proven non-vacuous — with a deliberately
bad `GH_TOKEN` the path fires with `Bad credentials (HTTP 401)`; with a real token on a clean package
it stays silent.

Package state after the manual reclaim: **3 tags, 0 untagged.**

The same `GH_TOKEN` change is applied to the **Conan** seed step in `tier2.yml`. That is not
scope creep for its own sake: `fixpp-conan-cache` is the package where the defect is *proven*, it is
the same one-line expression, and leaving it out would mean the PAT fixes the new package while the
old one keeps accumulating.

### CLOSED — the package created itself, public, from CI

`ghcr.io/catalinserafimescu/fixpp-sccache` was created at 16:24:28Z by the cold run's own seed step,
with plain `GITHUB_TOKEN` and no bootstrap, as `visibility: public` /
`repository: CatalinSerafimescu/fixpp` — matching `fixpp-conan-cache`, `fixpp-libcxx-tsan` and
`fixpp-interop-counterparties`. Both concerns previously recorded here (a refused first push; a
private package 401-ing fork PRs into a permanent MISS) were unfounded. The `oras login` in the
restore step stays as belt-and-braces, not as a fix for something real.

## Running the A/B — the warm dispatch is GATED, not automatic

`workflow_dispatch` bypasses the `filter` job's gate check, so neither run needs a gate label:

```bash
gh workflow run tier2.yml --ref ci/231-tier2-sccache      # 1. COLD
# … then, only after the check below passes …
gh workflow run tier2.yml --ref ci/231-tier2-sccache      # 2. WARM
```

⚠️ **Do not fire the warm run on the cold run's green checkmark.** The seed step carries
`continue-on-error: true` — correct in steady state, wrong here: a failed publish leaves a green
cold run followed by a "warm" run that is silently a **second cold build**, i.e. six hours spent
measuring nothing. The first run is the one most likely to fail its push, because that is the run
that has to create the package.

Gate on the marker instead. Each leg's job summary must contain, literally:

```
sccache-cache SEEDED `sccache-<preset>-<toolset>`
```

and no `SEED FAILED` line. Both are emitted by `ci/seed-sccache.sh` into `$GITHUB_STEP_SUMMARY`;
the failure line is an `::error::` so it is not merely quiet text. The archive/on-disk sizes are
printed **before** the push, so a failed first run still yields the datum
`SCCACHE_CACHE_SIZE` needs to be tuned from.

Read off the cold run while it is there, since it is the only cold run that will be cheap to get:
the `Build` step wall time per leg, and — for the follow-up on the uncached dependency scan — how
much of it the `Scanning … for CXX dependencies` lines account for.

---

## Acceptance criteria

Numbering follows #231.

| # | criterion | status |
|---|---|---|
| 1 | `sccache --show-stats` in the job summary on every leg — requests, hits, **and** the non-cacheable/failure breakdown | **MET** — both halves, all three legs. Warm: release + debug **1456/1456 hits (100.00 %)**, 0 errors; asan 1456 misses (its cold pass), **0 non-cacheable / 0 failures** everywhere. The restore step ends with `--zero-stats`, so every rate is over a known-zero baseline. |
| 2 | warm-vs-cold `Build` wall time, back-to-back **on the same PR in the same session** | **PARTIALLY MET — deliberately not claimed as met.** The *mechanism* is established under control (`--zero-stats` baseline → 1456/1456 hits, 0 errors, on the same commit and preset). The **wall-clock ratios are observational, not a controlled A/B**: release 93m52s → 6m47s and debug 75m26s → 10m07s were measured ~14 h apart on different ephemeral runner hosts, so an unknown share of each ratio is host drift. Quote them as "observed", never as "the speedup is 13.8×". See *Why AC2 cannot be fully met here* below. asan's warm number is outstanding; it holds a seeded cache and gets measured free on the first `push:main` after merge. |
| 3 | one-TU `ninja -v` / `-t commands` excerpt confirming `/Z7` and the launcher | **MET** — shipped as a GATE, not an excerpt (see §4). Passed on all three legs in both runs: `OK: launcher present` / `OK: /Z7` / `OK: no /Zi`. Proven RED on an unfixed tree. |
| 4 | all three legs green, incl. the `Assert the packaging tier is registered` count check on `windows-msvc-release` | **MET** — warm run [31121588649]: all three legs `success` through the full `ctest` phase, `Build packages` green on `windows-msvc-release`. |
| 5 | explicit statement of what was **not** improved | **MET** — the `ctest` half, 81 min on the asan leg; see the top of this file. Cross-ref [#229]. |

### AC3 is a gate

`Assert the sccache prerequisites are on the cl command line` runs between Configure and Build and
fails the leg if the launcher is missing, if `/Z7` is missing on a Debug-config leg, if `/Zi` survived
alongside it, or if `windows-msvc-release` acquired a debug-info flag it does not have today.

This exists because every claim sccache rests on is invisible from the outside. Moving this lane to
the **Visual Studio generator** would silently drop the launcher — `CMAKE_<LANG>_COMPILER_LAUNCHER` is
honored by Ninja/Makefiles and *ignored* by the VS generator, which is the only reason this is
wireable here at all (`CMakePresets.json`'s `_base` pins `"generator": "Ninja"`). A preset change restoring `/Zi` would do the same. Both
turn the cache into a 0%-hit no-op on a lane that still reports green.

**Proven non-vacuous:** run against the *unfixed* tree (the local sandbox's `main` build), the three
checks report `ABSENT: sccache`, `ABSENT: -Z7`, `present: -Zi` — i.e. all three fire. A verification
grep never shown to be non-zero is a broken instrument, not a clean sweep
(`feedback_verification_grep_must_be_proven_nonzero_on_the_unfixed_tree`).

---

## Keep-or-revert

Keep only on a demonstrated hit rate on a warm re-run (AC2 + AC1 together). **Resolved: KEEP**, and
the keep rests on **AC1's hit rate**, which is controlled, not on the wall-clock ratios, which are
not. Both outcomes this section flagged as live were measured and neither materialised:
`windows-msvc-release` was the *best* leg rather than the poor one, and transfer overhead is small
in absolute terms (105 s on debug, 27 s on release).

⚠️ **What this section deliberately does NOT claim.** The two cross-host runs differed by
**≈2.5 h of `Build` across the two seeded legs**. That is an *observed delta between two runs*, not a
measured steady-state saving — attributing all of it to the cache would re-import through the back
door exactly the causal claim the AC2 downgrade above refuses. And there is **no ≈4 h figure**: asan
has never been measured warm, so any all-three-legs number would be a projection, which this project
has already been burned by once (`feedback_self_labelled_projection_still_cited_as_measured`, ~30×
wrong). The honest statement is: *the cache serves 100 % of compiles, and the two observed runs
differed by about 2.5 h.* Revisit after asan's first warm `push:main`.

[#231]: https://github.com/CatalinSerafimescu/fixpp/issues/231
[#229]: https://github.com/CatalinSerafimescu/fixpp/issues/229
[#177]: https://github.com/CatalinSerafimescu/fixpp/issues/177
[30880318695]: https://github.com/CatalinSerafimescu/fixpp/actions/runs/30880318695
[31114098100]: https://github.com/CatalinSerafimescu/fixpp/actions/runs/31114098100
[31121588649]: https://github.com/CatalinSerafimescu/fixpp/actions/runs/31121588649
