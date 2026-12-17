#!/usr/bin/env python3
"""О19: the model file of Malvina Code (read by sdk/apps/mcode/llm.c), from train.py's checkpoint.

    export.py OUT.pt TOK.json CORPUS OUT.mvl      (venv python: needs torch)

Big-endian. 'MVL1', dim, layers, heads, hidden, ctx, vocab, nbase, nmerge (int16 each); per layer ek, ev (int8: the
exponents of the K / V cache, from the largest K / V of the float model on 400 corpus samples, room x1.5 and the RoPE
x1.41 under 32767); the pieces (len8 + UTF-8), pad to even; the merges sorted by (a, b): a16 b16 new16; tables int16:
RoPE cos / sin Q14 (ctx x hd/2), exp(-k/16) Q15 (256), SiLU((i-1024)/64) Q10 (2048); the matrices: rows x n int8,
then rows int8 shifts (w = w8 * 2^shift), pad to even; RMSNorm gains Q10. Order: emb (vocab x dim), per layer g1, wq
(1/sqrt(hd) folded in), wk, wv, wo, g2, w1, w3, w2; then the final gain."""
import json, math, os, struct, sys
import torch
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpe, train

def quant(w):
    """rows of int8 with a power-of-two scale per row"""
    w = w.detach().double()
    mx = w.abs().max(1).values.clamp(min=1e-12)
    sh = torch.ceil(torch.log2(mx / 127.0)).clamp(-60, 60)
    q = torch.round(w / (2.0 ** sh)[:, None]).clamp(-127, 127).to(torch.int8)
    return q, sh.to(torch.int8)

def mat(out, w):
    q, sh = quant(w)
    out += q.numpy().tobytes() + sh.numpy().tobytes()
    if q.shape[0] & 1: out += b'\0'

def i16(out, vals):
    for v in vals:
        v = int(round(v))
        out += struct.pack('>h', max(-32768, min(32767, v)))

def main():
    pt, tokf, corpus, dst = sys.argv[1:5]
    ck = torch.load(pt)
    c = ck['cfg']
    m = train.Model(c); m.load_state_dict(ck['model']); m.eval()
    d = json.load(open(tokf, encoding='utf-8'))
    tok = bpe.Tok(d)
    hd = c['dim'] // c['heads']
    # the K / V ranges of the float model
    kmax = [0.0] * c['layers']; vmax = [0.0] * c['layers']
    hooks = []
    for l, b in enumerate(m.blocks):
        def hk(mod, i, o, l=l): kmax[l] = max(kmax[l], o.abs().max().item())
        def hv(mod, i, o, l=l): vmax[l] = max(vmax[l], o.abs().max().item())
        hooks += [b.wk.register_forward_hook(hk), b.wv.register_forward_hook(hv)]
    data = train.samples(corpus, tok, c['ctx'])[:400]
    with torch.no_grad():
        for ids, _ in data: m(torch.tensor([ids]))
    for h in hooks: h.remove()
    ek = [math.ceil(math.log2(k * 1.5 * 1.42 / 32767)) for k in kmax]
    ev = [math.ceil(math.log2(v * 1.5 / 32767)) for v in vmax]
    print('K max', ['%.2f' % k for k in kmax], 'ek', ek, '| V max', ['%.2f' % v for v in vmax], 'ev', ev)
    out = bytearray(b'MVL1')
    nbase = min(n for _, n in d['merges']) - 9            # the characters: ids 9 .. 9 + nbase - 1
    merges = sorted((a, b, n) for (a, b), n in d['merges'])
    out += struct.pack('>8h', c['dim'], c['layers'], c['heads'], c['hidden'], c['ctx'], c['vocab'], nbase, len(merges))
    for l in range(c['layers']): out += struct.pack('>bb', ek[l], ev[l])
    for s in d['vocab']:
        b = s.encode('utf-8'); out += bytes([len(b)]) + b
    if len(out) & 1: out += b'\0'
    for a, b, n in merges: out += struct.pack('>3H', a, b, n)
    f = [1.0 / (10000.0 ** (i / hd)) for i in range(0, hd, 2)]
    i16(out, [math.cos(p * x) * 16384 for p in range(c['ctx']) for x in f])
    i16(out, [math.sin(p * x) * 16384 for p in range(c['ctx']) for x in f])
    i16(out, [32767 * math.exp(-k / 16) for k in range(256)])
    i16(out, [((i - 1024) / 64) / (1 + math.exp(-(i - 1024) / 64)) * 1024 for i in range(2048)])
    mat(out, m.emb.weight)
    for b in m.blocks:
        i16(out, (b.n1.w * 1024).tolist())
        mat(out, b.wq.weight / math.sqrt(hd))
        for w in (b.wk, b.wv, b.wo): mat(out, w.weight)
        i16(out, (b.n2.w * 1024).tolist())
        for w in (b.w1, b.w3, b.w2): mat(out, w.weight)
    i16(out, (m.norm.w * 1024).tolist())
    open(dst, 'wb').write(out)
    print('%s: %d bytes' % (dst, len(out)))

if __name__ == '__main__':
    main()
