#!/bin/sh
# build.sh - build both reports, and optionally the combined PDF.
#
#   ./build.sh            -> loop_order.pdf and tiling.pdf
#   ./build.sh combined   -> also combined.pdf (both reports in one file, for the 554 submission)
#
# Needs tectonic (brew install tectonic) and the project's .venv (see README).
set -e
cd "$(dirname "$0")"

(cd .. && .venv/bin/python reports/make_figures.py)
tectonic loop_order.tex
tectonic tiling.tex

if [ "$1" = "combined" ]; then
    ../.venv/bin/python combine.py
fi
