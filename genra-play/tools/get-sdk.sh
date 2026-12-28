#!/bin/sh
# moth-sdk (MIT) at the commit this was built with, into ./sdk
set -e; cd "$(dirname "$0")/.."
[ -d sdk ] || git clone https://github.com/cliffordmanasseh/moth-sdk sdk
git -C sdk checkout -q 6da9e2e
