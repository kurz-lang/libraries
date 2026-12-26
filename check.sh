#!/bin/bash
# Checks the list: every package can be installed by its name and used, and its tests pass. Needs kurz on the PATH.
cd "$(dirname "$0")" || exit 1
list=$PWD/list.txt failed=0
problem() { echo "FAILED $*"; failed=1; }
names=$(tr -d '\r' < "$list" | grep -v '^#' | awk 'NF { print $1 }')
[ "$names" = "$(LC_ALL=C sort -u <<< "$names")" ] || problem "the names are not in alphabetical order, or one is there twice"
work=$(mktemp -d)
export KURZ_PACKAGE_LIST=$list
command -v cygpath > /dev/null && KURZ_PACKAGE_LIST=$(cygpath -m "$list")
while read -r name address about; do
    [[ $address == https://* ]] || { problem "$name: the address must start with https://"; continue; }
    [ -n "$about" ] || { problem "$name: say what it does"; continue; }
    grep -qF "| [$name](" README.md || problem "$name: add it to the table in README.md"
    mkdir "$work/$name" && cd "$work/$name" || exit 1
    # only the last line counts: the first package with a C file also downloads Clang, which says so
    printf 'use %s\nprint("works")\n' "$name" > try.kurz
    if kurz install "$name" && [ "$(kurz run try.kurz | tr -d '\r' | tail -n 1)" = works ]; then
        if grep -q '^test "' "packages/$name/$name.kurz"; then
            kurz test "packages/$name/$name.kurz" || problem "$name: its tests"
        else
            echo "note: $name has no tests"
        fi
    else
        problem "$name: it cannot be installed or used"
    fi
    cd - > /dev/null || exit 1
done < <(tr -d '\r' < "$list" | grep -v '^#' | grep .)
[ $failed = 0 ] && echo "Every package works"
exit $failed
