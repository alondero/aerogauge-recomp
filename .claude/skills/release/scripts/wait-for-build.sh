#!/usr/bin/env bash

set -euo pipefail

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 <run-id>" >&2
  exit 2
fi

RUN_ID="$1"

if ! [[ "${RUN_ID}" =~ ^[0-9]+$ ]]; then
  echo "error: '${RUN_ID}' does not look like a run ID (digits only)." >&2
  exit 1
fi

echo "→ Watching run ${RUN_ID} (Ctrl-C to detach; the run will keep going)"
echo

gh run watch "${RUN_ID}" --exit-status --interval 30

echo
echo "✓ Run ${RUN_ID} succeeded."
echo
gh run view "${RUN_ID}" --json headSha,headBranch,conclusion \
   --jq '"  HEAD:      \(.headSha)\n  Branch:    \(.headBranch)\n  Conclusion: \(.conclusion)"'
