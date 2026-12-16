"""Run the recovered pytest-style functions without requiring pytest.

Each original test takes tmp_path and monkeypatch; adapt these fixtures through
TemporaryDirectory and attribute restoration. No database outside the temporary
directory is touched.
"""
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

tmp = tempfile.TemporaryDirectory(prefix="smartcity-tests-")
os.environ["SMARTCITY_DB_PATH"] = str(Path(tmp.name) / "bootstrap.db")
import test_server
import test_gps
import test_recovery

class Fixtures:
    def __init__(self, stack):
        self.stack = stack

    def setattr(self, obj, name, value):
        self.stack.enter_context(patch.object(obj, name, value))

from contextlib import ExitStack

def make_test(fn):
    def run(self):
        with tempfile.TemporaryDirectory() as folder, ExitStack() as stack:
            fn(Path(folder), Fixtures(stack))
    return run

class RecoveryTests(unittest.TestCase):
    pass

for module in (test_server, test_gps, test_recovery):
    for name in dir(module):
        if name.startswith("test_"):
            setattr(RecoveryTests, name, make_test(getattr(module, name)))

if __name__ == "__main__":
    unittest.main(verbosity=2)
