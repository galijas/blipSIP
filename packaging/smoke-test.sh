#!/usr/bin/env bash
# Starts a program and checks that it is still running after 8 seconds.
code=0
timeout 8 "$@" --null-audio --config-dir "$(mktemp -d)" || code=$?
if [ $code != 124 ]; then
  echo "$1 exited with code $code"
  exit 1
fi
echo "$1 started fine"
