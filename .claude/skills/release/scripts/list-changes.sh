#!/usr/bin/env bash

set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "Usage: $0 <base-tag> [head-ref]" >&2
  exit 2
fi

BASE_TAG="$1"
HEAD_REF="${2:-HEAD}"

if ! git rev-parse -q --verify "${BASE_TAG}^{commit}" >/dev/null 2>&1 \
   && ! git rev-parse -q --verify "${BASE_TAG}" >/dev/null 2>&1; then
  echo "error: base ref '${BASE_TAG}' does not exist locally" >&2
  echo "       For the inaugural release, pass the first-commit SHA instead of a tag." >&2
  exit 1
fi

BASE_DATE_ISO="$(git log -1 --format='%cI' "${BASE_TAG}")"
HEAD_SHA="$(git rev-parse "${HEAD_REF}")"
HEAD_SHORT="$(git rev-parse --short "${HEAD_SHA}")"
HEAD_SUBJECT="$(git log -1 --format='%s' "${HEAD_REF}")"
HEAD_DATE="$(git log -1 --format='%ai' "${HEAD_REF}")"

echo "## Change summary: ${BASE_TAG} → ${HEAD_REF}"
echo
echo "**Base:** \`${BASE_TAG}\` (${BASE_DATE_ISO})"
echo "**Head:** \`${HEAD_SHORT}\` — ${HEAD_SUBJECT} (${HEAD_DATE})"
echo

echo "### Commits since ${BASE_TAG}"
echo
echo '```'
git log --no-merges --oneline "${BASE_TAG}..${HEAD_REF}" || true
echo '```'
echo

echo "### Merged PRs since ${BASE_TAG}"
echo
TMP_BASE="${TMPDIR:-${TMP:-${TEMP:-/tmp}}}"
if command -v cygpath >/dev/null 2>&1; then
  TMP_BASE="$(cygpath -w "${TMP_BASE}" 2>/dev/null || printf '%s' "${TMP_BASE}")"
fi
PRS_JSON="${TMP_BASE}/agprs.$$.json"
ISSUES_JSON="${TMP_BASE}/agiss.$$.json"
trap 'rm -f "${PRS_JSON}" "${ISSUES_JSON}"' EXIT
gh pr list --state merged --base main --limit 200 \
  --json number,title,mergedAt,author > "${PRS_JSON}"
PRS="$(jq -r --arg base "${BASE_DATE_ISO}" \
  '[.[] | select(.mergedAt >= $base)] | sort_by(.mergedAt) | .[] | "- **PR #\(.number)** (\(.mergedAt[:10])) — \(.title) — _@\(.author.login // "ghost")_"' \
  "${PRS_JSON}")"
if [[ -n "${PRS}" ]]; then
  echo "${PRS}"
else
  echo "_None merged to main since \`${BASE_TAG}\`._"
fi
echo

echo "### Closed issues since ${BASE_TAG}"
echo
gh issue list --state closed --limit 200 \
  --json number,title,closedAt > "${ISSUES_JSON}"
ISSUES="$(jq -r --arg base "${BASE_DATE_ISO}" \
  '[.[] | select(.closedAt >= $base)] | sort_by(.closedAt) | .[] | "- **#\(.number)** (\(.closedAt[:10])) — \(.title)"' \
  "${ISSUES_JSON}")"
if [[ -n "${ISSUES}" ]]; then
  echo "${ISSUES}"
else
  echo "_None closed since \`${BASE_TAG}\`._"
fi
echo

echo "### Tag target recommendation"
echo
TAG_TARGET="$(git log --merges --first-parent -n 1 --format='%H %s' "${HEAD_REF}" || true)"
echo "Most recent merge commit on \`${HEAD_REF}\`:"
echo
echo '```'
echo "${TAG_TARGET:-<no merge commits on this ref — inaugural release>}"
echo '```'
echo
if [[ -n "${TAG_TARGET}" ]]; then
  echo "Tag \`<new-version>\` should point at \`$(echo "${TAG_TARGET}" | awk '{print $1}' | cut -c1-7)\`."
else
  echo "No merge commits on this ref — for the inaugural release, tag HEAD (or the"
  echo "first commit on main) directly. See references/prior-release-format.md."
fi
