#!/usr/bin/env python3
"""О19: the training corpus of Malvina Code's own little language model, made up from canned answers.

Deterministic (seed): python3 mkcorpus.py OUT [N]. A sample is one line:
    \x01question\x02answer[\x03tool\x04result...]\x08
the tags (\x01 Q, \x02 SAY, \x03 TOOL, \x04 RES, \x05 DEL, \x06 ADD, \x07 NOTE, \x08 END) are the MC1 kinds of О18.2,
so the reply is drawn as a server's. Sources: the offline answers of apps/mcode (mtext.c English + ru.cat), the
server's set (srv-answers.json = karabas-go-api assets/mcode/answers.json, lines about the server left out) and the
tables below: questions per topic, and answers that repeat the subject of the question (the model learns to copy it,
which reads as "it understood me"). Only the characters of the font (chars.txt)."""
import json, os, random, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
Q, SAY, TOOL, RES, DEL, ADD, NOTE, END = '\x01\x02\x03\x04\x05\x06\x07\x08'
KIND = {'say': SAY, 'tool': TOOL, 'res': RES, 'del': DEL, 'add': ADD, 'note': NOTE}

# ------------------------------------------------------------------ the offline answers of apps/mcode
def mtext():
    """{id: (en, ru)} of mtext.c's TS(id, "en") and ru.cat's "id ru" lines."""
    src = open(os.path.join(HERE, '../apps/mcode/mtext.c'), encoding='utf-8').read()
    en = {int(m.group(1)): bytes(m.group(2), 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')
          for m in re.finditer(r'TS\((\d+), "((?:[^"\\]|\\.)*)"\)', src)}
    ru = {}
    for line in open(os.path.join(HERE, '../apps/mcode/ru.cat'), encoding='utf-8'):
        m = re.match(r'(\d+) (.*)', line.rstrip('\n'))
        if m: ru[int(m.group(1))] = m.group(2).replace('\\n', ' ').replace('\\"', '"')
    return {k: (en[k], ru[k]) for k in en if k in ru}

# ------------------------------------------------------------------ questions per topic (index = server rule)
TOPIC_Q = [
 (['hello', 'hi', 'hey there', 'good morning', 'good evening', 'hi! how are things?', 'greetings', 'hello, Malvina'],
  ['привет', 'здравствуй', 'добрый день', 'доброе утро', 'добрый вечер', 'привет! ты тут?', 'салют', 'здорово, Мальвина']),
 (['what is the weather?', 'is it raining?', 'is it cold outside?', 'weather today', 'will it snow?', 'how hot is it?'],
  ['какая погода?', 'идёт дождь?', 'на улице холодно?', 'погода сегодня', 'будет снег?', 'жарко сегодня?']),
 (['what time is it?', 'the time, please', 'tell me the time', 'what is the time now?'],
  ['который час?', 'сколько времени?', 'скажи время', 'сколько сейчас времени?']),
 (['what date is it?', 'what day is today?', 'today s date?', 'what is the date?'],
  ['какое сегодня число?', 'какой сегодня день?', 'какая дата?', 'сегодня какое число?']),
 (['who are you?', 'what are you?', 'what is your name?', 'introduce yourself', 'are you an AI?'],
  ['кто ты?', 'ты кто?', 'что ты такое?', 'представься', 'как тебя зовут?', 'ты ИИ?']),
 (['how are you?', 'how is it going?', 'what s new?', 'how do you feel?', 'are you ok?'],
  ['как дела?', 'как ты?', 'как поживаешь?', 'что нового?', 'как настроение?']),
 (['thanks', 'thank you!', 'thx', 'thank you very much', 'great, thanks'],
  ['спасибо', 'спасибо!', 'спс', 'благодарю', 'огромное спасибо', 'мерси']),
 (['bye', 'goodbye', 'good night', 'see you', 'i am off'],
  ['пока', 'до свидания', 'спокойной ночи', 'до встречи', 'я пошёл']),
 (['do you know the ZX Spectrum?', 'spectrum', 'tell me about Sinclair', 'what about the zx?', 'is Spectrum better?'],
  ['ты знаешь Спектрум?', 'спектрум', 'расскажи про Синклера', 'что скажешь про zx?', 'Спектрум лучше?']),
 (['where is the golden key?', 'who is Pinocchio?', 'tell me about Pinocchio', 'what is the Field of Wonders?'],
  ['где золотой ключик?', 'кто такой Буратино?', 'расскажи про Буратино', 'что такое Поле Чудес?']),
 (['who is Malvina?', 'what is Malvina?', 'tell me about Malvina', 'malvina OS'],
  ['кто такая Мальвина?', 'что такое Мальвина?', 'расскажи про Мальвину', 'мальвина ос']),
 (['who is Karabas?', 'what is Karabas?', 'tell me about Karabas', 'karabas board'],
  ['кто такой Карабас?', 'что такое Карабас?', 'расскажи про Карабаса', 'плата карабас']),
 (['tell me a joke', 'joke', 'make me laugh', 'say something funny', 'another joke'],
  ['расскажи анекдот', 'пошути', 'рассмеши меня', 'шутку!', 'ещё анекдот']),
 (['what is the meaning of life?', 'meaning of life', 'why everything?', 'what is the point?'],
  ['в чём смысл жизни?', 'смысл жизни', 'зачем всё?', 'какой во всём смысл?']),
 (['help', 'help me', 'it is not working', 'everything is broken', 'i need help'],
  ['помоги', 'помощь', 'не работает', 'всё сломалось', 'нужна помощь']),
 (['write code', 'write a program', 'can you code?', 'make me a program', 'write a script'],
  ['напиши код', 'напиши программу', 'ты умеешь программировать?', 'сделай программу', 'напиши скрипт']),
 (['i love you', 'i like you', 'you are cute', 'love'],
  ['я тебя люблю', 'ты мне нравишься', 'ты милый', 'любовь']),
 (['you are stupid', 'dumb machine', 'you idiot', 'that was dumb'],
  ['ты дурак', 'тупая машина', 'ты глупый', 'это было глупо']),
 (['are you chatgpt?', 'are you better than Claude?', 'gpt', 'what about neural networks?'],
  ['ты chatgpt?', 'ты лучше Claude?', 'gpt', 'что скажешь про нейросети?']),
 (['are you online?', 'do you have internet?', 'where is the server?', 'network'],
  ['ты в сети?', 'у тебя есть интернет?', 'где сервер?', 'сеть']),
 (['i am hungry', 'what should i eat?', 'food', 'let us eat'],
  ['хочу есть', 'что поесть?', 'еда', 'пойдём кушать']),
 (['i am bored', 'let us play a game', 'games', 'play with me'],
  ['мне скучно', 'давай поиграем', 'игры', 'поиграй со мной']),
 (['how much does it cost?', 'price?', 'money', 'how do i get rich?'],
  ['сколько стоит?', 'цена?', 'деньги', 'как разбогатеть?']),
]
SHOW_Q = [  # the server's shows with key words, same order; the others answer anything
 (['fix the bug', 'there is a bug', 'fix this error', 'it crashes', 'fix it please'],
  ['почини баг', 'тут баг', 'исправь ошибку', 'оно падает', 'исправь, пожалуйста']),
 (['build it', 'compile the project', 'make build', 'compile'],
  ['собери', 'скомпилируй проект', 'сборка', 'собери проект']),
 (['run the tests', 'test it', 'are the tests green?', 'tests'], ['запусти тесты', 'протестируй', 'тесты зелёные?', 'тесты']),
 (['write a poem', 'a poem please', 'write a verse', 'rhyme something'],
  ['напиши стих', 'стихи, пожалуйста', 'напиши стихотворение', 'сочини что-нибудь в рифму']),
]

# ------------------------------------------------------------------ answers that repeat the subject
SUBJ_EN = ['Linux', 'Python', 'the Z80', 'the 68000', 'SDRAM', 'the blitter', 'a floppy disk', 'BASIC', 'Lua', 'the kernel',
 'my printer', 'the keyboard', 'the mouse', 'Windows', 'the internet', 'a pointer', 'recursion', 'the stack', 'malloc',
 'the cache', 'a compiler', 'assembler', 'the FPGA', 'Verilog', 'the soldering iron', 'the screen', 'a pixel', 'the sprite',
 'tea', 'coffee', 'a cat', 'my code', 'the bug', 'the deadline', 'my boss', 'the weekend', 'a robot', 'the moon',
 'git', 'a merge conflict', 'the tape recorder', 'the joystick', 'the modem', 'Tetris', 'chess', 'the cloud', 'Rust',
 'C++', 'JavaScript', 'a password', 'the battery', 'the hard disk', 'Wi-Fi', 'the RAM', 'an interrupt', 'DMA', 'a byte',
 'the sound card', 'the clock', 'a font', 'the window manager', 'the terminal', 'the file manager', 'a spreadsheet']
SUBJ_RU = ['Linux', 'Python', 'Z80', '68000', 'SDRAM', 'блиттер', 'дискета', 'BASIC', 'Lua', 'ядро', 'принтер',
 'клавиатура', 'мышка', 'Windows', 'интернет', 'указатель', 'рекурсия', 'стек', 'malloc', 'кэш', 'компилятор', 'ассемблер',
 'ПЛИС', 'Verilog', 'паяльник', 'экран', 'пиксель', 'спрайт', 'чай', 'кофе', 'кот', 'мой код', 'баг', 'дедлайн',
 'начальник', 'выходные', 'робот', 'луна', 'git', 'конфликт слияния', 'магнитофон', 'джойстик', 'модем', 'тетрис',
 'шахматы', 'облако', 'Rust', 'C++', 'JavaScript', 'пароль', 'батарейка', 'жёсткий диск', 'Wi-Fi', 'память',
 'прерывание', 'DMA', 'байт', 'звуковая карта', 'часы', 'шрифт', 'оконный менеджер', 'терминал', 'файловый менеджер']
Q_EN = ['what is {x}?', 'tell me about {x}', 'explain {x}', '{x}?', 'is {x} good?', 'why does {x} not work?',
 'how do i fix {x}?', 'can you help with {x}?', 'what do you think of {x}?', 'do you like {x}?', 'i hate {x}',
 'how does {x} work?', 'something is wrong with {x}', '{x} or not {x}?', 'should i buy {x}?']
Q_RU = ['что такое {x}?', 'расскажи: {x}', 'объясни, что такое {x}', '{x}?', '{x} — это хорошо?', 'почему не работает {x}?',
 'как починить: {x}?', 'помоги, у меня {x}', 'что думаешь: {x}?', 'тебе нравится {x}?', 'ненавижу это: {x}',
 'как работает {x}?', 'что-то не так: {x}', '{x} или не {x}?', 'стоит купить: {x}?']
A_EN = ['{X}? Works on my machine. My machine is a 68000.', 'I looked into {x}. {X} looked back.',
 '{X} is a known issue. Known only to me, and I will not tell.', 'To understand {x} you need 64 KB of context. I have 63.',
 'Ah, {x}! In the 80s that was solved with a POKE.', 'I asked Karabas about {x}. He said: later.',
 '{X} has two problems: the first one, the second one and the off-by-one.', 'I have read everything about {x}. Both lines.',
 '{X}? Try turning it off and on again.', 'My neural network says {x} is fine. My neural network is 8 bits wide.',
 'Statistically, {x} works on Tuesdays.', '{X} is like the blitter: copy, fill, blend, no philosophy.',
 'Artemon barked at {x}. That is a review.', 'I would explain {x}, but it does not fit in a register.',
 '{X}: yes. Or no. I rounded it to 16 bits.', 'Pinocchio would lie about {x}. I just do not know.',
 'Good question about {x}! The good answer is in another castle.', 'I fixed {x}. Then {x} fixed me back.']
A_RU = ['{X}? У меня работает. Правда, у меня 68000.', 'Я посмотрел, что такое {x}. Оно посмотрело на меня в ответ.',
 '{X} — известная проблема. Известная только мне, и я не скажу.', 'Чтобы понять, что такое {x}, нужно 64 КБ контекста. У меня 63.',
 'А, {x}! В 80-е это решали одним POKE.', 'Я спросил у Карабаса, что такое {x}. Он сказал: потом.',
 '{X}: тут две проблемы — первая, вторая и ошибка на единицу.', 'Про это — {x} — я прочитал всё. Обе строчки.',
 '{X}? Попробуйте выключить и включить.', 'Моя нейросеть говорит: {x} — в порядке. Нейросеть у меня 8-битная.',
 'По статистике, {x} работает по вторникам.', '{X} — как блиттер: копировать, залить, смешать, без философии.',
 'Артемон гавкнул: {x} — гав! Это рецензия.', 'Я бы объяснил, что такое {x}, но не влезает в регистр.',
 '{X}: да. Или нет. Я округлил до 16 бит.', 'Буратино соврал бы, что такое {x}. А я просто не знаю.',
 'Хороший вопрос: {x}! Хороший ответ — в другом замке.', '{X}? Я это починил. Потом оно починило меня.']
SHOWX = [  # (tool, result) in en / ru with the subject
 (('Search("{x}")', 'Found 42 matches in 0 files.'), ('Search("{x}")', 'Найдено 42 совпадения в 0 файлах.')),
 (('Read({f}.c)', 'Read 1 337 bytes. {X} is somewhere in there.'), ('Read({f}.c)', 'Прочитано 1 337 байт. {X} — где-то там.')),
 (('Bash(make {f})', "make: *** No rule to make target '{f}'. Stop."), ('Bash(make {f})', "make: *** No rule to make target '{f}'. Stop.")),
 (('Write({f}.txt)', '0 lines written (no inspiration).'), ('Write({f}.txt)', 'Записано 0 строк (вдохновение не пришло).')),
]
SHOWX_SAY = (['Done. {X} is now officially somebody else s problem.', 'All good: {x} is in the commit, the commit is in a drawer.',
               'I touched nothing, but {x} feels better already.'],
             ['Готово. Теперь {x} — официально чужая проблема.', 'Всё хорошо: {x} — в коммите, коммит — в столе.',
              'Я ничего не трогал, но {x} — уже лучше.'])
GENQ_EN = ['why?', 'what should i do?', 'is it true?', 'how?', 'any advice?', 'what now?', 'are you sure?', 'really?',
 'can you think?', 'what is 2+2?', 'tell me something', 'say something smart', 'what do you know?', 'hmm', 'ok',
 'i have a question', 'answer me', 'yes or no?', 'what is the answer?', 'are you alive?']
GENQ_RU = ['почему?', 'что мне делать?', 'это правда?', 'как?', 'есть совет?', 'и что теперь?', 'ты уверен?', 'правда?',
 'ты умеешь думать?', 'сколько будет 2+2?', 'расскажи что-нибудь', 'скажи что-нибудь умное', 'что ты знаешь?', 'хм',
 'ок', 'у меня вопрос', 'ответь мне', 'да или нет?', 'какой ответ?', 'ты живой?']
CITY = (['Moscow', 'London', 'Kyiv', 'Berlin', 'Minsk', 'Riga', 'the Land of Fools'],
        ['Москве', 'Лондоне', 'Киеве', 'Берлине', 'Минске', 'Риге', 'Стране Дураков'])
SERVER = re.compile(r'karabas\.uk|сервер|server|онлайн|online|IP|open-meteo', re.I)

def cap(s): return s[:1].upper() + s[1:]

class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        srv = json.load(open(os.path.join(HERE, 'srv-answers.json'), encoding='utf-8'))['langs']
        self.srv = srv
        self.chars = set(open(os.path.join(HERE, 'chars.txt'), encoding='utf-8').read()) | {' '}
        mt = mtext()
        self.gen = ([mt[k][0] for k in range(100, 140) if k in mt], [mt[k][1] for k in range(100, 140) if k in mt])
        for li, l in enumerate(('en', 'ru')):
            self.gen[li].extend(a for a in srv[l]['general'] if not SERVER.search(a))
        # mtext key-word answers by their rule: (questions en, ru) -> (answers en, ru)
        self.mrules = []
        for m in re.finditer(r'\{ "([^"]+)", (\d+), (\d+), (-?\d+) \}', open(os.path.join(HERE, '../apps/mcode/mtext.c'), encoding='utf-8').read()):
            frm, n, show = int(m.group(2)), int(m.group(3)), int(m.group(4))
            if show >= 0: continue
            kws = [k.strip() for k in m.group(1).split('|') if k.strip()]
            self.mrules.append((kws, [mt[200 + frm + i] for i in range(n) if 200 + frm + i in mt]))

    def fill(self, s, li):
        r = self.r
        return (s.replace('{time}', '%d:%02d' % (r.randrange(24), r.randrange(60)))
                 .replace('{date}', '%d.%02d' % (r.randrange(1, 29), r.randrange(1, 13)))
                 .replace('{n}', str(r.randrange(2, 99))).replace('{city}', r.choice(CITY[li]))
                 .replace('{temp}', '%+d °C' % r.randrange(-25, 33))
                 .replace('{sky}', r.choice(list(self.srv[('en', 'ru')[li]]['sky'].values()))))

    def noise(self, q):
        """how people type: case, final punctuation, small typos"""
        r = self.r
        x = r.random()
        if x < 0.3: q = cap(q)
        elif x < 0.35: q = q.upper()
        if q.endswith('?') and r.random() < 0.3: q = q[:-1]
        elif r.random() < 0.1: q += r.choice(['!', '??', '...', ' :)'])
        if len(q) > 4 and r.random() < 0.1:
            i = r.randrange(len(q) - 1)
            q = q[:i] + q[i + 1] + q[i] + q[i + 2:]
        return q

    def sample(self):
        r = self.r
        li = r.randrange(2)
        l = ('en', 'ru')[li]
        k = r.random()
        if k < 0.30:                                    # the server's rules
            i = r.randrange(len(TOPIC_Q))
            rule = self.srv[l]['rules'][i]
            q = r.choice(TOPIC_Q[i][li] + [x for x in rule['keys'] if '*' not in x])
            says = [a for a in rule['say'] if not SERVER.search(a)] or self.gen[li]
            out = [(SAY, self.fill(r.choice(says), li))]
        elif k < 0.40:                                  # mtext's rules
            kws, ans = r.choice(self.mrules)
            if not ans: return self.sample()
            q = r.choice(kws).strip()
            if len(q) < 3: return self.sample()
            a = r.choice(ans)
            q = q if not re.search('[а-яё]', q) else q
            li = 1 if re.search('[а-яё]', q) else 0
            out = [(SAY, a[li])]
        elif k < 0.52:                                  # the server's shows
            i = r.randrange(len(self.srv[l]['shows']))
            sh = self.srv[l]['shows'][i]
            q = r.choice(SHOW_Q[i][li]) if i < len(SHOW_Q) else r.choice((GENQ_EN, GENQ_RU)[li])
            out = [(KIND[t], x) for t, x in sh['steps']] + [(SAY, r.choice(sh['say']))]
        elif k < 0.80:                                  # the subject repeated
            x = r.choice((SUBJ_EN, SUBJ_RU)[li])
            q = r.choice((Q_EN, Q_RU)[li]).format(x=x)
            if r.random() < 0.2:
                tool, res = r.choice(SHOWX)[li]
                f = re.sub('[^a-z0-9]+', '_', x.lower()).strip('_') or 'thing'
                out = [(TOOL, tool.format(x=x, f=f)), (RES, res.format(X=cap(x), f=f)),
                       (SAY, r.choice(SHOWX_SAY[li]).format(x=x, X=cap(x)))]
            else:
                out = [(SAY, r.choice((A_EN, A_RU)[li]).format(x=x, X=cap(x)))]
        else:                                           # anything: a general answer
            q = r.choice((GENQ_EN, GENQ_RU)[li]) if r.random() < 0.5 else \
                r.choice((Q_EN, Q_RU)[li]).format(x=r.choice((SUBJ_EN, SUBJ_RU)[li]))
            out = [(SAY, self.fill(r.choice(self.gen[li]), li))]
        s = Q + self.noise(q) + ''.join(t + x for t, x in out) + END
        bad = set(c for c in s if c not in self.chars and c > '\x08')
        if bad: raise SystemExit('characters outside the font: %r in %r' % (bad, s))
        return s

def main():
    out = sys.argv[1]
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 60000
    g = Gen(19)
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        for _ in range(n): f.write(g.sample() + '\n')     # a sample ends with END (answers may hold new lines)

if __name__ == '__main__':
    main()
