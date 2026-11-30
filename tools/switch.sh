#!/bin/bash
# Compile la version Switch sur GitHub (commit courant) et la telecharge
# dans build/switch-pack. A lancer dans Git Bash, avec gh connecte.
cd "$(dirname "$0")/.." && git push -q origin main || exit 1
head=$(git rev-parse HEAD)
for _ in 1 2 3 4 5 6 7 8; do
    sleep 5
    id=$(gh run list --limit 3 --json databaseId,headSha --jq ".[]|select(.headSha==\"$head\")|.databaseId" | head -1)
    [ -n "$id" ] && break
done
[ -n "$id" ] || { echo "aucune compilation trouvee"; exit 1; }
gh run watch "$id" --exit-status --interval 15 >/dev/null 2>&1
result=$?
gh run view "$id" --log-failed 2>/dev/null | grep -iE 'error|undefined' | cut -c1-250 | head -20
if [ $result = 0 ]; then
    rm -rf build/switch-pack
    gh run download "$id" -n milara-switch -D build/switch-pack && ls -la build/switch-pack/milara.nro
fi
exit $result
