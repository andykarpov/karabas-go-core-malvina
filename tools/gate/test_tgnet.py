#!/usr/bin/env python3
"""О72: tgnet.py on the real Telethon, whose connection is made up here: nothing goes to the network. Needs telethon. test_tgnet.py (exit 1: wrong). ~4 s"""
import asyncio
import datetime
import json
import os
import re
import stat
import sys
import tempfile
import time

HOME = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
os.environ.update(XDG_CONFIG_HOME=HOME.name, APPDATA=HOME.name, HOME=HOME.name)
from telethon import errors, functions as F, types as T         # noqa: E402
from telethon.crypto import AuthKey     # noqa: E402
import tg       # noqa: E402
import tgnet    # noqa: E402

LOG = os.path.join(HOME.name, 'log.txt')
sys.stdout, OUT = open(LOG, 'w', encoding='utf-8'), sys.stdout
tgnet.SOON, tgnet.OFTEN, tgnet.LATE, tgnet.RETRY = 0.05, 0, 0.1, 0.05
bad = n = 0
ME, ANN, BOB, GROUP, CLUB, NEWS = 6123456789, 5000000001, 777000123, 1001234567, 1234567890, 9876543210
C = {k: str(v) for k, v in dict(me=ME, ann=ANN, bob=BOB, group=-GROUP, club=-10 ** 12 - CLUB, news=-10 ** 12 - NEWS).items()}


def check(what, got, want=True):
    global bad, n
    n += 1
    if got != want:
        bad += 1
        print('test_tgnet: %s: %r, not %r  WRONG' % (what, got, want), file=OUT, flush=True)


def at(t):
    return datetime.datetime.fromtimestamp(1800000000 + t, datetime.timezone.utc)


def no(f, *a):
    try:
        f(*a)
        return 'done'
    except tg.No as e:
        return str(e)


# ---------------------------------------------------------------- the made-up Telegram
def user(i, name, **k):
    return T.User(id=i, first_name=name, access_hash=i + 1, **k)


def chan(i, name, **k):
    return T.Channel(id=i, title=name, photo=T.ChatPhotoEmpty(), date=at(0), access_hash=i + 1, **k)


def rights(**k):
    return T.ChatBannedRights(until_date=None, **k)


P, PC, PG = T.PeerUser, T.PeerChannel, T.PeerChat
people = [user(ME, 'Self', is_self=True), user(ANN, 'Ann', last_name='Lee', status=T.UserStatusOnline(expires=at(9))), user(BOB, 'Bob', status=T.UserStatusOffline(was_online=at(50)))]
places = [T.Chat(id=GROUP, title='Family', photo=T.ChatPhotoEmpty(), participants_count=5, date=at(0), version=1), chan(CLUB, 'Club', megagroup=True, default_banned_rights=rights()),
          chan(NEWS, 'News', broadcast=True)]


def msg(i, peer, text='', t=0, sender=None, **k):
    return T.Message(id=i, peer_id=peer, date=at(t or i), message=text, from_id=P(sender) if sender else None, **k)


def doc(mime, size, *attrs, **k):
    return T.MessageMediaDocument(document=T.Document(id=77, access_hash=1, file_reference=b'r', date=at(0), mime_type=mime, size=size, dc_id=2, attributes=list(attrs), **k))


PHOTO = T.MessageMediaPhoto(photo=T.Photo(id=55, access_hash=1, file_reference=b'r', date=at(0), dc_id=2, sizes=[
    T.PhotoStrippedSize('i', b'x'), T.PhotoSize('m', 320, 240, 10), T.PhotoSize('x', 800, 600, 20), T.PhotoSizeProgressive('y', 1280, 960, [5, 30])]))
FILE = bytes(range(256)) * 2500                 # 640000: three pieces
box = {}


def begin():
    box.clear()
    box.update({
        'me': [msg(5, P(ME), 'a list', out=True)],
        'ann': [msg(11, P(ANN), 'Hello'), msg(12, P(ANN), 'Hi **there** __init__', out=True), msg(13, P(ANN), 'And?', reply_to=T.MessageReplyHeader(reply_to_msg_id=3))],
        'bob': [msg(9, P(BOB), '', media=doc('audio/ogg', 900, T.DocumentAttributeAudio(duration=14, voice=True)))],
        'group': [msg(10, PG(GROUP), 'dinner', sender=BOB)],
        'club': [msg(101, PC(CLUB), 'look', sender=ANN, media=PHOTO), msg(102, PC(CLUB), '', sender=BOB, media=doc('application/zip', len(FILE), T.DocumentAttributeFilename('a b.zip')))],
        'news': [msg(7, PC(NEWS), 'New!', post=True)]})


begin()
OLD = {3: msg(3, P(ANN), 'an old question')}
unread = {'club': 2, 'ann': 1}
asked, sent, inside, refuse = [], [], [], {}
clients = []


def key_of(peer):
    i = getattr(peer, 'user_id', None) or -(getattr(peer, 'chat_id', 0) or 0) or -10 ** 12 - peer.channel_id if not isinstance(peer, T.InputPeerSelf) else ME
    return {v: k for k, v in C.items()}[str(i)]


def dialogs():
    quiet = T.PeerNotifySettings(mute_until=at(10 ** 9))
    return [T.Dialog(peer=box[k][-1].peer_id, top_message=box[k][-1].id, read_inbox_max_id=0, read_outbox_max_id=11, unread_count=unread.get(k, 0), unread_mentions_count=0,
                     unread_reactions_count=0, unread_poll_votes_count=0, notify_settings=quiet if k == 'bob' else T.PeerNotifySettings(), pinned=k == 'me', pts=1 if k in ('club', 'news') else None)
            for k in box]


def upd(*us):
    return T.Updates(updates=list(us), users=people, chats=places, date=at(0), seq=0)


pts = {'': 1, 'club': 1, 'news': 1}


def step(k=''):
    pts[k] += 1
    return {'pts': pts[k], 'pts_count': 1}


def answer(r):
    name = type(r).__name__
    asked.append(name)
    e = refuse.get(name)
    if e:
        raise e
    if name == 'SendCodeRequest':
        return T.auth.SentCode(type=T.auth.SentCodeTypeApp(length=5), phone_code_hash='h')
    if name == 'SignInRequest':
        raise errors.PhoneCodeInvalidError(None) if r.phone_code == '11111' else errors.PhoneCodeExpiredError(None) if r.phone_code == '00000' else errors.SessionPasswordNeededError(None)
    if name == 'GetPasswordRequest':
        return 'pwd'
    if name == 'CheckPasswordRequest':
        if r.password == 'pwd wrong':
            raise errors.PasswordHashInvalidError(None)
        inside.append(1)
        return T.auth.Authorization(user=people[0])
    if name == 'GetUsersRequest':
        if not inside:
            raise errors.AuthKeyUnregisteredError(None)
        return [next((u for u in people if u.id == getattr(i, 'user_id', ME)), T.UserEmpty(id=getattr(i, 'user_id', 0))) for i in r.id]
    if name == 'GetStateRequest':
        return T.updates.State(pts=pts[''], qts=0, date=at(0), seq=0, unread_count=0)
    if name == 'GetDifferenceRequest':
        return T.updates.DifferenceEmpty(date=at(0), seq=0)
    if name == 'GetChannelDifferenceRequest':
        return T.updates.ChannelDifferenceEmpty(pts=r.pts, final=True, timeout=60)
    if name == 'GetNotifySettingsRequest':
        return T.PeerNotifySettings(mute_until=at(10 ** 9) if isinstance(r.peer, T.InputNotifyBroadcasts) else None)
    if name == 'GetDialogsRequest':
        return T.messages.Dialogs(dialogs=dialogs(), messages=[box[k][-1] for k in box], chats=places, users=people)
    if name == 'GetHistoryRequest':
        ms = [m for m in box[key_of(r.peer)] if not r.offset_id or m.id < r.offset_id]
        return T.messages.Messages(messages=ms[::-1][:r.limit], topics=[], chats=places, users=people)
    if name == 'GetMessagesRequest':
        ids = [i.id for i in r.id]
        k = key_of(r.channel) if hasattr(r, 'channel') else None
        ms = {m.id: m for x in box if (x in ('club', 'news')) == bool(k) and k in (None, x) for m in box[x]}
        ms.update({} if k else OLD)
        return T.messages.Messages(messages=[ms.get(i) or T.MessageEmpty(id=i, peer_id=None) for i in ids], topics=[], chats=places, users=people)
    if name in ('SendMessageRequest', 'SendMediaRequest'):
        sent.append(r)
        k = key_of(r.peer)
        if name == 'SendMessageRequest' and k == 'ann':
            return T.UpdateShortSentMessage(id=500 + len(sent), date=at(500), out=True, **step())
        m = msg(500 + len(sent), box[k][-1].peer_id, r.message, out=True, media=getattr(r, 'media', None) and doc('application/octet-stream', 3, T.DocumentAttributeFilename('x.bin')))
        new = T.UpdateNewChannelMessage(m, **step(k)) if k in ('club', 'news') else T.UpdateNewMessage(m, **step())
        return upd(T.UpdateMessageID(id=m.id, random_id=r.random_id), new)
    if name == 'SaveFilePartRequest':
        return True
    if name == 'ReadHistoryRequest':
        return True if hasattr(r, 'channel') else T.messages.AffectedMessages(**step())
    if name == 'GetFullChannelRequest':
        return T.messages.ChatFull(full_chat=type('Full', (), {'participants_count': 148})(), chats=places, users=[])
    if name == 'GetChatsRequest':
        return T.messages.Chats(chats=[places[0]])
    if name == 'GetFileRequest':
        b = FILE if isinstance(r.location, T.InputDocumentFileLocation) else ('size ' + r.location.thumb_size).encode()
        return T.upload.File(type=T.storage.FileJpeg(), mtime=0, bytes=b[r.offset:r.offset + r.limit])
    if name == 'LogOutRequest':
        inside.clear()
        return T.auth.LoggedOut()
    raise AssertionError('not known here: ' + name)


class Sender:
    """instead of MTProtoSender: no socket"""
    def __init__(self):
        self.on, self.auth_key, self.disconnected = False, AuthKey(bytes([7]) * 256), None

    async def connect(self, where):
        if 'connect' in refuse:
            raise refuse['connect']
        if self.on:
            return False
        self.on, self.disconnected = True, asyncio.get_running_loop().create_future()
        return True

    def is_connected(self):
        return self.on

    def _transport_connected(self):
        return self.on

    def _keepalive_ping(self, i):
        pass

    def send(self, r, ordered=False):
        f = asyncio.get_running_loop().create_future()
        while hasattr(r, 'query'):
            r = r.query
        try:
            if not self.on:
                raise ConnectionError('off')
            f.set_result(answer(r) if not isinstance(r, F.help.GetConfigRequest) else None)
        except Exception as e:
            f.set_exception(e)
        return f

    async def disconnect(self):
        self.cut()

    def cut(self):
        self.on = False
        if self.disconnected and not self.disconnected.done():
            self.disconnected.set_result(None)


class Client(tgnet.Client):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self._sender, self.made = Sender(), k
        clients.append(self)


def happen(*us, short=None):
    w.loop.call_soon_threadsafe(clients[-1]._updates_queue.put_nowait, short or upd(*us))


def till(f, what='', t=5):
    end = time.time() + t
    while time.time() < end:
        r = f()
        if r:
            return r
        time.sleep(0.01)
    return None


# ---------------------------------------------------------------- the words, one by one
N = {ANN: 'Ann Lee', BOB: 'Bob', -10 ** 12 - CLUB: 'Club', -10 ** 12 - NEWS: 'News', ME: 'Self'}


def told(m, read=0, known=None):
    r = tgnet.message(m, ME, N, read, known)
    return r


def what(m):
    r = tgnet.media(m)
    return ' '.join(r).strip()


V = T.DocumentAttributeVideo
check('photo', what(PHOTO), 'photo 1280 960')
check('a photo that is over', what(T.MessageMediaPhoto(ttl_seconds=5)), 'other')
check('a photo to be seen once', what(T.MessageMediaPhoto(photo=PHOTO.photo, ttl_seconds=5)), 'other')
check('file', what(doc('application/zip', 5 << 30, T.DocumentAttributeFilename('a b.zip'))), 'file 5368709120 a b.zip')
check('file without a name', what(doc('x/y', 7)), 'file 7 file')
check('voice', what(doc('audio/ogg', 9, T.DocumentAttributeAudio(duration=14, voice=True))), 'voice 14')
check('song', what(doc('audio/mpeg', 9, T.DocumentAttributeAudio(duration=200))), 'audio 200')
check('video', what(doc('video/mp4', 9, V(duration=12.6, w=9, h=9))), 'video 12')
check('round', what(doc('video/mp4', 9, V(duration=3, w=9, h=9, round_message=True))), 'round 3')
check('gif', what(doc('video/mp4', 9, V(duration=3, w=9, h=9), T.DocumentAttributeAnimated())), 'gif')
check('sticker', what(doc('image/webp', 9, T.DocumentAttributeSticker(alt='x', stickerset=T.InputStickerSetEmpty()))), 'sticker x')
check('place', what(T.MessageMediaGeo(geo=T.GeoPointEmpty())), 'place')
check('contact', what(T.MessageMediaContact(phone_number='1', first_name='Al', last_name='', vcard='', user_id=1)), 'contact Al')
check('a link is no thing of its own', what(T.MessageMediaWebPage(webpage=T.WebPageEmpty(id=1))), '')
check('something new', what(T.MessageMediaUnsupported()), 'other')
r = told(msg(1, P(ANN)))
check('empty: something new', (r['what'], r['who'], r['mine']), ('other', 'Ann Lee', False))
r = told(msg(8, P(ANN), 'x', out=True, edit_date=at(9)), 8)
check('mine, read, edited', (r['who'], r['mine'], r['read'], r['edited'], r['time']), ('', True, True, True, 1800000008))
r = told(msg(9, P(ANN), 'x', out=True, edit_date=at(9), edit_hide=True), 8)
check('not read, a change not of the text', (r['read'], r['edited']), (False, False))
r = told(msg(9, P(ME), 'x'))
check('to myself', (r['mine'], r['read']), (True, True))
r = told(msg(9, P(ME), 'x', fwd_from=T.MessageFwdHeader(date=at(1), from_id=P(BOB))))
check('kept from another', (r['mine'], r['who'], r['text']), (False, 'Bob', 'x'))
check('passed on', told(msg(9, P(ANN), 'x', fwd_from=T.MessageFwdHeader(date=at(1), from_id=PC(NEWS))))['text'], '→ News\nx')
check('passed on, the name hidden', told(msg(9, P(ANN), 'x', fwd_from=T.MessageFwdHeader(date=at(1), from_name='Zed')))['text'], '→ Zed\nx')
check('a channel\'s post', told(msg(9, PC(NEWS), 'x', post=True))['who'], 'News')
check('in a group', told(msg(9, PC(CLUB), 'x', sender=BOB))['who'], 'Bob')
H = T.MessageReplyHeader
check('an answer', told(msg(9, P(ANN), 'x', reply_to=H(reply_to_msg_id=4)), 0, lambda i: {'who': 'W%d' % i, 'text': 't'})['reply'], {'id': 4, 'who': 'W4', 'what': '', 'text': 't'})
check('an answer by a quote', told(msg(9, P(ANN), 'x', reply_to=H(reply_to_msg_id=4, quote=True, quote_text='q')))['reply'], {'id': 4, 'who': '…', 'what': '', 'text': 'q'})
check('a stranger without a name is not me', told(msg(9, PC(CLUB), 'x', sender=987654321))['who'], '…')
check('a topic\'s head', told(msg(9, PC(CLUB), 'x', reply_to=H(reply_to_msg_id=4, forum_topic=True))).get('reply'), None)
check('an answer in a topic', told(msg(9, PC(CLUB), 'x', reply_to=H(reply_to_msg_id=4, forum_topic=True, reply_to_top_id=2)))['reply']['id'], 4)
check('an answer to another chat', told(msg(9, P(ANN), 'x', reply_to=H(reply_to_msg_id=4, reply_to_peer_id=PC(NEWS)))).get('reply'), None)
check('an answer to a story', told(msg(9, P(ANN), 'x', reply_to=T.MessageReplyStoryHeader(peer=P(ANN), story_id=4))).get('reply'), None)


def act(a, sender=ANN):
    r = told(T.MessageService(id=1, peer_id=PC(CLUB), date=at(0), from_id=P(sender), action=a))
    return r['system'], r['who'], r['what'], r['info']


check('came', act(T.MessageActionChatAddUser(users=[ANN])), (True, 'Ann Lee', 'joined', ''))
check('brought', act(T.MessageActionChatAddUser(users=[BOB, 5])), (True, 'Ann Lee', 'added', 'Bob, ?'))
check('left', act(T.MessageActionChatDeleteUser(user_id=ANN)), (True, 'Ann Lee', 'left', ''))
check('put out', act(T.MessageActionChatDeleteUser(user_id=BOB)), (True, 'Ann Lee', 'removed', 'Bob'))
check('a new title', act(T.MessageActionChatEditTitle(title='Z')), (True, 'Ann Lee', 'title', 'Z'))
check('a call not taken', act(T.MessageActionPhoneCall(call_id=1)), (True, 'Ann Lee', 'call', '0'))
check('another word', act(T.MessageActionHistoryClear()), (True, 'Ann Lee', 'other', ''))
for a, want in (({}, True), ({'creator': True}, False), ({'admin_rights': T.ChatAdminRights(post_messages=True)}, False), ({'admin_rights': T.ChatAdminRights()}, True)):
    check('a channel %s' % list(a), tgnet.closed(chan(1, 'x', broadcast=True, **a)), want)
for a, want in (({}, False), ({'left': True}, True), ({'banned_rights': rights(send_messages=True)}, True), ({'default_banned_rights': rights(send_plain=True)}, True),
                ({'default_banned_rights': rights(send_messages=True), 'admin_rights': T.ChatAdminRights()}, False), ({'default_banned_rights': rights(send_media=True)}, False)):
    check('a group %s' % list(a), tgnet.closed(chan(1, 'x', megagroup=True, **a)), want)
check('a group not allowed', tgnet.closed(T.ChatForbidden(id=1, title='x')), True)
E = errors
for e, want in ((E.FloodWaitError(None, capture=30), 'wait 30'), (E.SlowModeWaitError(None, capture=9), 'wait 9'), (E.PhoneNumberFloodError(None), 'wait 86400'), (E.ChatWriteForbiddenError(None), 'no'),
                (E.UserBannedInChannelError(None), 'no'), (E.ChannelPrivateError(None), 'gone'), (E.MessageTooLongError(None), 'big'), (ConnectionError(), 'net'), (asyncio.TimeoutError(), 'net'),
                (E.AuthKeyUnregisteredError(None), 'login'), (E.SendCodeUnavailableError(None), 'no'), (E.TimedOutError(None, 'x'), 'net'), (KeyError(), 'net')):
    check(type(e).__name__, str(tgnet.why(e)), want)

# ---------------------------------------------------------------- the sign-in
from telethon.client import auth as A   # noqa: E402
A.pwd_mod.compute_check = lambda pwd, p: '%s %s' % (pwd, 'right' if p == ' one two ' else 'wrong')

w = tgnet.Wire(Client)
g = tg.Telega(w)
check('nothing is known: the key', w.state(), 'key')
tg.step(w, 'key', {'id': '1234567', 'hash': 'a' * 32})
check('then the number', w.state(), 'phone')
refuse['SendCodeRequest'] = E.ApiIdInvalidError(None)
check('a wrong key is told at the number', (no(tg.step, w, 'phone', {'phone': '+1 234'}), w.state()), ('key', 'key'))
del refuse['SendCodeRequest']
tg.step(w, 'key', {'id': '1234567', 'hash': 'a' * 32})
for e, want in ((E.PhoneNumberInvalidError(None), 'phone'), (E.FloodWaitError(None, capture=86000), 'wait 86000'), (ConnectionError(), 'net')):
    refuse['SendCodeRequest'] = e
    check('the number: ' + want, (no(tg.step, w, 'phone', {'phone': '+1 234'}), w.state()), (want, 'phone'))
del refuse['SendCodeRequest']
tg.step(w, 'phone', {'phone': '+1 234'})
check('the code', w.state(), 'code')
check('a wrong code', (no(tg.step, w, 'code', {'code': '11111'}), w.state()), ('code', 'code'))
check('an old code', (no(tg.step, w, 'code', {'code': '00000'}), w.state()), ('late', 'phone'))
tg.step(w, 'phone', {'phone': '+1 234'})
tg.step(w, 'code', {'code': '12345'})
check('the password', w.state(), 'password')
check('nothing kept before the end', json.load(open(os.path.join(tg.home(), 'telegram.json')))['session'], '')
check('a wrong password', (no(tg.step, w, 'password', {'password': 'x'}), w.state()), ('password', 'password'))
tg.step(w, 'password', {'password': ' one two '})
check('ready', till(lambda: w.state() == 'ready'), True)
CONF = os.path.join(tg.home(), 'telegram.json')
check('the session is kept', len(json.load(open(CONF))['session']) > 300, True)
if os.name != 'nt':
    check('for this user only', stat.S_IMODE(os.stat(CONF).st_mode), 0o600)
check('what is told of the computer', (clients[-1].made['device_model'], clients[-1].made['system_version']), ('Malvina Gate', '1'))

# ---------------------------------------------------------------- the list, the history
K = g.machines.pair(g.machines.code(), 'Malvina')
nonce = 0


def ask(path, body=None, **q):
    r = g.answer(path, {'k': K, **{a: str(b) for a, b in q.items()}}, body)
    return r[0].decode() if len(r) == 2 and isinstance(r[0], bytes) and not r[1].startswith('image') else r


def rows(s, k):
    return {ln.split()[1]: ln for ln in s.split('\n') if ln.startswith(k + ' ')}


def say(chat, text, body=None, **q):
    global nonce
    nonce += 1
    d = {'d': __import__('base64').urlsafe_b64encode(text.encode()).decode().rstrip('='), 'i': 1, 'n': 1} if body is None else {'w': text}
    return ask('/g/m' if body is None else '/g/u', body, e=g.store.epoch, c=C[chat], q='%08x' % nonce, **d, **q).strip()


s = ask('/g/s', a=0)
c = rows(s, 'c')
check('all the chats', sorted(c), sorted(C.values()))
check('kinds, flags, unread', {k: c[v].split()[2:5] for k, v in C.items()}, {
    'me': ['s', '1', '0'], 'ann': ['u', '0', '1'], 'bob': ['u', '2', '0'], 'group': ['g', '0', '0'], 'club': ['g', '0', '2'], 'news': ['c', '6', '0']})
check('the last word of a chat', c[C['club']].split('\t')[1:], ['Club', 'Bob', 'file', '640000 a b.zip', ''])
s = ask('/g/h', c=C['ann'])
m = rows(s, 'm')
check('the history', (list(m), m['12'].split()[2], m['12'].split('\t')[-1]), (['11', '12', '13'], '1', 'Hi **there** __init__'))
check('what it answers is fetched', m['13'].split('\t')[4:7], ['Ann Lee', '', 'an old question'])
check('before', list(rows(ask('/g/h', c=C['ann'], b=12), 'm')), ['11'])
ask('/g/h', c=C['club'])
check('a chat not mine', ask('/g/h', c='5550001112').strip(), 'TG gone')
refuse['GetHistoryRequest'] = E.ChannelPrivateError(None)
check('closed to me', ask('/g/h', c=C['news']).strip(), 'TG gone')
refuse['GetHistoryRequest'] = E.FloodWaitError(None, capture=40)
t = time.time()
check('too often: told, not slept', (ask('/g/h', c=C['news']).strip(), time.time() - t < 2), ('TG wait 40', True))
refuse.clear()
clients[-1]._flood_waited_requests.clear()

# ---------------------------------------------------------------- what happens
E0, S0 = g.store.epoch, g.store.seq


def news(chat=''):
    global S0
    r = ask('/g/s', e=E0, a=S0, c=C.get(chat, ''))
    S0 = int(r.split()[3]) if r.startswith('TG ok') else S0
    return r


def wait_for(pat, chat=''):
    got = []

    def look():
        got.append(news(chat))
        return re.search(pat, '\n'.join(got), re.M)
    return bool(till(look)) or got[-1]


happen(T.UpdateNewMessage(msg(14, P(ANN), 'one', t=60), **step()), T.UpdateEditMessage(msg(14, P(ANN), 'one more', t=60, edit_date=at(61)), **step()))
check('a message and its change, in turn', wait_for('^m 14 4 .*one more$', 'ann'))
check('one unread more', w.rows[ANN]['unread'], 2)
happen(T.UpdateReadHistoryOutbox(peer=P(ANN), max_id=12, **step()))
check('mine was read', wait_for('^m 12 3 ', 'ann'))
happen(T.UpdateReadHistoryInbox(peer=P(ANN), max_id=14, still_unread_count=0, **step()))
check('read on the phone', wait_for('^c %s u 0 0 ' % C['ann']))
happen(short=T.UpdateShortMessage(id=15, user_id=ANN, message='short', date=at(62), **step()))
check('a short one', wait_for('^m 15 0 .*Ann Lee.*short$', 'ann'))
happen(T.UpdateNewChannelMessage(msg(103, PC(CLUB), 'in the club', sender=BOB), **step('club')))
check('in a group', wait_for('^m 103 0 .*Bob.*in the club$', 'club'))
box['ann'].append(msg(15, P(ANN), 'short', t=62))
box['ann'] += [msg(103, P(ANN), 'the same number', t=70)]
happen(T.UpdateNewMessage(box['ann'][-1], **step()))
wait_for('^m 103 ', 'ann')
happen(T.UpdateDeleteChannelMessages(channel_id=CLUB, messages=[103], **step('club')))
check('deleted in the group', wait_for('^d 103$', 'club'))
check('and only there', 'gone' in g.store.talk[C['ann']][103], False)
check('its row has another last word', wait_for('^c %s .*a b.zip' % C['club']))
happen(T.UpdateDeleteMessages(messages=[14], **step()))
check('deleted', wait_for('^d 14$', 'ann'))
fresh = user(5550001112, 'Newcomer')
people.append(fresh)
C['fresh'] = '5550001112'
box['fresh'] = [msg(200, P(fresh.id), 'hello from a stranger')]
unread['fresh'] = 1
happen(T.UpdateNewMessage(box['fresh'][0], **step()))
check('a new chat comes whole', wait_for('^c 5550001112 u 0 1 .*Newcomer.*stranger$'))
del box['fresh']
happen(T.UpdateDialogPinned(peer=T.DialogPeer(P(ANN)), pinned=True))
check('a chat no more', wait_for('^c 5550001112 - '))
odd = msg(210, P(ANN), 'bad', t=80)
odd.date = 'Ann'
happen(T.UpdateNewMessage(odd, **step()), T.UpdateNewMessage(msg(211, P(ANN), 'good', t=81), **step()))
check('an odd one stops nothing', wait_for('^m 211 ', 'ann'))

# ---------------------------------------------------------------- sending, reading
check('letters as they are', (say('ann', '2*3*4 __init__ `x`', r=13)[:8], sent[-1].message, sent[-1].entities or None), ('TG sent ', '2*3*4 __init__ `x`', None))
check('mine is told at once', wait_for('^m %d 1 \\d+ 13\t.*And\\?\t2\\*3' % (500 + len(sent)), 'ann'))
k = len(sent)
check('in a group', say('club', 'hi'), 'TG sent %d' % (k + 501))
check('told there', wait_for('^m %d 1 ' % (k + 501), 'club'))
for e, want in ((E.ChatWriteForbiddenError(None), 'TG no'), (E.SlowModeWaitError(None, capture=9), 'TG wait 9'), (ConnectionError(), 'TG net')):
    refuse['SendMessageRequest'] = e
    check('not sent: ' + want, say('club', 'hi'), want)
refuse.clear()
check('a file', (say('group', 'x.bin', b'abc')[:8], sent[-1].media.attributes[0].file_name, sent[-1].media.force_file), ('TG sent ', 'x.bin', True))
ask('/g/r', c=C['club'], m=10 ** 6)
check('read', (asked[-1], w.rows[int(C['club'])]['unread']), ('ReadHistoryRequest', 0))
check('who is there', [ask('/g/i', c=C[k]).split('\n')[1] for k in ('ann', 'club', 'group', 'me')], ['i u -1', 'i g 148', 'i g 5', 'i s 0'])
k = len(asked)
ask('/g/i', c=C['club'])
check('not asked again at once', len(asked), k)

# ---------------------------------------------------------------- pictures and files
check('the size for a list, the whole one', (w.photo(C['club'], 101, False), w.photo(C['club'], 101, True)), (b'size x', b'size y'))
check('a file is no picture without one', no(w.photo, C['club'], 102, False), 'gone')
check('no such message', no(w.photo, C['club'], 999, False), 'gone')
size, it = w.file(C['club'], 102)
check('the file', (size, b''.join(it) == FILE), (len(FILE), True))
size, it = w.file(C['club'], 102)
next(it)
k = asked.count('GetFileRequest')
it.close()
check('left half way: no more is asked', asked.count('GetFileRequest'), k)

# ---------------------------------------------------------------- the connection
k = len(clients)
refuse['connect'] = ConnectionError()
w.loop.call_soon_threadsafe(clients[-1]._sender.cut)
check('the connection went', till(lambda: w.state() == 'wait'), True)
check('the machine hears of the net, not of the sign-in', ask('/g/s', a=0).strip(), 'TG net')
refuse.clear()
check('it is back', till(lambda: w.state() == 'ready'), True)
check('by the session kept, all anew', (len(clients) > k, news().strip()), (True, 'TG again'))
w.loop.call_soon_threadsafe(lambda: w.loop.create_task(clients[-1]._handle_auto_reconnect()))
k = asked.count('GetDifferenceRequest')
check('after a short sleep what was missed is asked for', till(lambda: asked.count('GetDifferenceRequest') > k), True)
E0, S0 = g.store.epoch, 0
ask('/g/h', c=C['news'])
box['news'].append(msg(20, PC(NEWS), 'missed', post=True))
w.loop.call_soon_threadsafe(w.refresh)
check('a hole in an open chat: all anew', till(lambda: g.store.epoch != E0), True)
till(lambda: C['news'] in g.store.chats)
refuse['GetUsersRequest'] = E.SessionRevokedError(None)
w.loop.call_soon_threadsafe(clients[-1]._sender.cut)
inside.clear()
check('signed out from the phone', till(lambda: w.state() == 'phone'), True)
check('nothing is left', (json.load(open(CONF))['session'], g.machines.all(), len(g.store.chats)), ('', [], 0))
refuse.clear()
tg.step(w, 'phone', {'phone': '+1 234'})
w.back()
check('back', w.state(), 'phone')
tg.step(w, 'phone', {'phone': '+1 234'})
tg.step(w, 'code', {'code': '12345'})
tg.step(w, 'password', {'password': ' one two '})
till(lambda: w.state() == 'ready')
w2 = tgnet.Wire(Client)                         # the gateway started again
w2.start(tg.Store())
check('started again: no sign-in', till(lambda: w2.state() == 'ready'), True)
w.leave()
check('left', (w.state(), asked[-1], json.load(open(CONF))['session']), ('phone', 'LogOutRequest', ''))
time.sleep(0.3)
check('and stays so', (w.state(), w.task.done()), ('phone', True))

sys.stdout.flush()
said = open(LOG, encoding='utf-8').read()
check('nothing of it in what it says', [x for x in ('Ann', 'Bob', 'Club', 'hello', str(ANN), str(CLUB), '234') if x in said], [])
print('test_tgnet: %d checks, %d WRONG' % (n, bad), file=OUT)
if bad:
    print(said, file=OUT)
OUT.flush()
os._exit(bad > 0)
