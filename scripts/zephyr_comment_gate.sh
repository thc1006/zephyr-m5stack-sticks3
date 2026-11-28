#!/usr/bin/env bash
# Refuse another issue comment when the last visible human comment is ours.
# Read every page; failed probes and unidentified visible authors fail closed.
# Known automation accounts can have GitHub type User, so check those logins too.
#
#   scripts/zephyr_comment_gate.sh <pr-number>...
#   scripts/zephyr_comment_gate.sh --branch <branch>
#
# Exit status:
#   0  the last human comment is someone else's, or there are none
#   1  the last human comment is ours, or the probe could not run
set -euo pipefail

REPO="${ZEPHYR_REPO:-zephyrproject-rtos/zephyr}"
ME="${ZEPHYR_LOGIN:-thc1006}"

if [ "${1:-}" = "--branch" ]; then
	[ $# -eq 2 ] || { echo "usage: $0 --branch <branch>" >&2; exit 2; }
	# NOT `set -- $(gh ...)`: a failed lookup yields an empty list, which would read as
	# "no open PR" and exit 0. That is the false-clean this file exists to avoid.
	br="$2"
	if ! prs=$(gh pr list --repo "$REPO" --head "$br" --state open --json number --jq '.[].number' 2>&1); then
		echo "FAIL: could not list PRs for branch $br; refusing to report a clean result"
		echo "      $prs" | head -2
		exit 1
	fi
	set -- $prs
	if [ $# -eq 0 ]; then
		echo "no open PR for branch $br; nothing to comment on"
		exit 0
	fi
fi

[ $# -ge 1 ] || { echo "usage: $0 <pr-number>... | --branch <branch>" >&2; exit 2; }
command -v gh >/dev/null 2>&1 || { echo "FAIL: gh is not installed; this is a FAIL, not a skip" >&2; exit 1; }

rc=0
for n in "$@"; do
	q='query($owner:String!,$name:String!,$n:Int!,$endCursor:String){
	     repository(owner:$owner,name:$name){ pullRequest(number:$n){
	       comments(first:100,after:$endCursor){ pageInfo{hasNextPage endCursor}
	         nodes{isMinimized author{login __typename} bodyText} } } } }'
	owner="${REPO%%/*}"; name="${REPO##*/}"
	if ! out=$(gh api graphql --paginate -f query="$q" -F owner="$owner" -F name="$name" -F n="$n" 2>&1); then
		echo "FAIL #$n: could not read comments; refusing to report a clean result"
		echo "          $out" | head -2
		rc=1
		continue
	fi

	if ! summary=$(
		printf '%s' "$out" | jq -s . | python3 -c '
import json,sys
pages=json.load(sys.stdin)
if not isinstance(pages,list) or not pages:
    raise ValueError("missing comment pages")
d=[]
cursors=set()
for i,page in enumerate(pages):
    if page.get("errors"):
        raise ValueError("GraphQL returned errors")
    connection=page["data"]["repository"]["pullRequest"]["comments"]
    nodes=connection["nodes"]
    info=connection["pageInfo"]
    more=info["hasNextPage"]
    if not isinstance(nodes,list) or not isinstance(more,bool) or more != (i < len(pages)-1):
        raise ValueError("incomplete comment pagination")
    if more:
        cursor=info["endCursor"]
        if not isinstance(cursor,str) or not cursor or cursor in cursors:
            raise ValueError("invalid comment cursor")
        cursors.add(cursor)
    d.extend(nodes)
me=sys.argv[1]
vis=[]
for c in d:
    if not isinstance(c["isMinimized"],bool):
        raise ValueError("invalid minimized flag")
    if c["isMinimized"]:
        continue
    author=c["author"]
    if not isinstance(author,dict) or not isinstance(author.get("login"),str) or not author["login"]:
        raise ValueError("cannot identify a visible comment author")
    if not isinstance(author.get("__typename"),str) or not author["__typename"]:
        raise ValueError("cannot classify a visible comment author")
    if not isinstance(c["bodyText"],str):
        raise ValueError("invalid comment body")
    if author["__typename"]!="Bot" and author["login"] not in {"copilot-pull-request-reviewer","zephyrbot"}:
        vis.append(c)
ours=[c for c in vis if c["author"]["login"]==me]
theirs=[c for c in vis if c["author"]["login"]!=me]
last=vis[-1]["author"]["login"] if vis else "-"
print(last, len(ours), len(theirs),
      sum(len(c["bodyText"].split()) for c in ours),
      sum(len(c["bodyText"].split()) for c in theirs))
' "$ME"
	); then
		echo "FAIL #$n: could not parse complete comments; refusing to report a clean result"
		rc=1
		continue
	fi
	read -r last ours theirs ourw theirw <<<"$summary"

	if [ "$last" = "$ME" ]; then
		echo "FAIL #$n: the last visible comment is already ours ($ours ours / $theirs theirs, $ourw words / $theirw)"
		echo "          put the state in the PR body instead, or answer a person"
		rc=1
	else
		printf 'ok   #%s: last comment is %s (%s ours / %s theirs, %s words / %s)\n' \
			"$n" "$last" "$ours" "$theirs" "$ourw" "$theirw"
	fi
done

exit $rc
