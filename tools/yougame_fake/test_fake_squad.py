"""No game processes. Check opt-in only, lineups, capability and the frozen Squad match."""
import unittest

from fake_lobby import Lobby, T, V


class FakeSquadTest(unittest.TestCase):
    def setUp(self):
        self.room = Lobby(6, lambda **_: None, v2=True, squad='empty')
        self.assertTrue(self.room.join('a', 'A'))
        self.assertTrue(self.room.join('b', 'B'))
        self.budget = 'e' + 'a'*63

    def call(self, cid, op, **fields):
        return self.room.frame(cid, dict(t=T, v=V, op=op, **fields))

    def refuse(self, cid, op, error, **fields):
        mine, out = self.call(cid, op, **fields)
        self.assertIsNone(out)
        self.assertEqual(mine[0]['error'], error)

    @staticmethod
    def line(first, size=4):
        return [dict(char=i, color=0) for i in range(first, first+size)]

    def lineup(self, cid, seat, first, size=4):
        mine, out = self.call(cid, 'lineup', seat=seat, rev=self.room.rev, members=self.line(first, size))
        self.assertFalse(mine)
        self.assertIsNotNone(out)

    def hello(self, cid, budget):
        return dict(settingsDigest='settings'+cid, cardDigest='card'+cid, squadVersion=3, squadBudget=budget)

    def test_only_opt_in(self):
        normal = Lobby(6, lambda **_: None, v2=True)
        self.assertEqual(normal.state()['mode'], 'ffa')
        self.assertNotIn('squadProtocol', normal.state())
        legacy = Lobby(4, lambda **_: None, v2=False, squad='prefill')
        self.assertNotIn('squadProtocol', legacy.state())
        self.assertFalse(self.room.join('c', 'C'))
        self.assertEqual(self.room.state()['squadProtocol'], 1)
        self.assertEqual([p['kind'] for p in self.room.state()['seats']],
                         ['human', 'human', 'closed', 'closed', 'closed', 'closed'])

    def test_lineup_and_seat_authority(self):
        r = self.room.rev
        self.refuse('a', 'lineup', 'seat_owner', seat=1, rev=r, members=self.line(0))
        self.refuse('a', 'lineup', 'revision', seat=0, rev=r-1, members=self.line(0))
        self.refuse('a', 'lineup', 'shape', seat=0, rev=r, members=self.line(0, 5))
        self.refuse('a', 'lineup', 'shape', seat=0, rev=r, members=self.line(0, 1)*4)
        self.refuse('a', 'seat', 'squad_unavailable', seat=2, rev=r, kind='cpu', level=5)
        self.lineup('a', 0, 0, 3)
        self.assertNotIn('pick', self.room.state()['seats'][0])
        self.refuse('a', 'start', 'pick_required', rev=r, stage=3)
        self.lineup('a', 0, 0)
        self.assertEqual(self.room.state()['seats'][0]['pick']['char'], 0)
        self.lineup('a', 0, 0, 0)
        self.assertNotIn('pick', self.room.state()['seats'][0])

    def test_only_matching_v3_budget_freezes_two_lineups(self):
        self.lineup('a', 0, 0)
        self.lineup('b', 1, 4)
        r = self.room.rev
        self.refuse('b', 'start', 'host_only', rev=r, stage=3)
        self.refuse('a', 'start', 'squad_capability', rev=r, stage=3)
        self.refuse('b', 'hello', 'shape', **self.hello('b', 'Z'*64))
        self.call('a', 'hello', **self.hello('a', self.budget))
        self.call('b', 'hello', **self.hello('b', 'd'*64))
        self.refuse('a', 'start', 'squad_budget', rev=r, stage=3)
        self.call('b', 'hello', **self.hello('b', self.budget))
        mine, out = self.call('a', 'start', rev=r, stage=3)
        self.assertFalse(mine)
        setup = out[0]
        self.assertEqual((setup['squadVersion'], setup['squadBudget']), (3, self.budget))
        self.assertEqual([s['lineup'] for s in setup['seats']], [self.line(0), self.line(4)])
        self.assertEqual([s['char'] for s in setup['seats']], [0, 4])
        self.assertEqual(setup['rules']['squad'], True)
        self.refuse('a', 'lineup', 'match_active', seat=0, rev=self.room.rev, members=[])
        self.assertEqual(self.room.setup['seats'][0]['lineup'], self.line(0))
        finish = self.room.finish('a', {'matchId': setup['matchId'], 'ranking': ['a', 'b']})
        self.assertIsNone(finish[1]['setup'])
        self.assertEqual(finish[1]['seats'][0]['lineup'], self.line(0))

    def test_prefill_seats_restore_real_shape(self):
        self.room = Lobby(6, lambda **_: None, v2=True, squad='prefill')
        self.room.join('a', 'A'); self.room.join('b', 'B')
        picks = [s.get('lineup') for s in self.room.state()['seats'][:2]]
        self.assertEqual([len(line) for line in picks], [4, 4])
        self.assertFalse(set(x['char'] for x in picks[0]) & set(x['char'] for x in picks[1]))
        self.refuse('a', 'start', 'squad_capability', rev=self.room.rev, stage=3)


if __name__ == '__main__':
    unittest.main()
