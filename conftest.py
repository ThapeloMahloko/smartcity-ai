# Prevent test collection from creating a working-directory demo DB.
import os
import tempfile
from pathlib import Path
_test_dir=tempfile.TemporaryDirectory(prefix="smartcity-pytest-")
os.environ["SMARTCITY_DB_PATH"]=str(Path(_test_dir.name)/"bootstrap.db")
