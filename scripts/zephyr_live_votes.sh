#!/usr/bin/env bash
# Report individual approvals on the current head before a push can dismiss them.
# Every review page and the independent reviewDecision must be readable, and the
# head must remain unchanged while those endpoints are probed.
#
#   scripts/zephyr_live_votes.sh <pr-number>...
#   scripts/zephyr_live_votes.sh --branch <branch>
#
# Exit status: 0 no approval, 1 approval present, 2 incomplete/invalid probe or usage.
# The pre-push gate may override only status 1 with ZEPHYR_GATE_ALLOW_DISMISS=1.
set -euo pipefail

REPO="${ZEPHYR_REPO:-zephyrproject-rtos/zephyr}"

usage() { echo "usage: $0 <pr-number>... | --branch <branch>" >&2; exit 2; }

[ $# -ge 1 ] || usage
if [ "$1" = "--branch" ]; then
	[ $# -eq 2 ] || usage
	if ! PRS=$(gh pr list --repo "$REPO" --head "$2" --state open --json number --jq '.[].number'); then
		echo "FAIL could not list pull requests for branch $2" >&2
		exit 2
	fi
	if [ -z "$PRS" ]; then
		echo "no open PR for branch $2; nothing to lose"
		exit 0
	fi
else
	PRS="$*"
fi

rc=0
for n in $PRS; do
	[[ "$n" =~ ^[0-9]+$ ]] || usage
	if ! head=$(gh api "repos/$REPO/pulls/$n" --jq .head.sha) ||
		[[ ! "$head" =~ ^[[:xdigit:]]{40}$ ]]; then
		echo "FAIL #$n: could not read a valid PR head" >&2
		rc=2
		continue
	fi
	if ! reviews=$(gh api "repos/$REPO/pulls/$n/reviews" --paginate); then
		echo "FAIL #$n: could not read reviews" >&2
		rc=2
		continue
	fi
	# gh --paginate emits one JSON array per page, not one combined array.
	if ! reviews=$(printf '%s' "$reviews" | jq -sce '
		if length == 0 or any(.[]; type != "array") then error("invalid review pages")
		else [ .[][] ] end
		| if any(.[]; type != "object" or
			(.state != "APPROVED" and .state != "CHANGES_REQUESTED" and
			 .state != "COMMENTED" and .state != "DISMISSED" and .state != "PENDING"))
		  then error("invalid review record") else . end
		| if any(.[]; (.state == "APPROVED" or .state == "CHANGES_REQUESTED") and
			((.commit_id | type) != "string" or
			 (.commit_id | test("^[[:xdigit:]]{40}$") | not) or
			 (.user.login | type) != "string" or
			 .user.login == "")) then error("incomplete review vote") else . end'); then
		echo "FAIL #$n: could not parse complete reviews" >&2
		rc=2
		continue
	fi
	on_head=$(printf '%s' "$reviews" | jq -r --arg h "$head" \
		'[.[] | select(.state == "APPROVED" and .commit_id == $h)] | length')
	approvers=$(printf '%s' "$reviews" | jq -r --arg h "$head" \
		'[.[] | select(.state == "APPROVED" and .commit_id == $h) | .user.login]
		 | unique | join(", ")')
	blocked=$(printf '%s' "$reviews" | jq -r \
		'[.[] | select(.state == "CHANGES_REQUESTED") | .user.login] | unique | join(", ")')
	if ! decision=$(gh pr view "$n" --repo "$REPO" --json reviewDecision --jq '.reviewDecision // "NONE"'); then
		echo "FAIL #$n: could not read the review decision" >&2
		rc=2
		continue
	fi
	case "$decision" in
	APPROVED|CHANGES_REQUESTED|REVIEW_REQUIRED|NONE) ;;
	*) echo "FAIL #$n: invalid review decision" >&2; rc=2; continue ;;
	esac
	if ! final_head=$(gh api "repos/$REPO/pulls/$n" --jq .head.sha) ||
		[ "$final_head" != "$head" ]; then
		echo "FAIL #$n: PR head changed or could not be re-read; retry the probe" >&2
		rc=2
		continue
	fi
	if { [ "$decision" = "APPROVED" ] && [ "$on_head" -eq 0 ]; } ||
		{ [ "$decision" = "CHANGES_REQUESTED" ] && [ -z "$blocked" ]; }; then
		echo "FAIL #$n: review decision disagrees with the review scan" >&2
		rc=2
		continue
	fi
	if [ "$on_head" -gt 0 ]; then
		echo "FAIL #$n: $on_head approval(s) sit on the current head ($approvers)"
		echo "          a push may dismiss them"
		[ "$rc" -eq 2 ] || rc=1
	else
		printf 'ok   #%s: no approval on head' "$n"
		[ -n "$blocked" ] && printf ' (changes requested by %s)' "$blocked"
		printf '\n'
	fi
done
exit "$rc"
