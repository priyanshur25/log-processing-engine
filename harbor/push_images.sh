#!/usr/bin/env bash
# Build and push Docker images to Harbor.
#
# Usage:
#   HARBOR_HOST=localhost:8080 HARBOR_PROJECT=log-engine ./harbor/push_images.sh
#
# Required env:
#   HARBOR_HOST      Harbor registry host (e.g., localhost:8080 or registry.company.com)
#   HARBOR_PROJECT   Harbor project name
# Optional env:
#   HARBOR_USER      Harbor username (default: admin)
#   HARBOR_PASS      Harbor password
#   TAG              Image tag (default: latest)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

HARBOR_HOST="${HARBOR_HOST:?HARBOR_HOST is required}"
HARBOR_PROJECT="${HARBOR_PROJECT:?HARBOR_PROJECT is required}"
HARBOR_USER="${HARBOR_USER:-admin}"
TAG="${TAG:-latest}"

login() {
    echo "Logging into Harbor at $HARBOR_HOST..."
    echo "$HARBOR_PASS" | docker login "$HARBOR_HOST" -u "$HARBOR_USER" --password-stdin
}

push_lang() {
    local lang="$1"
    local dockerfile="$ROOT/$lang/Dockerfile"
    local context="$ROOT"
    local image="$HARBOR_HOST/$HARBOR_PROJECT/log-engine-$lang:$TAG"

    echo "Building $lang image..."
    docker build -t "$image" -f "$dockerfile" "$context"

    echo "Pushing $image..."
    docker push "$image"
}

main() {
    login
    push_lang python
    push_lang cpp
    push_lang rust
    echo ""
    echo "All images pushed to Harbor project: $HARBOR_PROJECT"
    echo "  $HARBOR_HOST/$HARBOR_PROJECT/log-engine-python:$TAG"
    echo "  $HARBOR_HOST/$HARBOR_PROJECT/log-engine-cpp:$TAG"
    echo "  $HARBOR_HOST/$HARBOR_PROJECT/log-engine-rust:$TAG"
}

main
