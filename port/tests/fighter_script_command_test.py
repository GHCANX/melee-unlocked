"""Player crash 12-26 (1.1.15, Training Mode CE with a disc mod): a fighter's move script held command 63, which is not one of
the game's. The console steps over it (its next table follows the first); a PC build called a number as a function."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
PATCH = (ROOT / 'sourceport/patches/native-crash-guards.patch').read_text(encoding='utf-8')
STEPS = ['ftAction_800711DC', 'ftAction_800715EC', 'ftAction_8007168C', 'ftAction_800716F8', 'ftAction_80071774']


class FighterScriptCommand(unittest.TestCase):
    def setUp(self):
        start = PATCH.index('diff --git a/src/melee/ft/ftaction.c')
        end = PATCH.find(chr(10) + 'diff --git ', start + 10)
        self.added = [line[1:] for line in PATCH[start:end if end > 0 else None].splitlines()
                      if line.startswith('+') and not line.startswith('+++')]

    def test_both_command_tables_answer_all_64_commands(self):
        # Commands 0 to 9 are common, 10 to 58 the game's own; 59 to 63 are the five added here, in both tables.
        names = re.findall(r'ftAction_[0-9A-F]{8}', ' '.join(self.added))
        self.assertEqual(names, STEPS * 2)

    def test_the_word_counts_match_what_the_steps_skip(self):
        self.assertIn('    05, 05, 01, 01, 01', self.added)


if __name__ == '__main__':
    unittest.main()
