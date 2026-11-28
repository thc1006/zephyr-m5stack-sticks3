#!/usr/bin/env bash
# Pre-push gate for Zephyr upstream pull requests.
#
# Run this BEFORE pushing, not after. On 2026-08-09 a pull request went out with a
# 76-character line in its commit body, Zephyr's gitlint rejects at 75, and CI went
# red for a reason that was fully catchable here. Monitoring after the push is the
# wrong layer: it structurally cannot beat GitHub's own notification.
#
#   scripts/zephyr_pr_gate.sh <worktree> [base]
#
#   worktree  a checkout with the commit to be pushed at HEAD
#   base      what to diff against, default origin/main
#
# Exits non-zero if anything fails, so it can gate a push:
#
#   scripts/zephyr_pr_gate.sh ../wt-fix && git -C ../wt-fix push ...
#
# Requires docker or podman and the configured Zephyr CI image.
set -euo pipefail

IMAGE="${ZEPHYR_CI_IMAGE:-ghcr.io/zephyrproject-rtos/ci:v0.29.4}"
REPO="${ZEPHYR_REPO:-zephyrproject-rtos/zephyr}"
# Either a named volume or a host path holding a west workspace; /work/zephyr inside the
# container has to be a Zephyr checkout, because the gate runs that tree's .gitlint and
# scripts/checkpatch.pl. The 4060-dev box has no lvglws volume, so it points at the real
# workspace and mounts it read-only.
VOLUME="${ZEPHYR_WEST_VOLUME:-$HOME/zephyrproject}"
case "$VOLUME" in
/*) WORK_MOUNT="$VOLUME:/work:ro" ;;
*)  WORK_MOUNT="$VOLUME:/work" ;;
esac
# docker on the old Windows box, podman here. Whichever exists; neither is a FAIL, not a skip.
RUNTIME="${ZEPHYR_CONTAINER_RUNTIME:-}"
if [ -z "$RUNTIME" ]; then
	for c in docker podman; do
		command -v "$c" >/dev/null 2>&1 && RUNTIME="$c" && break
	done
fi
if [ -z "$RUNTIME" ]; then
	echo "FAIL no container runtime (docker or podman); the gate cannot run" >&2
	exit 1
fi
if ! "$RUNTIME" image exists "$IMAGE" 2>/dev/null && ! "$RUNTIME" image inspect "$IMAGE" >/dev/null 2>&1; then
	echo "FAIL $IMAGE is not present; pull it rather than skipping the container checks" >&2
	exit 1
fi

WT="${1:?usage: $0 <worktree> [base]}"
BASE="${2:-origin/main}"

WT="$(cd "$WT" && pwd)"
BASE=$(git -C "$WT" rev-parse --verify "${BASE}^{commit}")

# Deliberately NOT mktemp: under Git Bash on Windows /tmp is a path only the shell
# understands, so docker mounts something else and the container sees an empty
# directory. This script hit that on its own first run. Stage next to the worktree
# instead, and hand docker a native path when cygpath can produce one.
GATE="$WT/../.pr-gate.$$"
mkdir -p "$GATE"
trap 'rm -rf "$GATE"' EXIT

if command -v cygpath >/dev/null 2>&1; then
	GATE_MOUNT="$(cygpath -m "$GATE")"
else
	GATE_MOUNT="$(cd "$GATE" && pwd)"
fi

# EVERY commit in the range, not just HEAD. A push sends the whole series and CI checks
# the whole series. This script checked only HEAD until 2026-08-10, which meant a
# three-commit branch was gated on its last commit -- a six-line devicetree overlay --
# while 1450 lines of new driver went past checkpatch untouched, and it still printed
# "gate passed".
BRANCH=$(git -C "$WT" rev-parse --abbrev-ref HEAD)
HEAD_SHA=$(git -C "$WT" rev-parse HEAD)
COMMITS=$(git -C "$WT" rev-list --reverse "$BASE..$HEAD_SHA")
if [ -z "$COMMITS" ]; then
	echo "FAIL no commits in $BASE..HEAD"
	exit 1
fi
echo "== gate: $(echo "$COMMITS" | wc -l) commit(s), $BASE..$HEAD_SHA"

# Cheap local checks first, so an obvious miss does not wait on a container.
i=0
for c in $COMMITS; do
	i=$((i + 1))
	SHORT=$(git -C "$WT" rev-parse --short "$c")
	git -C "$WT" log -1 --format=%B "$c" > "$GATE/msg-$i.txt"

	LONGEST=$(awk '{ print length }' "$GATE/msg-$i.txt" | sort -rn | head -1)
	if [ "$LONGEST" -gt 75 ]; then
		echo "FAIL $SHORT: message has a $LONGEST-character line; Zephyr's limit is 75"
		awk 'length > 75 { print "  " length ": " $0 }' "$GATE/msg-$i.txt"
		exit 1
	fi

	if awk 'tolower($0) ~ /co-authored-by: .*(claude|copilot|bot)|generated with/ {
		found=1
	} END { exit !found }' "$GATE/msg-$i.txt"; then
		echo "FAIL $SHORT: message carries a bot authorship or generated-with trailer"
		exit 1
	fi

	if ! git -C "$WT" log -1 --format='%(trailers:key=Signed-off-by)' "$c" |
		awk 'NF { found=1 } END { exit !found }'; then
		echo "FAIL $SHORT: commit is missing its Signed-off-by trailer"
		exit 1
	fi

	echo "ok   $SHORT  longest line $LONGEST, signed off, no bot trailer"
done

# A pull request is opened from a ref on the FORK, and that ref need not carry the
# local branch's name: #113312 is `es8311-rebase` here and `drivers/es8311-upstream`
# there. Asking `gh pr list --head <local name>` returned nothing on 2026-09-20 and
# the gate printed "nothing to lose" over a live pull request, which is the whole
# failure this gate exists to prevent. So resolve the way the remote sees it: a fork
# ref naming this branch is one pointing at HEAD, or at a commit this branch has been
# (a rebase leaves the old head in the reflog and on the fork until the next push).
if ! command -v gh >/dev/null 2>&1; then
	echo "FAIL gh is not on PATH, so the vote check cannot run"
	echo "     refusing to pass a gate whose approval check did not execute"
	exit 1
fi

# Bounded, and ancestors of the base are excluded: an old main SHA sits in most
# reflogs and would match every release branch on the fork.
WANTED="$HEAD_SHA"
if ! history=$(git -C "$WT" reflog show -n 50 --format=%H "$BRANCH" | sort -u); then
	echo "FAIL could not read local branch history; approval lookup did not complete"
	exit 1
fi
for sha in $history; do
	if git -C "$WT" merge-base --is-ancestor "$sha" "$BASE"; then
		continue
	else
		ancestry_status=$?
		if [ "$ancestry_status" -ne 1 ]; then
			echo "FAIL could not compare local branch history with $BASE"
			exit 1
		fi
	fi
	WANTED="$WANTED $sha"
done

# A branch rebuilt with cherry-pick (a trailer edit, a squash, an amend on a fresh
# branch) has no reflog that reaches the fork ref, and on 2026-09-22 that let the
# gate print "on no push remote yet" over #113312 for the second time. So also
# match by what the series CHANGES rather than what it is called: git patch-id is
# the same for the same diff under any SHA, base or message, and a series that
# touches exactly the same files is the same PR being reworked. Only refs whose
# objects are already local are considered; anything we pushed from here is.
MB=$(git -C "$WT" merge-base "$BASE" "$HEAD_SHA")
OUR_PIDS=$(git -C "$WT" log -p --format=%H "$MB..$HEAD_SHA" | git -C "$WT" patch-id --stable | cut -d' ' -f1 | sort -u)
OUR_FILES=$(git -C "$WT" diff --name-only "$MB" "$HEAD_SHA" | sort -u)

REMOTE_NAMES=""
if ! remotes=$(git -C "$WT" remote); then
	echo "FAIL could not list remotes; approval lookup did not complete"
	exit 1
fi
for r in $remotes; do
	# Skip the canonical upstream: nobody's pull request branch lives there, and its
	# ref list is tens of thousands of lines.
	if ! remote_url=$(git -C "$WT" remote get-url "$r"); then
		echo "FAIL could not read remote URL for $r; approval lookup did not complete"
		exit 1
	fi
	case "$remote_url" in
	*"$REPO"*) continue ;;
	esac
	if ! refs=$(git -C "$WT" ls-remote --heads "$r"); then
		echo "FAIL could not read fork refs from $r; approval lookup did not complete"
		exit 1
	fi
	while read -r sha ref; do
		[ -n "$sha" ] || continue
		if [[ ! "$sha" =~ ^[[:xdigit:]]{40}$ || "$ref" != refs/heads/* ]]; then
			echo "FAIL invalid fork ref response from $r; approval lookup did not complete"
			exit 1
		fi
		match=no
		case " $WANTED " in
		*" $sha "*) match=yes ;;
		esac
		if [ "$match" = no ]; then
			if ! git -C "$WT" cat-file -e "$sha" 2>/dev/null; then
				echo "FAIL $r/$ref is not available locally; cannot classify its PR"
				echo "     fetch the fork refs before checking approvals"
				exit 1
			fi
			if ! mb2=$(git -C "$WT" merge-base "$BASE" "$sha"); then
				echo "FAIL cannot compare $r/$ref with $BASE; approval lookup did not complete"
				exit 1
			fi
			if [ -n "$mb2" ] && [ "$mb2" != "$sha" ]; then
				their_pids=$(git -C "$WT" log -p --format=%H "$mb2..$sha" | git -C "$WT" patch-id --stable | cut -d' ' -f1 | sort -u)
				if [ -n "$(comm -12 <(printf '%s\n' "$OUR_PIDS") <(printf '%s\n' "$their_pids"))" ]; then
					match=yes
				else
					if ! their_files=$(git -C "$WT" diff --name-only "$mb2" "$sha" | sort -u); then
						echo "FAIL could not compare fork files for $r/$ref"
						exit 1
					fi
					[ "$their_files" != "$OUR_FILES" ] || match=yes
				fi
			fi
		fi
		[ "$match" = yes ] && REMOTE_NAMES="$REMOTE_NAMES ${ref#refs/heads/}"
	done <<<"$refs"
done

PRS=""
for name in $BRANCH $REMOTE_NAMES; do
	found=$(gh pr list --repo "$REPO" --head "$name" --state open --json number --jq '.[].number') || {
		echo "FAIL could not list pull requests for head $name"
		echo "     refusing to report a clean result from a lookup that did not run"
		exit 1
	}
	PRS="$PRS $found"
done
PRS=$(printf '%s\n' $PRS | sort -un | tr '\n' ' ')

# A push dismisses every approval on the branch, so knowing the vote count is part
# of deciding whether to push at all, not something to check afterwards. On
# 2026-08-11 a self-invented "commit message is too long" threshold nearly cost
# five pull requests their approvals, three of which had been earned that evening.
# Set ZEPHYR_GATE_ALLOW_DISMISS=1 when losing the votes is the actual intent.
if [ -z "$(echo $PRS)" ]; then
	if [ -n "$(echo $REMOTE_NAMES)" ]; then
		echo "FAIL fork ref(s)$REMOTE_NAMES track this branch, but no open PR matched them"
		echo "     that is a lookup that found nothing, not a branch with nothing to lose"
		exit 1
	fi
	echo "ok   $BRANCH is on no push remote yet, so there is no approval to dismiss"
elif bash "$(dirname "$0")/zephyr_live_votes.sh" $PRS; then
	:
else
	vote_status=$?
	if [ "$vote_status" -eq 1 ] && [ "${ZEPHYR_GATE_ALLOW_DISMISS:-0}" = "1" ]; then
		echo "     ZEPHYR_GATE_ALLOW_DISMISS=1 set; continuing past confirmed approvals"
	else
		echo "FAIL approval check refused the push (status $vote_status)"
		exit 1
	fi
fi

git -C "$WT" format-patch "$BASE..$HEAD_SHA" -o "$GATE/patches" > /dev/null

# MSYS_NO_PATHCONV keeps Git Bash from mangling the -v arguments on Windows. Do not
# stage files under /tmp for the mount: in Git Bash that is a Windows path and the
# container silently sees something else.
MSYS_NO_PATHCONV=1 "$RUNTIME" run --rm \
	-v "$WORK_MOUNT" \
	-v "$GATE_MOUNT:/host" \
	"$IMAGE" bash -c '
	set -o pipefail
	cd /work/zephyr
	rc=0
	for m in /host/msg-*.txt; do
		if gitlint --config .gitlint --msg-filename "$m" 2>/dev/null; then
			echo "ok   gitlint $(basename "$m")"
		else
			echo "FAIL gitlint $(basename "$m")"
			gitlint --config .gitlint --msg-filename "$m" || true
			rc=1
		fi
	done
	for p in /host/patches/*.patch; do
		if ./scripts/checkpatch.pl --mailback --no-tree --patch "$p" > /host/cp.out 2>&1; then
			echo "ok   checkpatch $(basename "$p")"
		else
			echo "FAIL checkpatch $(basename "$p")"
			awk '\''/ERROR|WARNING/ { print; if (++count == 20) exit }'\'' /host/cp.out
			rc=1
		fi
	done
	exit $rc
'

# A push is nearly always followed by a comment saying what moved, and that is how
# #113312 reached thirteen comments with nobody else on the thread. This only reports:
# pushing does not post anything, so it cannot be the thing that blocks. The blocking
# check belongs on the command that posts.
echo "== comment footprint"
[ -n "$(echo $PRS)" ] && bash "$(dirname "$0")/zephyr_comment_gate.sh" $PRS || \
	echo "     ^ say it in the PR body instead of a new comment, unless you are answering someone"

if [ "$(git -C "$WT" rev-parse HEAD)" != "$HEAD_SHA" ] ||
	[ "$(git -C "$WT" rev-parse --abbrev-ref HEAD)" != "$BRANCH" ]; then
	echo "FAIL local HEAD or branch changed while checks ran; retry the gate"
	exit 1
fi
echo "== gate checks passed for $HEAD_SHA"
