"""О72 o72telega: the gateway's own answers for corehost.c: core.py DIR"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.update(XDG_CONFIG_HOME=sys.argv[1], APPDATA=sys.argv[1], HOME=sys.argv[1])
sys.path[:0] = [os.path.join(HERE, '../../../tools/gate'), HERE]
import fake     # noqa: E402
import tg       # noqa: E402

t = tg.Telega(fake.Wire())
k = t.machines.pair(t.machines.code(), 'x')
for name, path, q in (('since', '/g/s', {'a': '0'}), ('last', '/g/h', {'c': fake.ALICE})):
    with open(os.path.join(sys.argv[1], name), 'wb') as f:
        f.write(t.answer(path, {'k': k, **q})[0])
