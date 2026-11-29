#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
cd "$DIR"
# Match install/sd-worker.sh on the stock executable, not its version label.
case "$(sha256sum '/usr/bin/MPC Sample' | cut -d ' ' -f 1)" in
    b6584cba76e416e432ad202509099d34373dc2c3d6a8fb625f5678bf0193b508) ;;
    2271252ffded26830546d4ee1852e39a2c1f4c574a40c47fba10b5a397727ec2) ;;
    473fb7260e597e61cc55d9d30595eb9d9aa1304ff1b88960e633ad19457dc91a) ;;
    *) echo 'Unknown stock firmware' >&2; exit 1 ;;
esac
sha256sum -c SHA256SUMS

umask 077
RUNTIME=$DIR/runtime
mkdir "$RUNTIME"
child=
interrupted=0
cleanup() {
    status=$?
    trap - EXIT
    trap '' INT TERM
    if [ -n "$child" ]; then
        kill -TERM "$child" 2>/dev/null || true
        for second in 1 2 3 4 5; do
            kill -0 "$child" 2>/dev/null || break
            sleep 1
        done
        kill -KILL "$child" 2>/dev/null || true
        wait "$child" 2>/dev/null || true
    fi
    sh ./restore-stock.sh || status=1
    rm -f "$DIR/sd-folder" || status=1
    rm -rf "$RUNTIME" || status=1
    exit "$status"
}
interrupt() {
    interrupted=$1
    [ -z "$child" ] || exit "$interrupted"
}
run() {
    # Keep the launcher waiting in the foreground so it can reap the app on a signal.
    [ "$interrupted" = 0 ] || exit "$interrupted"
    "$@" &
    child=$!
    [ "$interrupted" = 0 ] || exit "$interrupted"
    result=0
    wait "$child" || result=$?
    child=
    return "$result"
}
trap cleanup EXIT
trap 'interrupt 130' INT
trap 'interrupt 143' TERM

chmod 700 ./sample-base
run ./sample-base --self-test "$RUNTIME/test.wav"
rm -f "$RUNTIME/test.wav"
# Only this app's own card folder receives settings. No command reads the log argument.
case "${1:-}" in
    /*) [ ! -d "${1%/}/firmware/mpc-calculator" ] ||
        printf '%s\n' "${1%/}/firmware/mpc-calculator" > "$DIR/sd-folder" ;;
esac
# MP Selector already redirects this script's output to its session log.
run ./sample-base --app calculator --runtime-dir "$RUNTIME"
