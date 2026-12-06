import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bindings" / "python"))

import nqsv


class NqsvNanaaTest(unittest.TestCase):
    def test_validate_basic_nqsv_with_nanaa(self):
        cli = pathlib.Path(nqsv.default_nanaa_cli())
        if not cli.exists():
            self.skipTest("NANAA CLI not built")
        nqsv.validate_with_nanaa(ROOT / "examples" / "basic.nqsv", str(cli))


if __name__ == "__main__":
    unittest.main()
