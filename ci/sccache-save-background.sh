#!/usr/bin/env bash
# #773 — run ci/seed-sccache.sh in the BACKGROUND, beside tier2.yml's test steps,
# and report it at the end of the job.
#
#   start <preset>  the save step. Launches `run` detached and returns once the
#                   seed has finished its LOCAL stages (quiescence check, list +
#                   group, tar, checksum, tree walk), or has ended, so only the
#                   upload and the prune run beside the later steps.
#   run <preset>    the detached half: runs the seed with its output in the state
#                   directory's save.log, its step-summary lines in summary.md, and
#                   its exit status, written once it ends, in status.
#   wait            the wait step. Waits for status within the job's remaining
#                   time and within the step's own timeout-minutes (each less a
#                   margin, so the log is printed before either ends the step),
#                   prints the save's log, appends its summary lines to this
#                   step's summary, and exits with the save's status (1 when it
#                   did not end in time).
#
# The state directory is SCCACHE_SAVE_STATE, by default
# <RUNNER_TEMP>/sccache-save. It is cleared by `start` and read by `wait`.
#
# Isolation of the archived directory. The condition it rests on: the archive is
# complete on disk before any later step runs. `start` returns only once the
# seed has written SCCACHE_SEED_LOCAL_DONE_FILE, after its last read of
# SCCACHE_DIR, or has ended; after that the seed reads only its own parts, so a
# later step may use SCCACHE_DIR (a test fixture or packaging that compiles in
# the same build tree reaches the warm cache) without touching the archive. The
# disk-heavy stages also stay out of the test steps' window. When the bound on
# that wait runs out, `start` warns and returns, and the condition no longer
# holds for that run: the warning says so.
#
# Windows detachment (`start`): the launch goes through PowerShell's
# Start-Process without redirection, i.e. ShellExecute, which does not hand the
# step's output pipe to the new process, so the step can end while the save
# runs; Actions stops leftover processes at job end. The paths reach the
# detached process through the environment, not its argument list. The detached
# PowerShell sets its own priority class to BelowNormal before it starts bash,
# and Windows gives a new process its creator's BelowNormal class, so every
# process of the save runs below the tests; `run` logs the class it got.
#
# Usage (from the library root):
#   ci/sccache-save-background.sh start windows-msvc-debug
#   ci/sccache-save-background.sh wait
set -uo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=ci/sccache-cache-key.sh
. "$here/sccache-cache-key.sh"

state_dir() {
  if [ -n "${SCCACHE_SAVE_STATE:-}" ]; then printf '%s' "$SCCACHE_SAVE_STATE"
  else printf '%s/sccache-save' "$(posixpath "${RUNNER_TEMP:?RUNNER_TEMP or SCCACHE_SAVE_STATE must be set}")"; fi
}

on_windows() { case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) return 0 ;; *) return 1 ;; esac; }

cmd_start() {
  local preset="${1:?usage: sccache-save-background.sh start <preset>}" state waited=0
  : "${SCCACHE_DIR:?SCCACHE_DIR must be set (the workflow sets it job-wide)}"
  state="$(state_dir)"
  { rm -rf "$state" && mkdir -p "$state"; } || { echo "::error::could not create $state"; return 1; }

  export SCCACHE_SAVE_STATE="$state" SCCACHE_SAVE_PRESET="$preset"
  export SCCACHE_SEED_LOCAL_DONE_FILE="$state/local-done"
  if on_windows; then
    # The state paths pass through PowerShell, a native process, so they are
    # handed over in Windows form, which bash on the far side also reads.
    SCCACHE_SAVE_STATE="$(cygpath -m "$state")"
    SCCACHE_SEED_LOCAL_DONE_FILE="$SCCACHE_SAVE_STATE/local-done"
    export SCCACHE_SAVE_BASH SCCACHE_SAVE_SCRIPT
    SCCACHE_SAVE_BASH="$(cygpath -w "$BASH")"
    SCCACHE_SAVE_SCRIPT="$(cygpath -m "$here/sccache-save-background.sh")"
    cat > "$state/launch.ps1" <<'PS1'
$ErrorActionPreference = 'Stop'
$inner = @'
[System.Diagnostics.Process]::GetCurrentProcess().PriorityClass = [System.Diagnostics.ProcessPriorityClass]::BelowNormal
& $env:SCCACHE_SAVE_BASH $env:SCCACHE_SAVE_SCRIPT run $env:SCCACHE_SAVE_PRESET
exit $LASTEXITCODE
'@
$enc = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
$p = Start-Process -FilePath (Get-Process -Id $PID).Path -ArgumentList '-NoProfile', '-NonInteractive', '-EncodedCommand', $enc -WindowStyle Hidden -PassThru
Write-Output "sccache save: launched, process $($p.Id)"
PS1
    pwsh -NoProfile -NonInteractive -File "$(cygpath -w "$state/launch.ps1")" \
      || { echo "::error::could not launch the background save"; return 1; }
  else
    nohup bash "$here/sccache-save-background.sh" run "$preset" >/dev/null 2>&1 </dev/null &
    echo "sccache save: launched, process $!"
  fi
  : > "$state/launched"

  # Until the seed's local stages are done, or it has ended, the next step must
  # not start. The bound covers the local stages of a full cache with a wide
  # margin; re-derive it from the seed's `sccache-cache seed timing` lines
  # (quiescence wait, list + group, tar, checksum, tree walk) on push:main runs.
  local bound="${SCCACHE_SAVE_LOCAL_WAIT_S:-2400}"
  while [ ! -e "$state/local-done" ] && [ ! -e "$state/status" ] && [ "$waited" -lt "$bound" ]; do
    sleep 1; waited=$((waited + 1))
  done
  if [ -e "$state/local-done" ] || [ -e "$state/status" ]; then
    echo "sccache save: the seed's local stages are done (waited ${waited}s); only the upload continues in the background"
  else
    echo "::warning::sccache save: the seed's local stages had not finished after ${bound}s; later steps now run while the save still reads $SCCACHE_DIR, so a compile in a later step can change what is archived"
  fi
  return 0
}

cmd_run() {
  local preset="${1:?usage: sccache-save-background.sh run <preset>}" state rc=0 winpid
  state="$(state_dir)"
  exec >"$state/save.log" 2>&1 </dev/null
  export GITHUB_STEP_SUMMARY="$state/summary.md"
  if on_windows && [ -r "/proc/$$/winpid" ]; then
    winpid="$(cat "/proc/$$/winpid")"
    echo "sccache save: priority class of the save's shell: $(pwsh -NoProfile -NonInteractive -Command "(Get-Process -Id $winpid).PriorityClass" 2>&1)"
  fi
  "$here/seed-sccache.sh" "$preset" || rc=$?
  printf '%s\n' "$rc" > "$state/status.tmp" && mv "$state/status.tmp" "$state/status"
}

cmd_wait() {
  local state now deadline start="${FIXPP_JOB_START_EPOCH:-}" job_min="${SCCACHE_SAVE_JOB_TIMEOUT_MIN:-}"
  local reserve="${SCCACHE_SAVE_RESERVE_S:-300}" poll="${SCCACHE_SAVE_POLL_S:-15}" t=$SECONDS rc line
  local step_min="${SCCACHE_SAVE_STEP_TIMEOUT_MIN:-}" step_deadline
  step_deadline=$(( $(date +%s) + ${step_min:-0} * 60 - 60 ))
  state="$(state_dir)"
  if [ ! -e "$state/launched" ]; then
    echo "sccache save: the background save was not started (an earlier step failed, or skipped it); nothing to wait for."
    return 0
  fi
  # The bound: the job's start plus its timeout-minutes, less a reserve for the
  # steps after this one, and this step's start plus its own timeout-minutes, less
  # a minute to print the log; the earlier of the two. A bound that cannot be
  # derived is said, and not waited on.
  if [[ "$start" =~ ^[0-9]+$ && "$job_min" =~ ^[0-9]+$ && "$step_min" =~ ^[0-9]+$ && "$reserve" =~ ^[0-9]+$ && "$poll" =~ ^[1-9][0-9]*$ ]]; then
    deadline=$(( start + job_min * 60 - reserve ))
    if [ "$step_deadline" -lt "$deadline" ]; then deadline=$step_deadline; fi
  else
    deadline=0
    echo "::warning::sccache save: cannot derive the wait bound (FIXPP_JOB_START_EPOCH='$start', SCCACHE_SAVE_JOB_TIMEOUT_MIN='$job_min', SCCACHE_SAVE_STEP_TIMEOUT_MIN='$step_min', SCCACHE_SAVE_RESERVE_S='$reserve', SCCACHE_SAVE_POLL_S='$poll'); not waiting."
  fi
  now="$(date +%s)"
  while [ ! -e "$state/status" ] && [ "$now" -lt "$deadline" ]; do
    sleep "$poll"; now="$(date +%s)"
  done
  echo "sccache save: waited $(( SECONDS - t )) s for the background save"
  echo "----- background save log -----"
  cat "$state/save.log" 2>/dev/null || echo "(no save log)"
  echo "----- end of background save log -----"
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ] && [ -f "$state/summary.md" ]; then
    cat "$state/summary.md" >> "$GITHUB_STEP_SUMMARY"
  fi
  if [ ! -e "$state/status" ]; then
    line="::warning::sccache save: the background save did not end within the job's remaining time. It is stopped at job end and publishes nothing new (oras writes the tag after every part)."
    echo "$line"
    if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then echo "$line" >> "$GITHUB_STEP_SUMMARY"; fi
    return 1
  fi
  rc="$(cat "$state/status")"
  [ "$rc" = 0 ] && return 0
  echo "::error::sccache save: the background save exited $rc (its log is above)."
  return 1
}

case "${1:-}" in
  start) shift; cmd_start "$@" ;;
  run)   shift; cmd_run "$@" ;;
  wait)  shift; cmd_wait "$@" ;;
  *) echo "usage: sccache-save-background.sh start <preset> | run <preset> | wait" >&2; exit 2 ;;
esac
