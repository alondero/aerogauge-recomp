#!/usr/bin/env bash

set -euo pipefail

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 <version>" >&2
  exit 2
fi

VERSION="$1"

if ! [[ "${VERSION}" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[a-zA-Z0-9.]+)?$ ]]; then
  echo "error: '${VERSION}' does not match v<MAJOR>.<MINOR>.<PATCH>" >&2
  exit 1
fi

CURRENT_BRANCH="$(git rev-parse --abbrev-ref HEAD)"
if [[ "${CURRENT_BRANCH}" != "main" ]]; then
  echo "error: must be on 'main' (currently on '${CURRENT_BRANCH}')." >&2
  echo "       Switch with: git checkout main" >&2
  exit 1
fi

git fetch origin main
HEAD_SHA="$(git rev-parse HEAD)"
REMOTE_SHA="$(git rev-parse origin/main)"
if [[ "${HEAD_SHA}" != "${REMOTE_SHA}" ]]; then
  echo "error: local main (${HEAD_SHA:0:7}) != origin/main (${REMOTE_SHA:0:7})." >&2
  echo "       Run: git pull --ff-only origin main" >&2
  exit 1
fi

if ! git rev-parse -q --verify "HEAD^2" >/dev/null 2>&1; then
  echo "error: HEAD (${HEAD_SHA:0:7}) is not a merge commit." >&2
  echo "       Past releases tag at a merge commit. For the inaugural release," >&2
  echo "       tag HEAD manually and dispatch with:" >&2
  echo "         git tag ${VERSION} HEAD && git push origin ${VERSION}" >&2
  echo "         gh workflow run 'Build & Release' --ref ${VERSION} \\" >&2
  echo "           -f tag=${VERSION} -f prerelease=false -f draft=false" >&2
  exit 1
fi

if git rev-parse -q --verify "refs/tags/${VERSION}" >/dev/null; then
  echo "error: tag '${VERSION}' already exists locally." >&2
  echo "       If you want to re-cut, delete first: git tag -d ${VERSION}" >&2
  exit 1
fi
if git ls-remote --tags origin "${VERSION}" 2>/dev/null | grep -q "${VERSION}"; then
  echo "error: tag '${VERSION}' already exists on origin." >&2
  exit 1
fi

echo "→ Tagging ${VERSION} at ${HEAD_SHA}"
git tag "${VERSION}" "${HEAD_SHA}"

echo "→ Pushing ${VERSION} to origin"
git push origin "${VERSION}"

echo "→ Dispatching Build & Release workflow against ${VERSION} (prerelease=false, draft=false)"
gh workflow run "Build & Release" --ref "${VERSION}" \
  -f "tag=${VERSION}" \
  -f "prerelease=false" \
  -f "draft=false"

RUN_ID=""
for _attempt in $(seq 1 15); do
  RUN_ID="$(gh run list --workflow="Build & Release" --limit 20 \
              --json databaseId,status,createdAt \
              --jq 'sort_by(.createdAt) | reverse | .[] | select(.status=="in_progress" or .status=="queued") | .databaseId' \
              2>/dev/null | head -n 1 || true)"
  if [[ -n "${RUN_ID}" ]]; then
    break
  fi
  sleep 2
done

if [[ -z "${RUN_ID}" ]]; then
  echo "error: timed out locating dispatched run. List manually:" >&2
  echo "         gh run list --workflow='Build & Release' --limit 5" >&2
  exit 1
fi

echo
echo "✓ Workflow dispatched."
echo "  Version:    ${VERSION}"
echo "  Tag SHA:    ${HEAD_SHA}"
echo "  Run ID:     ${RUN_ID}"
echo
echo "Next: ./.claude/skills/release/scripts/wait-for-build.sh ${RUN_ID}"
