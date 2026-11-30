#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
cd "$(dirname "$0")/.."
docker build --platform linux/arm64 -t sample-base-builder-base base/tools
docker build --platform linux/arm64 -t sample-base-builder - <<'DOCKERFILE'
FROM sample-base-builder-base
RUN apt-get update && apt-get install -y --no-install-recommends python3-pil \
    && rm -rf /var/lib/apt/lists/*
DOCKERFILE
