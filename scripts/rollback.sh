#!/usr/bin/env bash
# Roll back the working tree to the last known-good commit or tag (plan 12.1 / P7).
#
#   scripts/rollback.sh                 # show the last commits and the rollback target
#   scripts/rollback.sh --apply <ref>   # hard reset to <ref> (requires explicit ref)
#
# A rollback is destructive for uncommitted work, so it never runs implicitly.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

if [[ "${1:-}" != "--apply" ]]; then
  echo "Recent commits:"
  git log --oneline -10
  echo
  echo "Tags:"
  git tag --sort=-creatordate | head -5 || true
  echo
  echo "Usage: scripts/rollback.sh --apply <ref>   (e.g. HEAD~1 or a tag)"
  exit 0
fi

REF="${2:-}"
if [[ -z "$REF" ]]; then
  echo "error: --apply requires a target ref" >&2
  exit 2
fi
if [[ -n "$(git status --porcelain)" ]]; then
  echo "error: working tree has uncommitted changes; commit or stash them first" >&2
  exit 3
fi
echo "Rolling back to $REF ($(git rev-parse --short "$REF"))"
git reset --hard "$REF"
echo "done. Push with: git push --force-with-lease origin HEAD"
