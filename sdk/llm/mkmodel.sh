#!/bin/bash
# О19: Malvina Code's own model from scratch -> sdk/llm/code.mvl (+ tok.json). Heavy: ~45 min on 3 threads of the PC;
# one at a time, under nice. Needs PyTorch (CPU) in a venv: python3 -m venv ~/.venvs/malvina-llm &&
# ~/.venvs/malvina-llm/bin/pip install --index-url https://download.pytorch.org/whl/cpu torch numpy
#   mkmodel.sh [build dir]       (then: make -C sdk o19llm with tiny.mvl / ref.txt made again, o18shots, a look)
set -e
LLM=$(cd "$(dirname "$0")" && pwd)
B=${1:-$LLM/../../build/o19llm}
PY=${PY:-$HOME/.venvs/malvina-llm/bin/python}
mkdir -p "$B"
python3 "$LLM/mkcorpus.py" "$B/corpus.txt" 60000
python3 "$LLM/bpe.py" train "$B/corpus.txt" 768 "$B/tok.json"
nice -n 19 "$PY" "$LLM/train.py" "$B/corpus.txt" "$B/tok.json" "$B/model.pt" --dim 96 --layers 4 --heads 4 --hidden 256 --ctx 128 --epochs 8
"$PY" "$LLM/export.py" "$B/model.pt" "$B/tok.json" "$B/corpus.txt" "$B/code.mvl"
cp "$B/code.mvl" "$LLM/code.mvl"
cp "$B/tok.json" "$LLM/tok.json"
