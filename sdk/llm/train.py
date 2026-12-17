#!/usr/bin/env python3
"""О19: trains Malvina Code's little model on the PC (PyTorch CPU; ~/.venvs/malvina-llm).

    train.py CORPUS TOK.json OUT.pt [--dim 96 --layers 4 --heads 4 --hidden 256 --ctx 128 --epochs 8 ...]
    train.py --ask OUT.pt TOK.json "question" [n]     (answers from the float model: a look at the quality)

The model as llama2.c: token embedding shared with the output, per layer RMSNorm -> attention with RoPE (pairs 2i,
2i+1) -> RMSNorm -> SwiGLU; a final RMSNorm. The loss is on the answer only (after the question's first tag)."""
import argparse, json, math, os, random, sys, time
import torch
import torch.nn as nn
import torch.nn.functional as F

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpe

class RMS(nn.Module):
    def __init__(s, d): super().__init__(); s.w = nn.Parameter(torch.ones(d))
    def forward(s, x): return x * torch.rsqrt(x.pow(2).mean(-1, keepdim=True) + 1e-5) * s.w

def rope(x, cos, sin):                  # x: B H T hd; pairs (2i, 2i+1)
    a, b = x[..., 0::2], x[..., 1::2]
    return torch.stack((a * cos - b * sin, a * sin + b * cos), -1).flatten(-2)

class Block(nn.Module):
    def __init__(s, c):
        super().__init__()
        d, s.h = c['dim'], c['heads']
        s.n1, s.n2 = RMS(d), RMS(d)
        s.wq, s.wk, s.wv, s.wo = (nn.Linear(d, d, bias=False) for _ in range(4))
        s.w1, s.w3 = nn.Linear(d, c['hidden'], bias=False), nn.Linear(d, c['hidden'], bias=False)
        s.w2 = nn.Linear(c['hidden'], d, bias=False)
    def forward(s, x, cos, sin):
        B, T, D = x.shape
        y = s.n1(x)
        q, k, v = (w(y).view(B, T, s.h, D // s.h).transpose(1, 2) for w in (s.wq, s.wk, s.wv))
        q, k = rope(q, cos, sin), rope(k, cos, sin)
        a = F.scaled_dot_product_attention(q, k, v, is_causal=True)
        x = x + s.wo(a.transpose(1, 2).reshape(B, T, D))
        y = s.n2(x)
        return x + s.w2(F.silu(s.w1(y)) * s.w3(y))

class Model(nn.Module):
    def __init__(s, c):
        super().__init__()
        s.c = c
        s.emb = nn.Embedding(c['vocab'], c['dim'])
        s.blocks = nn.ModuleList(Block(c) for _ in range(c['layers']))
        s.norm = RMS(c['dim'])
        hd = c['dim'] // c['heads']
        f = 1.0 / (10000.0 ** (torch.arange(0, hd, 2).float() / hd))
        t = torch.outer(torch.arange(c['ctx']).float(), f)
        s.register_buffer('cos', t.cos(), persistent=False)
        s.register_buffer('sin', t.sin(), persistent=False)
        for n, p in s.named_parameters():
            if p.dim() == 2: nn.init.normal_(p, 0, 0.02 / (math.sqrt(2 * c['layers']) if n.endswith(('wo.weight', 'w2.weight')) else 1))
    def forward(s, idx):
        T = idx.shape[1]
        x = s.emb(idx)
        for b in s.blocks: x = b(x, s.cos[:T], s.sin[:T])
        return s.norm(x) @ s.emb.weight.t()

def samples(corpus, tok, ctx):
    text = open(corpus, encoding='utf-8').read()
    out = []
    for s in text.split('\x08\n'):
        if not s: continue
        ids = tok.encode(s + '\x08')
        if len(ids) > ctx: continue
        a = next(i for i in range(1, len(ids)) if 2 <= ids[i] <= 8)      # the answer's first tag
        out.append((ids, a))
    return out

def batches(data, bs, rnd, tail=False):
    rnd.shuffle(data)
    for i in range(0, len(data) - (0 if tail else bs - 1), bs):
        part = data[i:i + bs]
        T = max(len(x) for x, _ in part)
        x = torch.zeros(bs, T, dtype=torch.long)
        y = torch.full((bs, T), -1, dtype=torch.long)
        for j, (ids, a) in enumerate(part):
            x[j, :len(ids)] = torch.tensor(ids)
            y[j, a - 1:len(ids) - 1] = torch.tensor(ids[a:])
        yield x, y

def evaluate(m, data):
    m.eval(); tot = n = 0
    with torch.no_grad():
        for x, y in batches(list(data), 64, random.Random(0), True):
            l = m(x)
            tot += F.cross_entropy(l.view(-1, l.shape[-1]), y.view(-1), ignore_index=-1, reduction='sum').item()
            n += (y >= 0).sum().item()
    m.train()
    return tot / max(n, 1)

def ask(pt, tokf, q, n=3, temp=0.7, topk=20):
    ck = torch.load(pt)
    m = Model(ck['cfg']); m.load_state_dict(ck['model']); m.eval()
    tok = bpe.Tok(json.load(open(tokf, encoding='utf-8')))
    g = torch.Generator().manual_seed(1)
    for _ in range(n):
        ids = tok.encode('\x01' + q)
        start = len(ids)
        with torch.no_grad():
            while len(ids) < m.c['ctx']:
                l = m(torch.tensor([ids]))[0, -1] / temp
                v, i = l.topk(topk)
                ids.append(i[torch.multinomial(F.softmax(v, -1), 1, generator=g)].item())
                if ids[-1] == 8: break
        out = tok.decode(ids[start:])
        print(repr(q), '->', out.replace('\x02', ' | ').replace('\x03', ' [tool] ').replace('\x04', ' [res] ')
              .replace('\x05', ' [-] ').replace('\x06', ' [+] ').replace('\x08', ''))

def evalfile(pt, tokf, corpus, n):
    """teacher-forced loss / top-1 of the float model on the first n samples (as llmhost eval)"""
    ck = torch.load(pt)
    m = Model(ck['cfg']); m.load_state_dict(ck['model']); m.eval()
    tok = bpe.Tok(json.load(open(tokf, encoding='utf-8')))
    data = samples(corpus, tok, m.c['ctx'])[:n]
    nll = hit = cnt = 0
    with torch.no_grad():
        for ids, a in data:
            l = F.log_softmax(m(torch.tensor([ids]))[0], -1)
            for i in range(a - 1, len(ids) - 1):
                nll -= l[i, ids[i + 1]].item(); hit += l[i].argmax().item() == ids[i + 1]; cnt += 1
    print('samples %d tokens %d loss %.4f top1 %.4f' % (len(data), cnt, nll / cnt, hit / cnt))

def main():
    if sys.argv[1] == '--eval':
        return evalfile(sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]))
    if sys.argv[1] == '--ask':
        return ask(sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]) if len(sys.argv) > 5 else 3)
    p = argparse.ArgumentParser()
    p.add_argument('corpus'); p.add_argument('tok'); p.add_argument('out')
    for k, v in (('dim', 96), ('layers', 4), ('heads', 4), ('hidden', 256), ('ctx', 128), ('epochs', 8), ('bs', 32),
                 ('threads', 3), ('seed', 19)):
        p.add_argument('--' + k, type=int, default=v)
    p.add_argument('--lr', type=float, default=3e-3)
    a = p.parse_args()
    torch.set_num_threads(a.threads); torch.manual_seed(a.seed)
    tok = bpe.Tok(json.load(open(a.tok, encoding='utf-8')))
    cfg = dict(dim=a.dim, layers=a.layers, heads=a.heads, hidden=a.hidden, ctx=a.ctx, vocab=len(tok.vocab))
    data = samples(a.corpus, tok, a.ctx)
    rnd = random.Random(a.seed); rnd.shuffle(data)
    nval = len(data) // 50
    val, data = data[:nval], data[nval:]
    m = Model(cfg)
    npar = sum(p.numel() for p in m.parameters())
    print('params %d, samples %d, tokens/sample %.1f' % (npar, len(data), sum(len(x) for x, _ in data) / len(data)), flush=True)
    opt = torch.optim.AdamW(m.parameters(), lr=a.lr, weight_decay=0.05, betas=(0.9, 0.95))
    steps = a.epochs * (len(data) // a.bs); step = 0; t0 = time.time()
    for ep in range(a.epochs):
        for x, y in batches(data, a.bs, rnd):
            lr = a.lr * min(1, step / 200) * (0.1 + 0.9 * 0.5 * (1 + math.cos(math.pi * step / steps)))
            for g in opt.param_groups: g['lr'] = lr
            l = m(x)
            loss = F.cross_entropy(l.view(-1, l.shape[-1]), y.view(-1), ignore_index=-1)
            opt.zero_grad(); loss.backward()
            torch.nn.utils.clip_grad_norm_(m.parameters(), 1.0)
            opt.step(); step += 1
            if step % 500 == 0:
                print('step %d/%d loss %.3f %.0f s' % (step, steps, loss.item(), time.time() - t0), flush=True)
        print('epoch %d val %.3f' % (ep + 1, evaluate(m, val)), flush=True)
        torch.save({'cfg': cfg, 'model': m.state_dict()}, a.out)

if __name__ == '__main__':
    main()
