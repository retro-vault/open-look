#!/usr/bin/env python3
"""Record actual terminal input bytes until Ctrl-] (used by run-terminal.py)."""
import os
from pathlib import Path
import sys
import termios
import tty

home = Path(os.environ['HOME'])
saved = termios.tcgetattr(0)
try:
    tty.setraw(0)
    sys.stdout.write('\x1b[?1h\x1b=' if '--application' in sys.argv else '\x1b[?1l\x1b>')
    sys.stdout.flush()
    (home/'keys').write_bytes(b'')
    (home/'keys-ready').touch()
    with (home/'keys').open('ab', buffering=0) as output:
        while True:
            data = os.read(0, 4096)
            if not data or b'\x1d' in data:
                break
            output.write(data)
finally:
    sys.stdout.write('\x1b[?1l\x1b>')
    sys.stdout.flush()
    termios.tcsetattr(0, termios.TCSADRAIN, saved)
    (home/'keys-done').touch()
