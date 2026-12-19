#!/bin/bash
# О21: mg1/*.txt here = karabas-go-api internal/games/testdata/mg1 (the protocol's transcripts), when that repo is beside
# karabas-go/; else nothing to compare.
HERE=$(cd "$(dirname "$0")" && pwd)
API=$(cd "$HERE/../../../.." && pwd)/../karabas-go-api/internal/games/testdata/mg1
if [ ! -d "$API" ]; then echo "mg1 transcripts: no karabas-go-api with games beside (not compared)"; exit 0; fi
if ! diff -r -q "$HERE/mg1" "$API" > /dev/null; then
	diff -r "$HERE/mg1" "$API" | head -20; echo "mg1 transcripts: differ from karabas-go-api (copy them)"; exit 1
fi
echo "mg1 transcripts: the same as karabas-go-api"
