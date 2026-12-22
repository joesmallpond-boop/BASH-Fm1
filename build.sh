#!/bin/sh
# builds app/build/bashseq.fwsc for the FM-1. Needs a recursive clone of https://github.com/charlesvestal/fm1-base in
# $FM1_BASE, and JieLi's toolchain (fm1-base's README: "To build for the FM-1").
set -e; cd "$(dirname "$0")"; : "${FM1_BASE:?set FM1_BASE to your fm1-base clone}"
python3 "$FM1_BASE/tools/build.py" "$PWD/app" "$@"
