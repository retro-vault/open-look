#!/usr/bin/env python3
"""Run OLGX alignment pixel tests on isolated Xephyr with packaged fonts."""
import argparse
import os
from pathlib import Path
import runpy
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build/docker'))
    args = parser.parse_args()
    build = args.build.resolve()
    helpers = runpy.run_path(str(Path(__file__).with_name('run-restart.py')))
    processes = []
    with tempfile.TemporaryDirectory() as directory:
        try:
            env = dict(os.environ, LANG='C.UTF-8', LC_ALL='C.UTF-8')
            outer = helpers['server'](['Xvfb', '-screen', '0', '1200x900x24',
                '-noreset', '-nolisten', 'tcp'], env, processes, Path(directory))
            fonts = ','.join(str(build/'runtime/share/fonts/openlook/bdf'/name)
                for name in ('misc', '75dpi', '100dpi')) + ',built-ins'
            env['DISPLAY'] = helpers['server'](['Xephyr', '-screen', '1000x700',
                '-noreset', '-ac', '-nolisten', 'tcp', '-fp', fonts],
                dict(env, DISPLAY=outer), processes, Path(directory))
            for utf8 in ('0', '1'):
                print(helpers['run']([str(build/'tests/button_alignment_test')],
                    dict(env, OPENLOOK_UTF8=utf8)), end='')
        finally:
            for process in reversed(processes):
                process.terminate()
                process.wait(timeout=5)


if __name__ == '__main__':
    main()
