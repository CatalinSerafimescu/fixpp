#!/usr/bin/env bash
# #773 — run ci/seed-sccache.sh in the BACKGROUND, beside tier2.yml's test steps,
# and report it at the end of the job.
#
#   start <preset>  the save step. Points every LATER step at another sccache
#                   directory and server port (GITHUB_ENV), launches `run`
#                   detached, and returns once the seed has checked that the
#                   cache directory is quiescent (or has ended).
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
# Isolation of the archived directory, by construction. The seed reads
# SCCACHE_DIR while the test steps run, so nothing may write to it meanwhile.
# The fixpp build passes the sccache launcher only at Configure, but a later
# step can still compile in the same build tree (a test fixture, packaging).
# The condition this rests on: an sccache client reaches only a server on its
# own SCCACHE_SERVER_PORT, and a server's cache directory is fixed when that
# server starts, from the environment of the client that started it. `start`
# writes a different SCCACHE_DIR and SCCACHE_SERVER_PORT to GITHUB_ENV before it
# launches anything, so any server a later step starts serves another, empty
# directory. The server that served the archived directory was stopped by the
# `sccache statistics` step, and the seed checks that it is gone before it
# archives; `start` returns only after that check, so a server a later step
# starts cannot be mistaken for the old one.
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
  : "${GITHUB_ENV:?GITHUB_ENV must be set}"
  state="$(state_dir)"
  { rm -rf "$state" && mkdir -p "$state"; } || { echo "::error::could not create $state"; return 1; }

  # First, before anything is launched: later steps use another directory and port.
  local post_dir="${SCCACHE_DIR}.post-save" post_port=$(( ${SCCACHE_SERVER_PORT:-4226} + 1 ))
  { echo "SCCACHE_DIR=$post_dir"; echo "SCCACHE_SERVER_PORT=$post_port"; } >> "$GITHUB_ENV" \
    || { echo "::error::could not write $GITHUB_ENV; the save is not started"; return 1; }
  mkdir -p "$(posixpath "$post_dir")" || { echo "::error::could not create $post_dir; the save is not started"; return 1; }
  echo "sccache save: later steps use SCCACHE_DIR=$post_dir and SCCACHE_SERVER_PORT=$post_port; the save archives $SCCACHE_DIR"

  export SCCACHE_SAVE_STATE="$state" SCCACHE_SAVE_PRESET="$preset"
  export SCCACHE_SEED_QUIESCED_FILE="$state/quiesced"
  if on_windows; then
    # The state paths pass through PowerShell, a native process, so they are
    # handed over in Windows form, which bash on the far side also reads.
    SCCACHE_SAVE_STATE="$(cygpath -m "$state")"
    SCCACHE_SEED_QUIESCED_FILE="$SCCACHE_SAVE_STATE/quiesced"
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

  # Until the seed has checked the old server is gone, or has ended, the next step must not start.
  local bound="${SCCACHE_SAVE_QUIESCE_WAIT_S:-180}"
  while [ ! -e "$state/quiesced" ] && [ ! -e "$state/status" ] && [ "$waited" -lt "$bound" ]; do
    sleep 1; waited=$((waited + 1))
  done
  if [ -e "$state/quiesced" ] || [ -e "$state/status" ]; then
    echo "sccache save: the seed's quiescence check is done (waited ${waited}s); the save continues in the background"
  else
    echo "::warning::sccache save: the seed had not reported its quiescence check after ${bound}s; later steps still use the other directory and port"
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
