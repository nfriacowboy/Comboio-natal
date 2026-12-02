#!/usr/bin/env bash
# Guard the image build contexts: a secret or VCS file must never reach an image.
#
# For every context (web, web/server):
#   1. its .dockerignore must list the required patterns;
#   2. every real file in the context named relay.env, *.env, .env or secrets.h
#      must be covered by one of them (*.env.example holds no secret and may stay).
#
# Docker's matcher applies, in short: a pattern is relative to the context root;
# a leading "**/" makes it match at any depth; a pattern containing a slash is
# tested against the path and its parent directories; a pattern without a slash
# matches that name at the context root only. Exit 1 with a clear message on the
# first context at fault; exit 0 when both contexts are clean.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

required_common=('**/relay.env' '**/*.env' '**/.env*' '**/secrets.h' '**/.git' '**/node_modules' '**/*.log')
contexts=(web web/server)
fail=0

# covers <path relative to the context> <dockerignore pattern>
covers() {
    local rel="$1" pat="$2" dir="$1"
    case "$pat" in
    '**/'*)
        local tail="${pat#\*\*/}"
        [ "$rel" = "$tail" ] || [[ "$rel" == *"/$tail" ]]
        return
        ;;
    */*)
        [[ "$rel" == "$pat" ]] && return 0
        while [ "$dir" != "${dir%/*}" ]; do
            dir="${dir%/*}"
            [[ "$dir" == "$pat" ]] && return 0
        done
        return 1
        ;;
    *)
        [ "$rel" = "$pat" ]
        ;;
    esac
}

for ctx in "${contexts[@]}"; do
    ignore="$ctx/.dockerignore"
    if [ ! -f "$ignore" ]; then
        echo "check-build-context: $ignore is missing: the $ctx context has no filter" >&2
        fail=1
        continue
    fi
    required=("${required_common[@]}")
    # Test code stays out of the images: the relay keeps its root test/ folder,
    # the web context reaches it as server/test/.
    case "$ctx" in
    web) required+=(server/test) ;;
    web/server) required+=(test) ;;
    esac
    for pat in "${required[@]}"; do
        if ! grep -Fxq -- "$pat" "$ignore"; then
            echo "check-build-context: $ignore does not exclude '$pat'" >&2
            fail=1
        fi
    done

    while IFS= read -r -d '' file; do
        rel="${file#"$ctx"/}"
        case "$rel" in *.env.example) continue ;; esac
        ok=0
        for pat in "${required[@]}"; do
            if covers "$rel" "$pat"; then
                ok=1
                break
            fi
        done
        if [ "$ok" = 0 ]; then
            echo "check-build-context: $file would land in the $ctx build context (not excluded by $ignore)" >&2
            fail=1
        fi
    done < <(find "$ctx" -name node_modules -prune -o -type f \
        \( -name relay.env -o -name '*.env' -o -name .env -o -name secrets.h \) -print0)
done

if [ "$fail" != 0 ]; then
    exit 1
fi
echo "check-build-context: web and web/server build contexts are clean"
