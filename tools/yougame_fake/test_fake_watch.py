"""Watch contract over loopback only. Pass a finalized local .slp for real event data."""
import base64
from contextlib import ExitStack
import json
import os
from pathlib import Path
import socket
import struct
import sys
import threading
import time
import unittest
from urllib.parse import urlsplit

import fake_bridge
import fake_site


SLP = Path(sys.argv.pop()) if len(sys.argv) > 1 and sys.argv[-1].endswith('.slp') else None


def feed_messages():
    start, end = bytes(0x2F8), bytes((2, 255, 0, 1, 255, 255))
    frames = {i: b'\x3a' + struct.pack('>iII', i, 0, 0) for i in (-123, -122)}
    if SLP:
        replay = SLP.read_bytes()
        at = replay.index(b'raw[$U#l') + 8
        length = struct.unpack_from('>I', replay, at)[0]
        raw = replay[at + 4:at + 4 + length]
        assert raw[0] == 0x35 and length
        sizes = dict(struct.iter_unpack('>BH', raw[2:raw[1] + 1]))
        assert [sizes[c] for c in (0x3A, 0x37, 0x38, 0x39)] == [12, 66, 92, 6]
        frames, start, end = {}, None, None
        at = raw[1] + 1
        while at < len(raw):
            c = raw[at]
            event = raw[at:at + 1 + sizes[c]]
            at += len(event)
            if c == 0x36:
                start = event[1:]
            elif c == 0x39:
                end = event[1:]
            elif c in (0x3A, 0x37, 0x38):
                i = struct.unpack_from('>i', event, 1)[0]
                if -123 <= i <= -122:
                    if c == 0x3A:
                        frames[i] = b''
                    frames[i] += event
        assert start and end and set(frames) == {-123, -122}
        assert all(events[0] == 0x3A and len(events) > 13 for events in frames.values())
    tag = 2166136261
    for b in start[:0x1A0]:
        tag = ((tag ^ b) * 16777619) & 0xffffffff

    def arena(kind, payload):
        return struct.pack('>BI', kind, tag or 1) + payload

    return (arena(1, struct.pack('>BHHH', 2, 66, 92, len(start)) + start),
            *(arena(2, struct.pack('>iH', i, len(frames[i])) + frames[i]) for i in sorted(frames)),
            arena(3, bytes((len(end),)) + end))


def chunk(piece, *messages):
    payload = b''.join(struct.pack('<I', len(m)) + m for m in messages)
    return struct.pack('<4s5I8x', b'YGRC', piece, 1, 0, 0, len(payload)) + payload


def frame(data):
    return {'t': 'rs', 'b': base64.b64encode(data).decode()}


def send(sock, obj):
    data = json.dumps(obj).encode()
    mask = os.urandom(4)
    length = bytes([0x80 | len(data)]) if len(data) < 126 else b'\xfe' + struct.pack('>H', len(data))
    sock.sendall(b'\x81' + length + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))


def receive(sock):
    op, data = fake_site.read_frame(sock)
    assert op == 1
    return json.loads(data)


class WatchTest(unittest.TestCase):
    def test_discover_open_publish_and_end(self):
        self.check_discover_open_publish_and_end(b'match.mufeed2')

    def test_squad_stream_keeps_the_same_ticket_permissions(self):
        self.check_discover_open_publish_and_end(b'match.musquad1')

    def check_discover_open_publish_and_end(self, stream_name):
        fake_site.STATE = fake_site.State(None)
        with ExitStack() as resources:
            server = resources.enter_context(fake_site.Server(('127.0.0.1', 0), fake_site.Handler))
            threading.Thread(target=server.serve_forever, daemon=True).start()
            resources.callback(server.shutdown)
            site = f'http://127.0.0.1:{server.server_address[1]}'
            host, fighter, friend = [fake_bridge.Player(site, n + '@example.test') for n in ('host', 'fighter', 'friend')]
            bridge = fake_bridge.serve(friend)
            code = 'test-friends-watch'

            def call(q):
                status, result = fake_bridge.site_call(bridge, 'POST', '/sdk', q, friend.token)
                self.assertEqual(status, 200)
                return result

            def ws(url, path, ticket, status=101):
                addr = urlsplit(url)
                sock = resources.enter_context(socket.create_connection((addr.hostname, addr.port), timeout=4))
                key = base64.b64encode(os.urandom(16)).decode()
                sock.sendall(f'GET {path}?ticket={ticket} HTTP/1.1\r\nHost: {addr.netloc}\r\nUpgrade: websocket\r\n'
                             f'Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {key}\r\n\r\n'.encode())
                response = b''
                while b'\r\n\r\n' not in response:
                    b = sock.recv(1)
                    self.assertTrue(b, 'socket closed during handshake')
                    response += b
                self.assertEqual(int(response.split(b' ', 2)[1]), status)
                return sock

            def room(p):
                t = p.answer({'type': 'mpFriend', 'hold': True, 'players': 4, 'room': code,
                              'compatibility': 'friends-lobby-2:watch-test'})['result']
                sock = ws(t['url'], '/room/' + code, t['ticket'])
                self.assertEqual(receive(sock)['t'], 'welcome')
                return sock

            host_socket, fighter_socket = room(host), room(fighter)
            self.assertEqual(receive(host_socket)['t'], 'join')
            self.assertEqual(call({'type': 'friendsLive'})['result']['matches'], [])
            self.assertEqual(fake_bridge.site_call(site, 'GET', '/api/friends/live?slug=melee-unlocked')[0], 401)
            start, first, second, end = feed_messages()
            spec = b'{"format":"file","name":"' + stream_name + b'","first_frame":0}'
            header = struct.pack('<4sII', b'YGRS', 1, len(spec)) + spec
            backlog = frame(header + chunk(0, start, first))
            send(host_socket, backlog)
            for _ in range(50):
                matches = call({'type': 'friendsLive'})['result']['matches']
                if matches:
                    break
                time.sleep(.02)
            self.assertEqual(len(matches), 1)
            self.assertEqual(matches[0]['friend'], {'name': 'Host', 'username': 'host'})
            self.assertEqual(matches[0]['room'], code)
            self.assertEqual(matches[0]['players'], 2)
            request = {'type': 'liveWatch', 'room': code}
            self.assertEqual(host.answer(request)['code'], 'no_match')
            self.assertEqual(fighter.answer(request)['code'], 'no_match')
            t = call(request)['result']
            self.assertEqual(t['watch'], '/watch/' + code)
            self.assertEqual(t['player']['id'], friend.id)
            ws(t['url'], '/watch/wrong-room', t['ticket'], 403)
            watch_socket = ws(t['url'], t['watch'], t['ticket'])
            self.assertEqual(receive(watch_socket), backlog)
            ws(t['url'], t['watch'], t['ticket'], 403)
            send(watch_socket, {'t': 'ping', 'at': 12})
            self.assertEqual(receive(watch_socket), {'t': 'pong', 'at': 12})
            self.assertEqual(call({'type': 'friendsLive'})['result']['matches'][0]['players'], 2)
            send(fighter_socket, frame(header + chunk(0, start, end)))
            later = frame(chunk(1, second))
            send(host_socket, later)
            self.assertEqual(receive(watch_socket), later)
            final = frame(chunk(2, end))
            send(host_socket, final)
            self.assertEqual(receive(watch_socket), final)
            self.assertEqual(receive(watch_socket), {'t': 'end'})
            send(watch_socket, {'t': 'leave'})
            self.assertEqual(watch_socket.recv(1), b'')
            self.assertEqual(call({'type': 'friendsLive'})['result']['matches'], [])
            self.assertEqual(call(request)['code'], 'no_match')


if __name__ == '__main__':
    unittest.main(verbosity=2)
