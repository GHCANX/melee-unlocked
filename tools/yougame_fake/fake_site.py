"""A local stand-in for YouGame's site and rooms, for the launcher bridge's end-to-end run.

Routes (the ones the launcher calls, see port/app/launcher_yougame.cpp):
  POST /auth/v1/token?grant_type=password|refresh_token   sign-in
  GET  /api/multiplayer/code                               the player's connect code
  GET  /api/multiplayer/rank                               a fixed standing
  POST /api/multiplayer/ticket                             pairs two players into one room
  GET  /api/native/builds                                  the builds allowed (--allowed VERSION:EXE:GAME ...)
  GET  /room/<code>?ticket=...  (WebSocket)                welcome, join, and relays {t:"msg"} by "to"
  GET  /api/friends/live?slug=melee-unlocked              active streams from other fixture accounts
  GET  /watch/<code>?ticket=... (WebSocket)                read-only backlog and live replay stream
  GET  /oauth/game-client, POST /oauth/device_authorization, /oauth/token, /oauth/revoke
                                                           the launcher's sign-in by code (--device approve|deny)
  GET  /api/games/melee-unlocked/social?part=counts|rooms|players|friends   the lobby's lists (fixture players)
A private room whose ticket carries a friends-lobby-1 key also runs the Friends lobby (fake_lobby.py); its
seats follow --lobby-seats (six, four, refuse) when the ticket asks for six.
Every request is logged as one JSON line to --log. Nothing here talks to YouGame.

    py -3.12 tools/yougame_fake/fake_site.py --port 0 --log fake.jsonl --portfile fake.port
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import base64
from datetime import datetime, timezone
import hashlib
import json
import os
import random
import re
import secrets
import socket
import socketserver
import struct
import threading
import time
import sys
from urllib.parse import urlsplit, parse_qs

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # run with -I: fake_lobby.py beside this file
import fake_lobby  # noqa: E402

GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11'
WATCH_SLUG = 'melee-unlocked'
WATCH_ROOM = re.compile(r'[a-zA-Z0-9_-]{1,32}')
WATCH_BYTES = 8 * 1024 * 1024


# A room roster's names by player (tests that sign in as named players set it: YouGame's roster carries the player's
# name, not their connection id).
ROSTER_NAMES = {}
# Rooms with a lobby code (YouGame's room.settings({ pass })): a socket without it, or with another, is refused as
# locked, the way YouGame refuses a link-joiner (tests set it).
ROOM_PASSWORDS = {}


def player_of(cid):
    return cid[2:].split('~')[0] if cid.startswith('c-') else cid


def watch_units(data):
    """Return segment-header and native arena-end flags. Publisher sends whole YGRS/YGRC units."""
    first = end = False
    at = 0
    while at < len(data):
        magic = data[at:at + 4]
        if magic == b'YGRS' and at == 0 and len(data) >= 12:
            version, length = struct.unpack_from('<II', data, 4)
            at = 12 + length
            if version != 1 or at > len(data) or json.loads(data[12:at]).get('format') != 'file':
                raise ValueError('invalid stream header')
            first = True
        elif magic == b'YGRC' and len(data) - at >= 32:
            stop = at + 32 + struct.unpack_from('<I', data, at + 20)[0]
            at += 32
            if stop > len(data):
                raise ValueError('short stream chunk')
            while at < stop:
                if stop - at < 4:
                    raise ValueError('short feed length')
                length = struct.unpack_from('<I', data, at)[0]
                at += 4
                if length < 5 or at + length > stop:
                    raise ValueError('invalid feed length')
                end |= data[at] == 3   # arena_feed::kEnd, followed by the four-byte game tag
                at += length
        else:
            raise ValueError('invalid stream framing')
    return first, end


class WatchStream:
    """A fixture's one live segment. State.lock orders publishers, tickets, and backlog subscription."""
    def __init__(self, publisher, user):
        self.publisher, self.user = publisher, user
        self.started = datetime.now(timezone.utc).isoformat()
        self.backlog, self.watchers = [], set()
        self.size, self.ended = 0, False

    def emit(self, frame):
        for watcher in self.watchers:
            watcher.send(frame)

    def finish(self):
        if not self.ended:
            self.ended = True
            self.emit({'t': 'end'})
            self.watchers.clear()


class State:
    def __init__(self, log_path):
        self.lock = threading.Lock()
        self.log_file = open(log_path, 'a', buffering=1, encoding='utf-8') if log_path else None
        self.users = {}          # access token -> user
        self.waiting = {}        # pairing key -> (room code, first user id)
        self.rooms = {}          # code -> {'conns': [Conn], 'size': 2}
        self.next_room = 1
        self.allowed = None      # /api/native/builds: None answers 404 (YouGame said nothing)
        self.lobby_seats = 'four'   # how a six-seat ask is answered (fake_lobby.py)
        self.lobby_squad = 'off'    # opt in to an isolated Squad fixture, never on by default
        self.queue_tickets = {}  # Doubles: a home's queue ticket -> {user, home, generation, ...}
        self.watch_tickets = {}  # short-lived one-use fixture ticket -> (expiry, code, user, stream)
        self.dqueue = []         # Doubles: the searching homes' queue sockets, oldest first
        self.device = 'approve'  # the sign-in by code: approved on the second poll, or declined
        self.devices = {}        # device_code -> polls so far

    def log(self, **entry):
        entry['at'] = round(time.time(), 3)
        if self.log_file:
            self.log_file.write(json.dumps(entry) + '\n')

    def user_for(self, headers):
        auth = headers.get('authorization', '')
        token = auth[7:] if auth.startswith('Bearer ') else ''
        with self.lock:
            return self.users.get(token)

    def live_for(self, room, user):
        # All signed-in fixture accounts are mutual friends. Fighters may not watch their own match.
        stream = room.get('stream')
        if (stream and not stream.ended and not any(player_of(c.id) == user['id'] for c in room['conns'])):
            return stream
        return None


STATE = None


class Conn:
    def __init__(self, sock, cid):
        self.sock, self.id, self.lock = sock, cid, threading.Lock()

    def send(self, obj):
        data = json.dumps(obj).encode()
        head = bytes([0x81])
        n = len(data)
        head += bytes([n]) if n < 126 else bytes([126]) + struct.pack('>H', n) if n < 65536 else bytes([127]) + struct.pack('>Q', n)
        with self.lock:
            try:
                self.sock.sendall(head + data)
            except OSError:
                pass


def read_frame(sock):
    def need(n):
        b = b''
        while len(b) < n:
            c = sock.recv(n - len(b))
            if not c:
                raise ConnectionError
            b += c
        return b
    h = need(2)
    op, ln = h[0] & 0x0F, h[1] & 0x7F
    if ln == 126:
        ln = struct.unpack('>H', need(2))[0]
    elif ln == 127:
        ln = struct.unpack('>Q', need(8))[0]
    mask = need(4) if h[1] & 0x80 else b'\0\0\0\0'
    data = bytes(b ^ mask[i % 4] for i, b in enumerate(need(ln)))
    return op, data


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        sock = self.request
        sock.settimeout(60)
        buf = b''
        while b'\r\n\r\n' not in buf:
            c = sock.recv(65536)
            if not c:
                return
            buf += c
        head, _, rest = buf.partition(b'\r\n\r\n')
        lines = head.decode('latin-1').split('\r\n')
        method, target, _ = lines[0].split(' ', 2)
        headers = {}
        for l in lines[1:]:
            k, _, v = l.partition(':')
            headers[k.strip().lower()] = v.strip()
        length = int(headers.get('content-length', '0') or 0)
        while len(rest) < length:
            rest += sock.recv(65536)
        body = rest[:length].decode('utf-8', 'replace')
        url = urlsplit(target)
        query = {k: v[0] for k, v in parse_qs(url.query).items()}
        if headers.get('upgrade', '').lower() == 'websocket':
            return self.websocket(sock, url.path, query, headers)
        status, answer = self.route(method, url.path, query, headers, body)
        out = json.dumps(answer).encode()
        sock.sendall(f'HTTP/1.1 {status} X\r\nContent-Type: application/json\r\nContent-Length: {len(out)}\r\n'
                     f'Connection: close\r\n\r\n'.encode() + out)

    def route(self, method, path, query, headers, body):
        s = STATE
        if path == '/auth/v1/token':
            q = json.loads(body or '{}')
            s.log(route='token', grant=query.get('grant_type'), apikey=bool(headers.get('apikey')))
            with s.lock:
                if query.get('grant_type') == 'password':
                    email = q.get('email', '')
                    if q.get('password') != 'pw':
                        return 400, {'error': 'invalid_grant', 'error_description': 'Invalid login credentials'}
                    tag = email.split('@')[0].upper()[:4] or 'USER'
                    user = {'id': 'user-' + email, 'email': email, 'code': f'{tag}#{len(s.users) + 1}', 'name': email.split('@')[0].title()}
                else:
                    old = next((u for t, u in s.users.items() if u.get('refresh') == q.get('refresh_token')), None)
                    if not old:
                        return 400, {'error': 'invalid_grant'}
                    user = old
                access, refresh = 'acc-' + hashlib.sha1(str(time.time()).encode() + user['id'].encode()).hexdigest()[:16], 'ref-' + user['id'] + str(time.time())
                user = dict(user, refresh=refresh)
                s.users[access] = user
            return 200, {'access_token': access, 'refresh_token': refresh, 'expires_in': 3600, 'token_type': 'bearer',
                         'user': {'id': user['id'], 'email': user['email'], 'user_metadata': {'name': user['name']}}}
        if path == '/api/native/builds':
            s.log(route='builds')
            if s.allowed is None:
                return 404, {'error': 'Not found'}
            return 200, {'allowed': s.allowed}
        # The launcher's sign-in by code (OAuth device flow, form bodies), and the lobby's lists.
        form = {}
        if body and 'application/x-www-form-urlencoded' in headers.get('content-type', ''):
            form = {k: v[0] for k, v in parse_qs(body.decode() if isinstance(body, bytes) else body).items()}
        if path == '/oauth/game-client':
            s.log(route='game-client', game=query.get('game'))
            return 200, {'client_id': 'fake-client'}
        if path == '/oauth/device_authorization' and method == 'POST':
            code = 'dev-' + secrets.token_hex(8)
            with s.lock:
                s.devices[code] = 0
            s.log(route='device-start', client=form.get('client_id'), scope=form.get('scope'))
            return 200, {'device_code': code, 'user_code': 'FAKE-CODE', 'interval': 1, 'expires_in': 120,
                         'verification_uri': 'https://yougame.example/link',
                         'verification_uri_complete': 'https://yougame.example/link?code=FAKE-CODE'}
        if path == '/oauth/token' and method == 'POST' and form.get('grant_type') in (
                'urn:ietf:params:oauth:grant-type:device_code', 'refresh_token'):
            with s.lock:
                if form['grant_type'] == 'refresh_token':
                    user = next((u for u in s.users.values() if u.get('refresh') == form.get('refresh_token')), None)
                    s.log(route='device-refresh', ok=bool(user))
                    if not user:
                        return 400, {'error': 'invalid_grant'}
                else:
                    dc = form.get('device_code', '')
                    if dc not in s.devices:
                        return 400, {'error': 'expired_token'}
                    s.devices[dc] += 1
                    s.log(route='device-poll', polls=s.devices[dc], answer=s.device)
                    if s.device == 'deny':
                        return 400, {'error': 'access_denied'}
                    if s.devices[dc] < 2:
                        return 400, {'error': 'authorization_pending'}
                    del s.devices[dc]
                    user = {'id': 'user-linux', 'email': 'linux@fake.test', 'code': 'LINUXTESTER', 'name': 'Linux Tester'}
                access = 'acc-' + secrets.token_hex(8)
                refresh = 'ref-' + secrets.token_hex(8)
                user = dict(user, refresh=refresh)
                s.users = {t: u for t, u in s.users.items() if u.get('id') != user['id']}
                s.users[access] = user
            return 200, {'access_token': access, 'refresh_token': refresh, 'expires_in': 3600, 'token_type': 'bearer'}
        if path == '/oauth/revoke':
            with s.lock:
                s.users = {t: u for t, u in s.users.items() if u.get('refresh') != form.get('token')}
            s.log(route='device-revoke')
            return 200, {}
        if path == '/api/games/melee-unlocked/social' and query.get('part') in ('counts', 'rooms'):
            s.log(route='social', part=query.get('part'), user=bool(s.user_for(headers)))
            if query.get('part') == 'counts':
                return 200, {'online': 3, 'inMatch': 1, 'inRooms': 1,
                             'waiting': {'singles:unranked': 1, 'singles:ranked': 0, 'teams:unranked': 0},
                             'playing': {'singles:ranked': 2}}
            return 200, {'rooms': [{'code': 'FAKEROOM1', 'mode': 'ffa', 'players': 1, 'size': 4,
                                    'name': 'Fixture room', 'host': 'Kirbo' if s.user_for(headers) else None,
                                    'rules': 'Standard'}]}
        user = s.user_for(headers)
        cookie_ok = any(c.strip().startswith('sb-') for c in headers.get('cookie', '').split(';'))
        if not user:
            s.log(route=path, refused='signed out')
            return 401, {'error': 'Sign in first', 'code': 'signed_out'}
        if path == '/api/multiplayer/code':
            s.log(route='code', user=user['id'], cookie=cookie_ok)
            return 200, {'code': user['code']}
        if path == '/api/multiplayer/rank':
            s.log(route='rank', user=user['id'], mode=query.get('mode'))
            # YouGame's shape (runtime/hle/yougame_ranked.h, launcher_yglobby parse_rank): the standing is an object.
            standing = {'placed': True, 'rating': 1612, 'matches': 12, 'label': 'Gold', 'tier': 'gold'}
            return 200, {'player': user['code'], 'rank': standing, 'rating': 1612, 'wins': 7,
                         'me': dict(standing, name=user['name'], rank=standing, rating=1612, wins=7)}
        if path == '/api/games/melee-unlocked/social' and query.get('part') == 'players':
            s.log(route='social', part='players', user=user['id'])
            return 200, {'players': [
                {'username': user['code'], 'name': user['name'], 'friend': 'you', 'status': 'online'},
                {'username': 'kirbo', 'name': 'Kirbo', 'friend': 'friends', 'status': 'in_match', 'rating': 1740,
                 'label': 'Akaneia 1.0.1'},
                {'username': 'sandy', 'name': 'Sandy', 'friend': 'none', 'status': 'online', 'rating': 1420}]}
        if path == '/api/games/melee-unlocked/social' and query.get('part') == 'friends':
            s.log(route='social', part='friends', user=user['id'])
            return 200, {'friends': [
                {'username': 'kirbo', 'name': 'Kirbo', 'friend': 'friends', 'online': True, 'rating': 1740},
                {'username': 'offlinepal', 'name': 'Offline Pal', 'friend': 'friends', 'online': False}]}
        if path == '/api/friends/live' and method == 'GET':
            matches = []
            if query.get('slug') == WATCH_SLUG:
                with s.lock:
                    for code, room in s.rooms.items():
                        stream = s.live_for(room, user)
                        if stream:
                            matches.append({'room': code, 'friend': {'name': stream.user['name'],
                                            'username': stream.user['email'].split('@')[0]},
                                            'players': len(room['conns']), 'mode': 'singles', 'startedAt': stream.started})
            matches.sort(key=lambda m: m['startedAt'], reverse=True)
            s.log(route='friends-live', user=user['id'], matches=len(matches))
            return 200, {'matches': matches[:20]}
        if path == '/api/multiplayer/ticket' and method == 'POST':
            q = json.loads(body or '{}')
            s.log(route='ticket', user=user['id'], body=q, cookie=cookie_ok, origin=headers.get('origin'))
            if 'watch' in q:
                code = q['watch']
                if q.get('slug') != WATCH_SLUG or not isinstance(code, str) or not WATCH_ROOM.fullmatch(code):
                    return 400, {'error': 'Invalid watch room', 'code': 'bad_watch'}
                with s.lock:
                    stream = s.live_for(s.rooms.get(code, {}), user)
                    if not stream:
                        return 403, {'error': 'No watchable match', 'code': 'no_match'}
                    now = time.monotonic()
                    s.watch_tickets = {k: v for k, v in s.watch_tickets.items() if v[0] > now}
                    ticket = secrets.token_urlsafe(24)
                    s.watch_tickets[ticket] = (now + 30, code, user['id'], stream)
                s.log(route='watch-ticket', room=code, user=user['id'])
                return 200, {'url': f"ws://{headers.get('host', '127.0.0.1')}", 'ticket': ticket, 'room': code,
                             'watch': f'/watch/{code}', 'player': {'id': user['id'], 'name': user['name']}, 'slug': WATCH_SLUG}
            lobby = q.get('lobby') or {}
            friends = q.get('queue') == 'private' and isinstance(q.get('room'), str) and \
                ('friends-lobby-1' in str(lobby.get('compatibility', '')) or 'friends-lobby-2' in str(lobby.get('compatibility', '')))
            doubles_home = q.get('queue') == 'private' and isinstance(q.get('room'), str) and \
                str(lobby.get('compatibility', '')).startswith('doubles-lobby-1:')
            if doubles_home:
                with s.lock:
                    room = s.rooms.setdefault(q['room'], {'conns': []})
                    if 'lobby' not in room:
                        room['lobby'] = fake_lobby.DoublesHome(s.log)
                        s.log(route='doubles-home', room=q['room'])
                host = headers.get('host', '127.0.0.1')
                return 200, {'url': f'ws://{host}', 'ticket': 'tk-' + user['id'], 'room': q['room'], 'queue': 'private',
                             'player': {'id': user['id']}, 'rank': 'Unranked'}
            if isinstance(q.get('party_room'), str) and str(lobby.get('compatibility', '')).startswith('doubles-lobby-1:'):
                # The home's search (friends::doubles_queue_ticket): a ticket for the queue socket, no room.
                with s.lock:
                    s.next_conn = getattr(s, 'next_conn', 0) + 1
                    tk = f"tk-{user['id']}~q{s.next_conn}"
                    s.queue_tickets[tk] = {'user': user['id'], 'home': q['party_room'], 'generation': q.get('partySearch'),
                                           'humans': (q.get('party') or {}).get('n', 1), 'local_partner': q.get('local_partner')}
                s.log(route='doubles-queue-ticket', user=user['id'], home=q['party_room'], party=q.get('party'),
                      local_partner=q.get('local_partner'), max_local=lobby.get('maxLocalPlayers'))
                host = headers.get('host', '127.0.0.1')
                return 200, {'url': f'ws://{host}', 'ticket': tk, 'queue': 'casual', 'player': {'id': user['id']}, 'rank': 'Unranked'}
            if friends:
                # a v2 ticket asks six by its players (the by-code join: no lobby.seats)
                asked = lobby.get('seats') == 6 or ('friends-lobby-2' in str(lobby.get('compatibility', '')) and q.get('players') == 6)
                if asked and s.lobby_seats == 'refuse':
                    s.log(route='ticket-refused', user=user['id'], why='lobby seats')
                    return 400, {'error': 'Invalid lobby', 'code': 'bad_lobby'}
                seats = 6 if asked and s.lobby_seats == 'six' else 4
                with s.lock:
                    room = s.rooms.setdefault(q['room'], {'conns': []})
                    if 'lobby' not in room:
                        room['lobby'] = fake_lobby.Lobby(seats, s.log, v2='friends-lobby-2' in str(lobby.get('compatibility', '')),
                                                        squad=s.lobby_squad)
                        s.log(route='lobby-room', room=q['room'], seats=seats, asked_six=asked, user=user['id'])
                host = headers.get('host', '127.0.0.1')
                return 200, {'url': f'ws://{host}', 'ticket': 'tk-' + user['id'], 'room': q['room'], 'queue': 'private',
                             'player': {'id': user['id']}, 'rank': 'Unranked'}
            if q.get('queue') == 'private' and isinstance(q.get('room'), str):
                # A room named by its code that is not a Friends lobby (the arena's room, a Lobby, a door): that
                # room itself. Each ticket opens its own connection (one player may hold a door and a lobby).
                with s.lock:
                    s.next_conn = getattr(s, 'next_conn', 0) + 1
                    serial = s.next_conn
                s.log(route='room-ticket', user=user['id'], room=q['room'], public=bool(q.get('public')))
                host = headers.get('host', '127.0.0.1')
                return 200, {'url': f'ws://{host}', 'ticket': f"tk-{user['id']}~{serial}", 'room': q['room'], 'queue': 'private',
                             'player': {'id': user['id']}, 'rank': 'Unranked'}
            with s.lock:
                if 'direct' in q:   # Direct: both name each other's code
                    me = user['code']
                    key = ('direct',) + tuple(sorted([me, q['direct']]))
                else:
                    key = ('queue', q.get('queue'), q.get('lobby', {}).get('compatibility'))
                if key in s.waiting and s.waiting[key][1] != user['id']:
                    code = s.waiting.pop(key)[0]
                else:
                    code = f'room{s.next_room}'
                    s.next_room += 1
                    s.waiting[key] = (code, user['id'])
            host = headers.get('host', '127.0.0.1')
            return 200, {'url': f'ws://{host}', 'ticket': 'tk-' + user['id'], 'room': code, 'queue': q.get('queue'),
                         'player': {'id': user['id']}, 'rank': 'Unranked'}
        return 404, {'error': 'Not found'}

    @staticmethod
    def ws_upgrade(sock, headers):
        key = headers.get('sec-websocket-key', '')
        accept = base64.b64encode(hashlib.sha1((key + GUID).encode()).digest()).decode()
        sock.sendall(('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                      f'Sec-WebSocket-Accept: {accept}\r\n\r\n').encode())
        # The client finishes its upgrade before the first frame arrives (WinHTTP refuses an upgrade
        # whose response already carries frame bytes).
        time.sleep(0.25)

    def watch_socket(self, sock, code, query, headers):
        s = STATE
        ticket = query.get('ticket', '')
        with s.lock:
            expiry, bound, uid, stream = s.watch_tickets.get(ticket, (0, None, None, None))
            if expiry > time.monotonic() and bound == code:
                del s.watch_tickets[ticket]
            else:
                sock.sendall(b'HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n')
                return
        self.ws_upgrade(sock, headers)
        watcher = Conn(sock, uid)
        with s.lock:
            for f in stream.backlog:
                watcher.send(f)
            if stream.ended:
                watcher.send({'t': 'end'})
            else:
                stream.watchers.add(watcher)
            s.log(route='watch-open', room=code, user=uid, backlog=len(stream.backlog))
        try:
            while True:
                op, data = read_frame(sock)
                if op != 1:
                    break
                m = json.loads(data)
                if m.get('t') != 'ping':
                    break
                watcher.send({'t': 'pong', 'at': m.get('at')})
        except (ConnectionError, OSError, ValueError, AttributeError):
            pass
        finally:
            with s.lock:
                stream.watchers.discard(watcher)
            s.log(route='watch-close', room=code, user=uid)

    def publish_watch(self, code, room, conn, message):
        s = STATE
        encoded = message.get('b')
        if not isinstance(encoded, str) or not 1 <= len(encoded) <= 44 * 1024:
            return
        try:
            data = base64.b64decode(encoded, validate=True)
            header, end = watch_units(data)
        except (ValueError, AttributeError):
            return
        with s.lock:
            if not room['conns'] or room['conns'][0] is not conn:
                return  # slot 0 publishes once, even when every fighter sends the same game
            old = room.get('stream')
            if header:
                user = next((u for u in s.users.values() if u['id'] == player_of(conn.id)), None)
                if user is None:
                    return
                if old and not old.ended:
                    old.emit({'t': 'reset'})
                    old.backlog.clear()
                    old.size = 0
                else:
                    room['stream'] = WatchStream(conn, user)
                s.log(route='watch-header', room=code, publisher=conn.id,
                      squad=b'match.musquad1' in data)
            stream = room.get('stream')
            if not stream or stream.ended or stream.publisher is not conn:
                conn.send({'t': 'rs_header'})
                return
            if stream.size + len(data) > WATCH_BYTES:
                stream.finish()
                s.log(route='watch-end', room=code, reason='backlog-limit')
                return
            f = {'t': 'rs', 'b': encoded}
            stream.size += len(data)
            stream.backlog.append(f)
            stream.emit(f)
            if end:
                stream.finish()
                s.log(route='watch-end', room=code, reason='arena-end', chunks=len(stream.backlog))

    def websocket(self, sock, path, query, headers):
        s = STATE
        code = path.rsplit('/', 1)[-1]
        if path.startswith('/watch/'):
            return self.watch_socket(sock, code, query, headers)
        if code in getattr(s, 'stale_homes', ()):   # a room set up for another key (12-07)
            body = json.dumps({'error': 'This room uses a different lobby protocol or configuration', 'code': 'lobby_mismatch'}).encode()
            sock.sendall(b'HTTP/1.1 403 Forbidden\r\nContent-Type: application/json\r\nContent-Length: ' + str(len(body)).encode() + b'\r\nConnection: close\r\n\r\n' + body)
            s.log(route='room-refused', room=code, why='lobby_mismatch')
            return
        want = ROOM_PASSWORDS.get(code)
        if want is not None and query.get('pass', '') != want:
            body = json.dumps({'error': 'This room is locked: it needs its lobby code', 'code': 'locked'}).encode()
            sock.sendall(b'HTTP/1.1 403 Forbidden\r\nContent-Type: application/json\r\nContent-Length: ' + str(len(body)).encode() + b'\r\nConnection: close\r\n\r\n' + body)
            s.log(route='room-refused', room=code, why='locked', had_pass=bool(query.get('pass')))
            return
        self.ws_upgrade(sock, headers)
        ticket = query.get('ticket', '')
        conn = Conn(sock, ticket.replace('tk-', 'c-'))
        if code == 'match':
            return doubles_queue(sock, conn, ticket)
        with s.lock:
            room = s.rooms.setdefault(code, {'conns': []})
            room['conns'] = [c for c in room['conns'] if c.id != conn.id] + [conn]
            conns = list(room['conns'])
        s.log(route='room-open', room=code, conn=conn.id, seats=len(conns))

        lobby = room.get('lobby')

        def roster(cs):
            if lobby:
                return [{'id': c.id, 'connectionId': c.id, 'slot': i, 'localIndex': 0, 'user': c.id, 'hn': True, 'name': c.id}
                        for i, c in enumerate(cs)]
            return [{'id': player_of(c.id), 'connectionId': c.id, 'slot': i, 'localIndex': 0, 'user': player_of(c.id), 'hn': True,
                     'name': ROSTER_NAMES.get(player_of(c.id), player_of(c.id).replace('user-', '').split('@')[0])} for i, c in enumerate(cs)]
        with s.lock:
            if not room.get('host') or room['host'] not in [c.id for c in room['conns']]:
                room['host'] = conns[0].id   # the room's host: the first one in, then the next (Rooms moves it on)

        def everyone(frames):
            if not frames: return
            with s.lock:
                cs = list(s.rooms[code]['conns'])
            for f in frames if isinstance(frames, list) else [frames]:
                for c in cs:
                    c.send(f)
        welcome = {'t': 'welcome', 'me': conn.id, 'room': {'code': code}, 'participants': roster(conns), 'revision': len(conns),
                   'host': room.get('host')}
        setup = None
        if lobby:
            with s.lock:
                seated = lobby.join(conn.id, conn.id.replace('c-user-', '').split('@')[0][:15])
                if lobby.state() is not None: welcome['muLobby'] = lobby.state()
                if isinstance(lobby, fake_lobby.DoublesHome): welcome['party'] = lobby.party()
                if isinstance(lobby, fake_lobby.DoublesMatch): setup = lobby.ready_setup()
            s.log(route='lobby-join', room=code, conn=conn.id, seated=seated, seats=lobby.size)
        conn.send(welcome)
        for other in conns:
            if other is not conn:
                other.send({'t': 'join', 'participants': roster(conns), 'revision': len(conns)})
                if 'muLobby' in welcome: other.send(welcome['muLobby'])
        if setup: everyone(setup)
        sock.settimeout(None)
        try:
            while True:
                op, data = read_frame(sock)
                if op == 8:
                    break
                if op == 9:
                    continue
                if op != 1:
                    continue
                m = json.loads(data.decode('utf-8', 'replace'))
                t = m.get('t')
                if t == 'rs':
                    self.publish_watch(code, room, conn, m)
                    continue
                if lobby and t in ('yg.mu.lobby', 'finish', 'end-session'):
                    with s.lock:
                        if conn not in room['conns']: break   # a same-account replacement owns this seat now
                        if t == 'yg.mu.lobby':
                            mine, out = lobby.frame(conn.id, m)
                        else:
                            mine, out = [], (lobby.finish if t == 'finish' else lobby.end_session)(conn.id, m)
                    for f in mine:
                        conn.send(f)
                    everyone(out)
                    if out and isinstance(lobby, fake_lobby.DoublesMatch):
                        for home_code in lobby.home_codes: home_broadcast(home_code)
                    continue
                if lobby and t == 'leave':
                    with s.lock:
                        if conn not in room['conns']: break
                        lobby.leave(conn.id)
                        out = lobby.state()
                    everyone(out)
                    continue
                if t == 'msg':
                    with s.lock:
                        if conn not in room['conns']: break
                        to = m.get('to')
                        targets = [c for c in s.rooms[code]['conns'] if (c.id == to if to else c is not conn)]
                    for c in targets:
                        c.send({'t': 'msg', 'from': conn.id, 'd': m.get('d')})
                    if (m.get('d') or {}).get('kind') == 'mu-cand':
                        s.log(route='room-cand', room=code, conn=conn.id, compat=m['d'].get('compat'))
                    if (m.get('d') or {}).get('kind') == 'mu-chat':
                        s.log(route='room-chat', room=code, conn=conn.id, to=len(targets))
                    if (m.get('d') or {}).get('kind') == 'mu-rules-x':
                        s.log(route='room-rules-x', room=code, conn=conn.id, x=m['d'].get('x'), to=len(targets))
                elif t != 'ping':
                    s.log(route='room-msg', room=code, conn=conn.id, t=t)
        except (ConnectionError, OSError, ValueError):
            pass
        s.log(route='room-close', room=code, conn=conn.id)
        with s.lock:
            stream = room.get('stream')
            if stream and not stream.ended and stream.publisher is conn:
                stream.finish()
                s.log(route='watch-end', room=code, reason='publisher-left')
        if not lobby:
            with s.lock:
                r = s.rooms.get(code, {'conns': []})
                r['conns'] = [c for c in r['conns'] if c is not conn]
                left = list(r['conns'])
                if r.get('host') == conn.id:
                    r['host'] = left[0].id if left else None
                frame = {'t': 'leave', 'player': conn.id, 'participants': roster(left), 'players': roster(left),
                         'host': r.get('host'), 'reason': 'left'}
            for c in left:
                c.send(frame)
            if frame['host'] and frame['host'] != room.get('host_said'):
                room['host_said'] = frame['host']
                for c in left:
                    c.send({'t': 'host', 'host': frame['host']})
        if lobby:
            with s.lock:
                s.rooms[code]['conns'] = [c for c in s.rooms[code]['conns'] if c is not conn]
                # The replacement uses the same connection id. Only the final transport closing
                # should unseat it, clear its ready data, or move host ownership to another player.
                if not any(c.id == conn.id for c in s.rooms[code]['conns']):
                    lobby.leave(conn.id)
                out = lobby.state()
            everyone(out)


def home_broadcast(code):
    """The home's state and party to everyone in it (a placement, a finish)."""
    s = STATE
    with s.lock:
        room = s.rooms.get(code) or {}
        home = room.get('lobby')
        cs = list(room.get('conns', []))
        frames = [home.state(), home.lobby_frame()] if isinstance(home, fake_lobby.DoublesHome) else []
    for f in frames:
        for c in cs: c.send(f)


def doubles_place():
    """Searching homes placed four seats at a time: two homes of two, or one of two and two of one, or four of
    one; each home of two (a friend, a CPU or a second controller) is one team. Called under the lock."""
    s = STATE
    entries = [e for e in s.dqueue if isinstance(s.rooms.get(e['home'], {}).get('lobby'), fake_lobby.DoublesHome)]
    size = {id(e): len(s.rooms[e['home']]['lobby'].seats_used()) for e in entries}
    # A home of two friends on two PCs searches with one ticket each (party n 2): it is one team once both are in.
    # Each such home is represented by its first ticket; the second rides along (party_extra).
    party_extra, firsts, seen = {}, [], {}
    for e in entries:
        humans = len([x for x in s.rooms[e['home']]['lobby'].seats if x['kind'] == 'human'])
        if humans == 2 and size[id(e)] == 2:
            if e['home'] in seen: party_extra[id(seen[e['home']])] = e
            else: seen[e['home']] = e; firsts.append(e)
        else:
            firsts.append(e)
    entries = [e for e in firsts if not (e['home'] in seen and seen[e['home']] is e and id(e) not in party_extra)]
    pairs = [e for e in entries if size[id(e)] == 2]
    solos = [e for e in entries if size[id(e)] == 1]
    if len(pairs) >= 2: teams = [[pairs[0]], [pairs[1]]]
    elif len(pairs) == 1 and len(solos) >= 2: teams = [[pairs[0]], solos[:2]]
    elif len(solos) >= 4: teams = [solos[:2], solos[2:4]]
    else: return None
    teams = [[x for e in t for x in ([e, party_extra[id(e)]] if id(e) in party_extra else [e])] for t in teams]
    s.next_room += 1
    code = f'dbl{s.next_room}'
    match_id = f'doubles-{random.randrange(1 << 30):08x}'
    conn_of = {e['owner']: e['match_conn'] for t in teams for e in t}
    extras = {id(x) for x in party_extra.values()}   # a friend pair's second ticket: its home is in once
    setup = fake_lobby.doubles_setup(match_id, [[(s.rooms[e['home']]['lobby'], e['owner']) for e in t if id(e) not in extras] for t in teams], conn_of)
    homes = [s.rooms[e['home']]['lobby'] for t in teams for e in t if id(e) not in extras]
    match = fake_lobby.DoublesMatch(code, setup, [e['match_conn'] for t in teams for e in t], homes, s.log)
    match.home_codes = list(dict.fromkeys(e['home'] for t in teams for e in t))
    s.rooms[code] = {'conns': [], 'lobby': match}
    placed = [e for t in teams for e in t]
    s.dqueue = [e for e in s.dqueue if e not in placed]
    for h in homes:
        h.searching = False; h.generation = None; h.playing = True; h.rev += 1
    s.log(route='doubles-placed', room=code, match=match_id,
          teams=[[{'home': e['home'], 'seats': size[id(e)], 'conn': e['match_conn']} for e in t] for t in teams])
    return code, placed


def doubles_queue(sock, conn, ticket):
    """One home's search socket: searching until placed (matched {room}), a cancel, or the socket's close."""
    s = STATE
    with s.lock:
        info = s.queue_tickets.get(ticket)
    if not info:
        conn.send({'t': 'search-error', 'code': 'bad_ticket'}); return
    entry = {'conn': conn, 'user': info['user'], 'home': info['home'], 'owner': 'c-' + info['user'],
             'match_conn': conn.id, 'generation': info['generation']}
    with s.lock:
        s.dqueue.append(entry)
        waiting = len(s.dqueue)
        placed = doubles_place()
    s.log(route='doubles-queue-open', conn=conn.id, home=info['home'], waiting=waiting)
    conn.send({'t': 'searching', 'waiting': waiting})
    if placed:
        code, entries = placed
        for e in entries: e['conn'].send({'t': 'matched', 'room': code})
        for e in entries: home_broadcast(e['home'])
    sock.settimeout(None)
    try:
        while True:
            op, data = read_frame(sock)
            if op == 8: break
            if op != 1: continue
            m = json.loads(data.decode('utf-8', 'replace'))
            if m.get('t') == 'cancel':
                with s.lock: s.dqueue = [e for e in s.dqueue if e is not entry]
                s.log(route='doubles-queue-cancel', conn=conn.id)
    except (ConnectionError, OSError, ValueError):
        pass
    with s.lock: s.dqueue = [e for e in s.dqueue if e is not entry]
    s.log(route='doubles-queue-close', conn=conn.id)


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    global STATE
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--port', type=int, default=0)
    ap.add_argument('--log', default='')
    ap.add_argument('--portfile', default='')
    ap.add_argument('--allowed', nargs='*', help='VERSION:EXE_SHA256:GAME_SHA256 entries for /api/native/builds')
    ap.add_argument('--lobby-seats', choices=['six', 'four', 'refuse'], default='four',
                    help='a Friends room ticket asking for six seats: grant six, keep four, or refuse the ticket')
    ap.add_argument('--lobby-squad', choices=['off', 'empty', 'prefill'], default=os.environ.get('FAKE_LOBBY_SQUAD', 'off'),
                    help='opt-in Squad fixture: empty delivers real lineup operations, prefill seeds two 4-pick lineups')
    ap.add_argument('--device', choices=['approve', 'deny'], default='approve',
                    help='the sign-in by code: approved on the second poll, or declined')
    ap.add_argument('--stale-homes', default='',
                    help='comma list of room codes YouGame keeps set up for another lobby key: opening one answers 403 lobby_mismatch')
    a = ap.parse_args()
    STATE = State(a.log)
    STATE.lobby_seats = a.lobby_seats
    STATE.lobby_squad = a.lobby_squad
    STATE.device = a.device
    STATE.stale_homes = set(x for x in a.stale_homes.split(',') if x)
    if a.allowed is not None:
        STATE.allowed = [dict(zip(('version', 'exe_sha256', 'game_sha256'), x.split(':'))) for x in a.allowed]
    srv = Server(('127.0.0.1', a.port), Handler)
    if a.portfile:
        with open(a.portfile, 'w') as f:
            f.write(str(srv.server_address[1]))
    srv.serve_forever()


if __name__ == '__main__':
    main()
