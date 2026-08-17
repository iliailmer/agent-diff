#!/bin/sh
set -eu

adiff=$1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

"$adiff" init >/dev/null
mkdir scratch
printf 'one\n' > scratch/note.txt
"$adiff" track scratch >/dev/null
"$adiff" snapshot -m first >/dev/null
test "$("$adiff" status)" = clean

printf 'two\n' >> scratch/note.txt
"$adiff" status | grep -q '^M  scratch/note.txt$'
"$adiff" diff | grep -q '^+two$'
"$adiff" snapshot -m second >/dev/null
"$adiff" log | grep -q 'second'

rm scratch/note.txt
"$adiff" status | grep -q '^D  scratch/note.txt$'
"$adiff" snapshot -m deleted >/dev/null
test "$("$adiff" status)" = clean
