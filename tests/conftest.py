"""All host test scratch files belong to this project, including direct pytest runs."""
import os
from pathlib import Path
import tempfile


def pytest_configure(config):
    directory = Path(__file__).resolve().parents[1] / 'runtime/tmp'
    directory.mkdir(parents=True, exist_ok=True)
    os.environ['TMPDIR'] = str(directory)
    tempfile.tempdir = str(directory)
    if config.option.basetemp is None:
        config.option.basetemp = str(directory / ('pytest-' + str(os.getpid())))
