#!/bin/sh
# Prints the short commit of the repository, with -dirty if a tracked file has a change.
# Same text as cmake/TronGitCommit.cmake. For a Docker build: -e LT_GIT_COMMIT="$(tools/tron/git-commit.sh)".
cd "$(dirname "$0")/../.." || exit 1
commit=$(git rev-parse --short=9 HEAD) || exit 1
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    commit="$commit-dirty"
fi
echo "$commit"
