#!/usr/bin/env bash
set -u

if [ "$#" -gt 1 ] || [ "${1:-}" = "--help" ] || [ "${1:-}" = "-h" ]; then
    echo "Usage: $0 [commit]"
    echo "Checks all GitHub Actions runs for the commit (default: HEAD)."
    echo "Exit status: 0 = all succeeded, 1 = at least one failed, 2 = incomplete or error."
    if [ "$#" -gt 1 ]; then
        exit 2
    fi
    exit 0
fi

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd) || exit 2
cd -- "$script_dir/.." || exit 2

if ! commit=$(git rev-parse --verify "${1:-HEAD}^{commit}"); then
    echo "Error: cannot resolve commit." >&2
    exit 2
fi

if ! runs=$(gh api --paginate "repos/{owner}/{repo}/actions/runs?head_sha=$commit&per_page=100" \
    --jq '.workflow_runs[] | [(.name // "-"), (.status // "-"), (.conclusion // "-"), (.html_url // "-")] | @tsv'); then
    echo "Error: could not retrieve GitHub Actions runs." >&2
    exit 2
fi

echo "Commit: $commit"
if [ -z "$runs" ]; then
    echo "No GitHub Actions runs found for this commit."
    exit 2
fi

failed=0
incomplete=0
while IFS=$'\t' read -r name status conclusion url; do
    printf '%s: %s / %s\n  %s\n' "$name" "$status" "$conclusion" "$url"
    if [ "$status" != "completed" ]; then
        incomplete=1
        continue
    fi
    case "$conclusion" in
        success) ;;
        failure|timed_out|startup_failure|action_required) failed=1 ;;
        *) incomplete=1 ;;
    esac
done <<< "$runs"

if [ "$failed" -ne 0 ]; then
    echo "Result: at least one run failed."
    exit 1
fi
if [ "$incomplete" -ne 0 ]; then
    echo "Result: not all runs completed successfully."
    exit 2
fi
echo "Result: all runs succeeded."
