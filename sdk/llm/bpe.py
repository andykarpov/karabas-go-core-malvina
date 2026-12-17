#!/usr/bin/env python3
"""О19: the tokenizer of Malvina Code's model: BPE over characters, merges never cross a chunk.

A chunk (the same in llm.c): an optional space + a run of letters (Latin, Cyrillic U+0400-045F), or an optional
space + one other character; tags (codes 1-8) and the new line are chunks of their own. Ids: 0 unused, 1-8 the tags,
then the characters of the corpus (anything else is '?'), then the merges in their order (a lower id merges first).
    python3 bpe.py train CORPUS VOCAB OUT.json      python3 bpe.py encode OUT.json "text" """
import collections, json, sys

TAGS = [chr(i) for i in range(1, 9)]
CYR0, CYR1 = chr(0x400), chr(0x45F)

def is_letter(c): return ('a' <= c <= 'z') or ('A' <= c <= 'Z') or (CYR0 <= c <= CYR1)

def chunks(s):
    out, i, n = [], 0, len(s)
    while i < n:
        j = i + 1 if s[i] == ' ' and i + 1 < n and s[i + 1] not in TAGS and s[i + 1] not in ' \n' else i
        if is_letter(s[j]):
            k = j + 1
            while k < n and is_letter(s[k]): k += 1
        else:
            k = j + 1
        out.append(s[i:k])
        i = k
    return out

class Tok:
    def __init__(self, d):
        self.vocab = d['vocab']                         # id -> string
        self.id = {s: i for i, s in enumerate(self.vocab) if i}
        self.rank = {(ab[0], ab[1]): n for ab, n in d['merges']}   # pair of ids -> merged id

    def encode(self, s):
        ids = []
        for ch in chunks(s):
            t = [self.id.get(c, self.id['?']) for c in ch]
            while len(t) > 1:
                best = min(range(len(t) - 1), key=lambda k: self.rank.get((t[k], t[k + 1]), 1 << 30))
                m = self.rank.get((t[best], t[best + 1]))
                if m is None: break
                t[best:best + 2] = [m]
            ids += t
        return ids

    def decode(self, ids): return ''.join(self.vocab[i] for i in ids)

def train(corpus, nvocab):
    text = open(corpus, encoding='utf-8').read()
    base = sorted(set(text) - set(TAGS) | {'?'})
    vocab = [''] + TAGS + base
    idx = {s: i for i, s in enumerate(vocab)}
    words = collections.Counter(chunks(text))
    seqs = [[idx[c] for c in w] for w in words]
    freq = list(words.values())
    merges = []
    while len(vocab) < nvocab:
        pairs = collections.Counter()
        for s, f in zip(seqs, freq):
            for k in range(len(s) - 1): pairs[(s[k], s[k + 1])] += f
        if not pairs: break
        (a, b), c = max(pairs.items(), key=lambda kv: (kv[1], -kv[0][0], -kv[0][1]))
        if c < 2: break
        new = len(vocab)
        vocab.append(vocab[a] + vocab[b])
        merges.append([[a, b], new])
        for s in seqs:
            k = 0
            while k < len(s) - 1:
                if s[k] == a and s[k + 1] == b: s[k:k + 2] = [new]
                k += 1
    return {'vocab': vocab, 'merges': merges}

if __name__ == '__main__':
    if sys.argv[1] == 'train':
        json.dump(train(sys.argv[2], int(sys.argv[3])), open(sys.argv[4], 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    else:
        t = Tok(json.load(open(sys.argv[2], encoding='utf-8')))
        ids = t.encode(sys.argv[3])
        print(ids, [t.vocab[i] for i in ids])
