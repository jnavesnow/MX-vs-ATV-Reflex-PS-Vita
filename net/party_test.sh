#!/bin/sh
cd "$(dirname "$0")/.."; mkdir -p build/net; clang -O1 -g -fsanitize=address,undefined -Wall net/party.c net/party_test.c -o build/net/party_test -lm && build/net/party_test
