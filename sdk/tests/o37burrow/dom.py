#!/usr/bin/env python3
"""О59.2: Chrome for tools/gate/gate.py in the test: /app after its scripts, always the same (the last argument: the address)"""
import sys
from urllib.parse import urljoin

u = sys.argv[-1]
P = 'Шлюз открыл страницу у себя, подождал её скрипты и оставил главное: заголовки, абзацы, списки, ссылки и картинки. '
print('<html><head><title>Лента новостей</title><style>p{}</style></head><body>'
      '<nav><ul><li><a href="/koi">Блок питания</a><li><a href="/new/">Архив схем</a></ul></nav>'
      '<div class="cookie-banner">Мы используем cookie <button>Согласен</button></div>'
      '<button>Меню</button><label><input type=checkbox> Тёмная тема</label>'
      '<form action="/login"><input name=u><input type=password name=p><button>Войти</button></form>'
      '<main><h1>Лента новостей</h1><p>Начните с <a href="rules">правил</a>, <a href="/gone">пропавшей страницы</a> или <a href="%s">архива</a>.'
      '<img src="/board.png" width=640 height=480 alt="Плата"><form action="/find"><input name=q value="лента"><button>Найти</button></form><h2>Что нового</h2><ul>%s</ul>%s</main>'
      '<footer>© клуб</footer><script>1</script></body></html>'
      % (urljoin(u, '/demo.zip'), ''.join('<li>Новость %d' % i for i in range(1, 4)), ''.join('<p>%d. %s' % (i, P) for i in range(1, 221))))
