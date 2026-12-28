#!/bin/zsh
set -eu
cd "${0:A:h}"
exec ./walk.sh demo
