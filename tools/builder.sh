#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
case "$(uname -s)" in
    MINGW*|MSYS*) root=$(pwd -W); export MSYS_NO_PATHCONV=1 ;;
    *) root=$PWD ;;
esac
set -- sample-base-builder "$@"
if [ "${CALCULATOR_BUILD_AS_HOST:-0}" = 1 ]; then
    # Keep cached checkouts owned by the runner and accessible to Git in Docker.
    set -- --user "$(id -u):$(id -g)" -e HOME=/tmp "$@"
fi
exec docker run --rm --platform linux/arm64 --mount "type=bind,source=$root,target=/work" \
    -e PYTHONDONTWRITEBYTECODE=1 "$@"
