"""О72: the wire of «Телега» to the real Telegram, by Telethon 1.x (MIT): one connection, held in a thread of its own. tg.py says what a wire is.
Of the account only the session is kept on the disk (telegram.json of this user, beside the machines). It says neither who nor what."""
import asyncio
import io
import logging
import threading
import time

from telethon import TelegramClient, errors, events, functions, types, utils
from telethon.sessions import StringSession

import tg

CHATS = 200                                     # of the list, the newest
ASK, LONG = 25, 90                              # seconds: a question, a piece of a file
SOON, OFTEN, LATE, RETRY = 1, 20, 3, 2          # seconds: before the list is asked for again, between two such, a message on its way, a new connection
LOST = (errors.AuthKeyUnregisteredError, errors.AuthKeyInvalidError, errors.AuthKeyDuplicatedError, errors.AuthKeyNotFound, errors.SessionRevokedError,
        errors.SessionExpiredError, errors.UserDeactivatedError, errors.UserDeactivatedBanError)
GONE = (errors.ChannelPrivateError, errors.ChannelInvalidError, errors.PeerIdInvalidError, errors.ChatIdInvalidError, errors.MessageIdInvalidError, errors.MsgIdInvalidError)
QUIET = logging.getLogger('telega.quiet')       # Telethon's own words name chats
QUIET.addHandler(logging.NullHandler())
QUIET.propagate = False
QUIET.setLevel(logging.CRITICAL + 1)


def why(e):
    """an error of Telegram as a word of the protocol"""
    if isinstance(e, tg.No):
        return e
    if isinstance(e, LOST):
        return tg.No('login')
    if isinstance(e, (errors.PhoneNumberFloodError, errors.PhonePasswordFloodError)):
        return tg.No('wait 86400')
    if isinstance(e, errors.FloodError):
        return tg.No('wait %d' % max(int(getattr(e, 'seconds', 0) or 0), 1))
    if isinstance(e, GONE):
        return tg.No('gone')
    if isinstance(e, (errors.MessageTooLongError, errors.FilePartsInvalidError)):
        return tg.No('big')
    if isinstance(e, (errors.ServerError, errors.TimedOutError)):
        return tg.No('net')
    if isinstance(e, errors.RPCError):
        return tg.No('no')
    return tg.No('net')


# ---------------------------------------------------------------- what Telegram says, in the words of tg.py: from its bare objects, asking nobody
def title(e):
    if isinstance(e, types.User) and not utils.get_display_name(e):
        return e.username or ''
    return utils.get_display_name(e)


def kind(e, me):
    if isinstance(e, types.User):
        return 's' if e.id == me else 'u'
    if isinstance(e, (types.Chat, types.ChatForbidden)) or getattr(e, 'megagroup', None) or getattr(e, 'gigagroup', None):
        return 'g'
    return 'c'


def closed(e):
    """may I not write there"""
    if isinstance(e, types.User):
        return bool(e.deleted)
    if not isinstance(e, (types.Chat, types.Channel)) or e.left or getattr(e, 'deactivated', None):
        return True
    if e.creator:
        return False
    if isinstance(e, types.Channel) and not e.megagroup and not e.gigagroup:
        return not (e.admin_rights and e.admin_rights.post_messages)
    if e.admin_rights:
        return False
    return any(r and (r.send_messages or r.send_plain) for r in (getattr(e, 'banned_rights', None), e.default_banned_rights))


def size_of(p):
    """the pixels of a photo: its largest size"""
    return max(((s.w, s.h) for s in p.sizes or [] if getattr(s, 'w', 0) and getattr(s, 'h', 0)), default=(0, 0))


def media(m):
    """(what, info) of what hangs on a message"""
    if m is None or isinstance(m, (types.MessageMediaEmpty, types.MessageMediaWebPage)):
        return '', ''
    if isinstance(m, types.MessageMediaPhoto) and isinstance(m.photo, types.Photo) and not m.ttl_seconds:
        return 'photo', '%d %d' % size_of(m.photo)
    if isinstance(m, types.MessageMediaDocument) and isinstance(m.document, types.Document) and not m.ttl_seconds:
        d = m.document
        a = {type(x): x for x in d.attributes}
        name = a.get(types.DocumentAttributeFilename)
        video, audio, sticker = a.get(types.DocumentAttributeVideo), a.get(types.DocumentAttributeAudio), a.get(types.DocumentAttributeSticker)
        if sticker:
            return 'sticker', sticker.alt or ''
        if types.DocumentAttributeAnimated in a:
            return 'gif', ''
        if video:
            return 'round' if video.round_message else 'video', '%d' % video.duration
        if audio:
            return 'voice' if audio.voice else 'audio', '%d' % audio.duration
        return 'file', '%d %s' % (d.size, name.file_name if name else 'file')
    if isinstance(m, (types.MessageMediaGeo, types.MessageMediaGeoLive, types.MessageMediaVenue)):
        return 'place', getattr(m, 'title', '') or ''
    if isinstance(m, types.MessageMediaContact):
        return 'contact', ('%s %s' % (m.first_name or '', m.last_name or '')).strip()
    if isinstance(m, types.MessageMediaPoll):
        q = m.poll.question
        return 'poll', getattr(q, 'text', q) or ''
    return 'other', ''


def action(a, sender, names):
    """(what, info) of a word of the system; the machine says it in its own language"""
    def who(ids):
        return ', '.join(names.get(i) or '?' for i in ids)

    if isinstance(a, types.MessageActionPinMessage):
        return 'pin', ''
    if isinstance(a, types.MessageActionChatAddUser):
        return ('joined', '') if a.users == [sender] else ('added', who(a.users))
    if isinstance(a, (types.MessageActionChatJoinedByLink, types.MessageActionChatJoinedByRequest)):
        return 'joined', ''
    if isinstance(a, types.MessageActionChatDeleteUser):
        return ('left', '') if a.user_id == sender else ('removed', who([a.user_id]))
    if isinstance(a, types.MessageActionChatEditTitle):
        return 'title', a.title
    if isinstance(a, (types.MessageActionChatCreate, types.MessageActionChannelCreate)):
        return 'created', a.title
    if isinstance(a, types.MessageActionChatEditPhoto):
        return 'newphoto', ''
    if isinstance(a, (types.MessageActionPhoneCall, types.MessageActionGroupCall)):
        return 'call', '%d' % (a.duration or 0)
    return 'other', ''


ANSWERS = types.MessageReplyHeader, types.InputReplyToMessage           # the second: in what was just sent


def reply_id(m):
    """the message of the same chat it answers, 0: none (the head of a forum's topic is no question)"""
    r = m.reply_to
    if not isinstance(r, ANSWERS) or r.reply_to_peer_id or getattr(r, 'forum_topic', None) and not r.reply_to_top_id:
        return 0
    return r.reply_to_msg_id or 0


def message(m, me, names, read=0, known=None):
    """a message of Telethon as tg.py wants it; names: {id: name}; known(id): the one it answers, or None"""
    chat = utils.get_peer_id(m.peer_id)
    sender = utils.get_peer_id(m.from_id) if m.from_id else None
    f = getattr(m, 'fwd_from', None)
    mine = bool(m.out) or chat == me and not f
    r = {'id': m.id, 'who': '' if mine else names.get(sender or chat) or '…', 'text': getattr(m, 'message', None) or '', 'time': int(m.date.timestamp()) if m.date else 0,
         'mine': mine, 'read': mine and (m.id <= read or chat == me), 'edited': bool(getattr(m, 'edit_date', None) and not m.edit_hide)}
    a = getattr(m, 'action', None)
    if a is not None:
        r['system'] = True
        if isinstance(a, types.MessageActionCustomAction):
            r['text'] = a.message
        else:
            r['what'], r['info'] = action(a, sender or (me if mine else chat), names)
        return r
    r['what'], r['info'] = media(getattr(m, 'media', None))
    if not r['text'] and not r['what']:         # something newer than this program
        r['what'] = 'other'
    if f:
        src = names.get(utils.get_peer_id(f.from_id)) if f.from_id else f.from_name
        if chat == me:
            r['who'] = src or '…'
        elif src:                               # else another's words would look like the sender's own
            r['text'] = ('→ %s\n%s' % (src, r['text'])).rstrip()
    i, h = reply_id(m), m.reply_to
    if i or isinstance(h, ANSWERS) and h.quote_text:
        o = known and i and known(i) or {}
        r['reply'] = {'id': i, 'who': o.get('who') or '' if o else '…', 'what': o.get('what') or '', 'text': h.quote_text or o.get('text') or ''}
    return r


class Client(TelegramClient):
    after = None

    async def _handle_auto_reconnect(self):
        """a computer that slept: what was missed is asked for at once, not at the next message"""
        await super()._handle_auto_reconnect()
        await self.catch_up()
        if self.after:
            self.after()


class Wire:
    def __init__(self, make=Client):
        self.make, self.client, self.task, self.again = make, None, None, None
        self.turn = threading.Lock()            # the page's steps, one at a time
        self.conf = tg.load('telegram.json')
        self.st = 'wait' if self.conf.get('session') else 'phone' if self.conf.get('hash') else 'key'
        self.loop, self.me, self.number, self.last_fill = asyncio.new_event_loop(), 0, '', 0
        self.clear()

    def clear(self):
        self.rows, self.names, self.peers, self.early, self.abouts = {}, {}, {}, [], {}

    def start(self, store):
        self.store = store
        threading.Thread(target=self.loop.run_forever, daemon=True).start()
        if self.st == 'wait':
            self.loop.call_soon_threadsafe(self.up)

    def state(self):
        return self.st

    def up(self):
        self.st = 'wait'
        self.task = self.loop.create_task(self.live())

    def ask(self, co, limit=ASK):
        """from the gateway's threads; an error comes as tg.No"""
        f = asyncio.run_coroutine_threadsafe(co, self.loop)
        try:
            return f.result(limit)
        except Exception as e:
            f.cancel()
            raise why(e) from None

    # ------------------------------------------------ the sign-in: by the page or the terminal
    def fresh(self, session=''):
        c = self.make(StringSession(session), self.conf['id'], self.conf['hash'], device_model='Malvina Gate', system_version='1', app_version='1.1', lang_code='en',
                      system_lang_code='en', flood_sleep_threshold=0, sequential_updates=True, base_logger=QUIET)
        c.parse_mode = None                     # letters as they are, no marks
        c.after = self.refresh
        c.add_event_handler(self.event, events.Raw())
        return c

    async def drop(self):
        c, self.client = self.client, None
        if c:
            try:
                await asyncio.wait_for(c.disconnect(), 10)
            except Exception:
                pass

    def keep(self, **k):
        self.conf = {**self.conf, **k}
        tg.save('telegram.json', self.conf)

    def key(self, i, h):
        with self.turn:
            self.keep(id=i, hash=h, session='')
            self.st = 'phone'

    def phone(self, n):
        async def go():
            await self.drop()
            self.client = self.fresh()
            try:
                await self.client.connect()
                await self.client.send_code_request(n)
            except errors.ApiIdInvalidError:
                self.st = 'key'
                raise tg.No('key')
            except (errors.PhoneNumberInvalidError, errors.PhoneNumberBannedError, errors.PhoneNumberUnoccupiedError):
                raise tg.No('phone')
            self.number, self.st = n, 'code'
        with self.turn:
            self.ask(go(), 60)

    def code(self, c):
        async def go():
            if not self.client:                 # the hash of the code lived with it
                self.st = 'phone'
                raise tg.No('late')
            try:
                await self.client.sign_in(self.number, c)
            except errors.SessionPasswordNeededError:
                self.st = 'password'
                return
            except (errors.PhoneCodeInvalidError, errors.PhoneCodeEmptyError):
                raise tg.No('code')
            except errors.PhoneCodeExpiredError:
                self.st = 'phone'
                raise tg.No('late')
            except errors.PhoneNumberUnoccupiedError:
                self.st = 'phone'
                raise tg.No('phone')
            self.signed()
        with self.turn:
            self.ask(go(), 60)

    def password(self, p):
        async def go():
            if not self.client:
                self.st = 'phone'
                raise tg.No('late')
            try:
                await self.client.sign_in(password=p)
            except (errors.PasswordHashInvalidError, errors.PasswordEmptyError):
                raise tg.No('password')
            self.signed()
        with self.turn:
            self.ask(go(), 60)

    def signed(self):
        self.keep(session=self.client.session.save())
        self.up()

    def back(self):
        with self.turn:
            if self.st in ('code', 'password'):
                self.ask(self.drop())
                self.st = 'phone'
            elif self.st == 'phone':
                self.st = 'key'

    def leave(self):
        async def go():
            c, self.client = self.client, None
            if c:
                try:                            # not reached: the session is forgotten here all the same
                    await asyncio.wait_for(c.log_out(), 10)
                except Exception:
                    pass
            if self.task:                       # not before: its end would cut the connection
                self.task.cancel()
                await asyncio.wait([self.task], timeout=10)
            if c:
                try:
                    await asyncio.wait_for(c.disconnect(), 10)
                except Exception:
                    pass
            self.over()
        with self.turn:
            self.ask(go(), 40)

    def over(self):
        """signed out, by this side or by the other: the next one to sign in may be somebody else"""
        self.st = 'wait'
        self.keep(session='')
        self.clear()
        self.store.reset()
        tg.Machines().forget()
        self.st = 'phone'                       # the last: whoever sees it finds nothing left

    # ------------------------------------------------ the connection
    async def live(self):
        pause = RETRY
        while True:
            self.st = 'wait'
            try:
                if not self.client:
                    self.client = self.fresh(self.conf['session'])
                c = self.client
                if not c.is_connected():
                    await c.connect()
                me = await c.get_me()
                if not me:
                    raise errors.AuthKeyUnregisteredError(None)
                self.me = me.id
                self.clear()
                self.store.reset()
                await self.fill(c)
                early, self.early = self.early, []
                self.st, pause = 'ready', RETRY
                for u in early:
                    await self.event(u)
                await c.run_until_disconnected()
            except LOST:
                print('telegram: the session is over', flush=True)
                await self.drop()
                return self.over()
            except Exception as e:
                print('telegram: %s' % type(e).__name__, flush=True)
            self.st = 'wait'
            await self.drop()
            await asyncio.sleep(pause)
            pause = min(pause * 2, 60)

    def met(self, es):
        for e in es:
            if e is None or isinstance(e, (types.UserEmpty, types.ChatEmpty)):
                continue
            try:
                i = utils.get_peer_id(e)
                if title(e):
                    self.names[i] = title(e)
                if not getattr(e, 'min', None):
                    self.peers[i] = utils.get_input_peer(e)
            except (TypeError, ValueError):     # a kind of chat newer than this program
                pass

    async def silent(self, c):
        """which kinds of chats make no sound unless told otherwise"""
        r = {}
        for k, p in (('u', types.InputNotifyUsers()), ('g', types.InputNotifyChats()), ('c', types.InputNotifyBroadcasts())):
            try:
                s = await c(functions.account.GetNotifySettingsRequest(p))
                r[k] = bool(s.mute_until and s.mute_until.timestamp() > time.time())
            except errors.RPCError:
                r[k] = False
        return r

    async def fill(self, c):
        """the list of the chats, as Telegram has it now"""
        self.last_fill = time.time()
        quiet = await self.silent(c)
        ds = await c.get_dialogs(limit=CHATS, folder=0)
        for d in ds:
            f = getattr(d.message, 'forward', None)
            self.met([d.entity, getattr(d.message, 'sender', None), getattr(f, 'sender', None), getattr(f, 'chat', None)])
        for d in ds:
            if not isinstance(d.entity, (types.User, types.Chat, types.ChatForbidden, types.Channel, types.ChannelForbidden)):
                continue
            k, old, until = kind(d.entity, self.me), self.rows.get(d.id), d.dialog.notify_settings.mute_until
            top = d.message.id if d.message else 0
            row = {'id': d.id, 'kind': k, 'title': title(d.entity), 'pinned': d.pinned, 'closed': closed(d.entity),
                   'muted': quiet.get(k, False) if until is None else until.timestamp() > time.time()}
            if not old or top >= old['top'] or not d.message:
                self.rows[d.id] = {'top': top, 'unread': d.unread_count, 'out': max(d.dialog.read_outbox_max_id, old['out'] if old else 0)}
                row.update(unread=d.unread_count, last=self.told(d.message, d.dialog.read_outbox_max_id) if d.message else None)
            self.store.chat(row)
        now = {d.id for d in ds}
        for i in [i for i in self.rows if i not in now]:
            del self.rows[i]
            self.store.chat({'id': i, 'kind': '-', 'unread': 0, 'last': None})
        return ds

    def refresh(self):
        """the list may be not as it was: ask for it soon, once for many reasons"""
        if not self.again or self.again.done():
            self.again = self.loop.create_task(self.refill())

    async def refill(self):
        await asyncio.sleep(max(SOON, self.last_fill + OFTEN - time.time()))
        c = self.client
        if self.st != 'ready' or not c:
            return
        self.again = None                       # what happens from now on is a reason of its own
        try:
            ds = await self.fill(c)
            await asyncio.sleep(LATE)           # a message may be on its way still
            if c is self.client and self.st == 'ready' and any(self.hole(d) for d in ds):
                self.store.reset()
                await self.fill(c)
        except LOST:
            await c.disconnect()                # live() finds it out
        except Exception as e:
            print('telegram: %s' % type(e).__name__, flush=True)

    def hole(self, d):
        """Telegram did not tell all that was missed: an open chat lacks its last message"""
        with self.store.lock:
            t = self.store.talk.get(str(d.id))
            return bool(t and d.message and d.message.id > max(t))

    # ------------------------------------------------ what happens
    async def event(self, u):
        if self.st == 'wait':
            self.early.append(u)
        elif self.st == 'ready':
            try:
                await self.took(u)
            except Exception as e:
                print('telegram: %s of %s' % (type(e).__name__, type(u).__name__), flush=True)

    def told(self, m, read=0, known=None):
        return message(m, self.me, self.names, read, known)

    async def took(self, u):
        self.met((getattr(u, '_entities', None) or {}).values())
        if isinstance(u, (types.UpdateShortMessage, types.UpdateShortChatMessage)):
            m = events.NewMessage.build(u, None, self.me).message
            await self.came(m)
        elif isinstance(u, (types.UpdateNewMessage, types.UpdateNewChannelMessage)):
            await self.came(u.message)
        elif isinstance(u, (types.UpdateEditMessage, types.UpdateEditChannelMessage)):
            await self.came(u.message, False)
        elif isinstance(u, types.UpdateDeleteMessages):
            self.store.deleted(None, u.messages)
            for i in [i for i in self.rows if i > -10 ** 12]:
                self.lost_last(i, u.messages)
        elif isinstance(u, types.UpdateDeleteChannelMessages):
            i = utils.get_peer_id(types.PeerChannel(u.channel_id))
            self.store.deleted(i, u.messages)
            self.lost_last(i, u.messages)
        elif isinstance(u, (types.UpdateReadHistoryInbox, types.UpdateReadChannelInbox)):
            i = utils.get_peer_id(getattr(u, 'peer', None) or types.PeerChannel(u.channel_id))
            if i in self.rows and not getattr(u, 'top_msg_id', None):
                self.rows[i]['unread'] = u.still_unread_count
                self.store.chat({'id': i, 'unread': u.still_unread_count})
        elif isinstance(u, (types.UpdateReadHistoryOutbox, types.UpdateReadChannelOutbox)):
            i = utils.get_peer_id(getattr(u, 'peer', None) or types.PeerChannel(u.channel_id))
            if i in self.rows:
                self.rows[i]['out'] = max(self.rows[i]['out'], u.max_id)
            self.store.read(i, u.max_id)
        elif isinstance(u, (types.UpdateChannel, types.UpdateChat, types.UpdateNotifySettings, types.UpdateDialogPinned, types.UpdatePinnedDialogs, types.UpdateFolderPeers,
                            types.UpdateDialogUnreadMark, types.UpdateUserName)):
            self.refresh()

    def lost_last(self, i, ids):
        """the last message of a chat was deleted: the list says which is the last now"""
        if self.rows.get(i, {}).get('top') in ids:
            self.rows[i]['top'] = 0
            self.refresh()

    async def came(self, m, new=True):
        if not m or isinstance(m, types.MessageEmpty):
            return
        i = utils.get_peer_id(m.peer_id)
        row = self.rows.get(i)
        if not row:                             # a chat not seen before: its title and all come with the list
            return self.refresh()
        with self.store.lock:
            open_ = str(i) in self.store.talk
        asked = {}
        r = reply_id(m)
        if open_ and new and r and not self.kept(i, r):
            try:
                asked = await asyncio.wait_for(self.fetch(i, [r]), 5)
            except Exception:
                pass
        d = self.told(m, row['out'], lambda n: self.kept(i, n) or asked.get(n) and self.told(asked[n]))
        self.store.message(i, d, new)
        if new and m.id > row['top']:
            row['top'] = m.id
            row['unread'] += not d['mine']
            self.store.chat({'id': i, 'last': d, 'unread': row['unread']})
        elif m.id == row['top']:
            self.store.chat({'id': i, 'last': d})

    def kept(self, chat, i):
        with self.store.lock:
            m = self.store.talk.get(str(chat), {}).get(i)
            return m if m and not m.get('gone') else None

    # ------------------------------------------------ what tg.py asks for
    async def peer(self, chat):
        chat = int(chat)
        if chat in self.peers:
            return self.peers[chat]
        try:
            return await self.client.get_input_entity(chat)
        except (ValueError, TypeError):
            raise tg.No('gone')

    async def fetch(self, chat, ids):
        """{id: message}: the ones that are there"""
        p, ids = await self.peer(chat), [types.InputMessageID(i) for i in ids]
        r = await self.client(functions.channels.GetMessagesRequest(utils.get_input_channel(p), ids) if isinstance(p, types.InputPeerChannel) else functions.messages.GetMessagesRequest(ids))
        self.met(r.users + r.chats)
        return {m.id: m for m in r.messages if not isinstance(m, types.MessageEmpty) and utils.get_peer_id(m.peer_id) == int(chat)}

    def history(self, chat, before, n):
        async def go():
            r = await self.client(functions.messages.GetHistoryRequest(await self.peer(chat), offset_id=before, offset_date=None, add_offset=0, limit=n, max_id=0, min_id=0, hash=0))
            self.met(r.users + r.chats)
            ms = {m.id: m for m in r.messages if not isinstance(m, types.MessageEmpty)}
            far = sorted({reply_id(m) for m in ms.values()} - set(ms) - {0})
            old = await self.fetch(chat, far) if far else {}
            read = self.rows.get(int(chat), {}).get('out', 0)

            def known(i):
                m = ms.get(i) or old.get(i)
                return m and self.told(m)
            return [self.told(ms[i], read, known) for i in sorted(ms)]
        return self.ask(go())

    def about(self, chat):
        async def go():
            p = await self.peer(chat)
            if isinstance(p, types.InputPeerChannel):
                f = await self.client(functions.channels.GetFullChannelRequest(utils.get_input_channel(p)))
                self.met(f.chats)
                e = next((e for e in f.chats if utils.get_peer_id(e) == int(chat)), None)
                return kind(e, self.me), f.full_chat.participants_count or 0
            if isinstance(p, types.InputPeerChat):
                r = await self.client(functions.messages.GetChatsRequest([p.chat_id]))
                return 'g', getattr(r.chats[0], 'participants_count', 0) if r.chats else 0
            if int(chat) == self.me:
                return 's', 0
            r = await self.client(functions.users.GetUsersRequest([utils.get_input_user(p)]))
            s = getattr(r[0], 'status', None) if r else None
            return 'u', -1 if isinstance(s, types.UserStatusOnline) else int(s.was_online.timestamp()) if isinstance(s, types.UserStatusOffline) else 0
        t, r = self.abouts.get(chat, (0, None))
        if t < time.time() - 60:
            r = self.ask(go())
            self.abouts[chat] = time.time(), r
        return r

    def seen(self, chat, upto):
        async def go():
            row = self.rows.get(int(chat))
            if not row or not upto:
                raise tg.No('gone')
            await self.client.send_read_acknowledge(await self.peer(chat), max_id=upto)
            if upto >= row['top']:              # Telegram does not tell this to the one who did it
                row['unread'] = 0
                self.store.chat({'id': chat, 'unread': 0})
            else:
                self.refresh()
        self.ask(go())

    async def sent(self, chat, m):
        await self.came(m)
        return m.id

    def send(self, chat, text, reply):
        async def go():
            return await self.sent(chat, await self.client.send_message(await self.peer(chat), text, reply_to=reply or None))
        return self.ask(go(), None)

    def send_file(self, chat, body, name, reply):
        async def go():
            f = io.BytesIO(body)
            f.name = name
            return await self.sent(chat, await self.client.send_file(await self.peer(chat), f, force_document=True, reply_to=reply or None))
        return self.ask(go(), None)

    async def media(self, chat, i):
        """asked anew each time: Telegram's leave to load it does not last"""
        m = (await self.fetch(chat, [i])).get(i)
        m = getattr(m, 'media', None)
        if getattr(m, 'ttl_seconds', None):
            raise tg.No('no')
        p, d = getattr(m, 'photo', None), getattr(m, 'document', None)
        if not isinstance(p, types.Photo) and not isinstance(d, types.Document):
            raise tg.No('gone')
        return m, p if isinstance(p, types.Photo) else None, d

    def photo(self, chat, i, big):
        async def go():
            m, p, d = await self.media(chat, i)
            if not p and d.mime_type == 'image/webp' and d.size < 1 << 20:        # a sticker that stands still
                b = await self.client.download_media(m, bytes)
            else:
                ss = [s for s in (p.sizes if p else d.thumbs or []) if isinstance(s, (types.PhotoSize, types.PhotoSizeProgressive))]
                if not ss:
                    raise tg.No('gone')
                want = 1280 if big else 480
                ss.sort(key=lambda s: max(s.w, s.h))
                b = await self.client.download_media(m, bytes, thumb=next((s for s in ss if max(s.w, s.h) >= want), ss[-1]).type)
            if not b:
                raise tg.No('gone')
            return b
        return self.ask(go(), LONG)

    def file(self, chat, i):
        async def go():
            m, p, d = await self.media(chat, i)
            if p:
                raise tg.No('gone')
            return d
        d = self.ask(go())

        def pieces():
            it, left = self.client.iter_download(d, request_size=256 << 10, file_size=d.size), d.size

            async def piece():
                try:
                    return await it.__anext__()
                except StopAsyncIteration:
                    return b''
            try:
                while left > 0:
                    b = bytes(self.ask(piece(), LONG))
                    if not b:
                        return
                    yield b[:left]
                    left -= len(b)
            finally:
                try:
                    self.ask(it.close())
                except tg.No:
                    pass
        return d.size, pieces()
