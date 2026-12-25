#!/usr/bin/env python3
"""Exercise cmdtool in isolated Xephyr, including the pinned terminal.ninja test."""
import argparse
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import time

helpers = runpy.run_path(str(Path(__file__).with_name('run-restart.py')))
run = helpers['run']
server = helpers['server']
wait_for = helpers['wait_for']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build/docker'))
    parser.add_argument('--gdb', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    runtime = args.build.resolve() / 'runtime'
    artifacts = args.build.resolve() / 'terminal-test'
    artifacts.mkdir(exist_ok=True)
    processes = []
    with tempfile.TemporaryDirectory(prefix='openlook-terminal-') as temporary:
        home = Path(temporary)
        (home/'bin').mkdir()
        browser = home/'bin/mosaix'
        browser.write_text('#!/bin/sh\nprintf "%s" "$1" > "$HOME/link-opened"\n')
        browser.chmod(0o700)
        env = dict(os.environ, HOME=str(home), OPENWINHOME=str(runtime),
                   OPENLOOK_CONFIG_DIR=str(runtime / 'etc/openlook'),
                   LD_LIBRARY_PATH=str(runtime / 'lib'),
                   PATH=str(home/'bin') + ':' + str(runtime / 'bin') + ':' + os.environ['PATH'],
                   LANG='C.UTF-8', LC_ALL='C.UTF-8', SHELL='/bin/bash', PS1='test$ ')
        (home / '.Xdefaults').write_text('OpenWindows.ServerGrabs: False\n')
        env['XENVIRONMENT'] = str(home / '.Xdefaults')
        try:
            parent = server(['Xvfb','-screen','0','1400x1100x24','-noreset',
                             '-nolisten','tcp'], env, processes, home)
            fonts = ','.join(str(runtime / 'share/fonts/openlook/bdf' / name)
                             for name in ('misc','75dpi','100dpi')) + ',built-ins'
            env['DISPLAY'] = server(['Xephyr','-screen','1280x1000','-noreset','-ac',
                '-nolisten','tcp','-fp',fonts], dict(env,DISPLAY=parent), processes,home)
            with (artifacts / 'olwm.log').open('w') as log:
                wm = subprocess.Popen([str(runtime/'bin/olwm')],env=env,stdout=log,stderr=log)
            processes.append(wm)
            wait_for(lambda: '_SUN_OL_WIN_ATTR_5' in run(['xprop','-root','_SUN_WM_PROTOCOLS'],env))
            with (artifacts / 'cmdtool.log').open('w') as log:
                debug = ['gdb','--batch','-ex','run','-ex','bt','--args'] if args.gdb else []
                app = subprocess.Popen(debug + [str(runtime/'bin/cmdtool'),'-Ww','110','-Wh','45',
                    '-Wp','10','10','/bin/bash','--noprofile','--norc'],env=env,cwd=home,
                    stdout=log,stderr=log)
            processes.append(app)
            def windows():
                result = subprocess.run(['xdotool','search','--onlyvisible','--class','^cmdtool$'],
                    env=env,text=True,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
                return result.stdout.splitlines()
            wait_for(windows)
            window = windows()[-1]
            time.sleep(0.5)
            run(['xdotool','mousemove','--window',window,'100','100','click','1'],env)
            def key(*keys):
                run(['xdotool','key','--clearmodifiers',*keys],env)
                time.sleep(0.1)
            def type_text(text):
                run(['xdotool','type','--clearmodifiers','--delay','1',text],env)
            def command(text):
                type_text(text); key('Return')
            command("printf '%s/%s' \"$TERM\" \"$COLORTERM\" > environment")
            wait_for(lambda: (home/'environment').exists())
            assert (home/'environment').read_text() == 'xterm-256color/truecolor'
            command("printf x >> history-test")
            key('Up','Return')
            wait_for(lambda: (home/'history-test').exists() and
                     (home/'history-test').read_text() == 'xx')
            (home/'completion-file').write_text('')
            type_text("printf '%s' comple")
            key('Tab')
            type_text(' > completion-result'); key('Return')
            wait_for(lambda: (home/'completion-result').exists())
            assert (home/'completion-result').read_text() == 'completion-file'
            # Readline editing/history shortcuts must reach the shell intact.
            command("printf found > search-result")
            wait_for(lambda: (home/'search-result').exists())
            (home/'search-result').unlink()
            key('ctrl+r'); type_text('printf found'); key('Return')
            wait_for(lambda: (home/'search-result').exists())
            command('sleep 30'); key('ctrl+c')
            command('touch interrupted')
            wait_for(lambda: (home/'interrupted').exists())
            type_text('printf bad'); key('ctrl+u')
            command('touch cleared-line')
            wait_for(lambda: (home/'cleared-line').exists())
            key('Up','Down')
            command('touch history-down')
            wait_for(lambda: (home/'history-down').exists())

            command(f"python3 '{root}/tests/terminal-pty-probe.py'")
            wait_for(lambda: (home/'keys-ready').exists())
            expected = b''
            cases = [('Up',b'\x1b[A'),('Down',b'\x1b[B'),('Right',b'\x1b[C'),
                     ('Left',b'\x1b[D'),('Home',b'\x1b[H'),('End',b'\x1b[F'),
                     ('Insert',b'\x1b[2~'),('Delete',b'\x1b[3~'),
                     ('Prior',b'\x1b[5~'),('Next',b'\x1b[6~'),
                     ('BackSpace',b'\x7f'),('Return',b'\r'),('Tab',b'\t'),
                     ('shift+Tab',b'\x1b[Z'),('Escape',b'\x1b'),
                     ('ctrl+Left',b'\x1b[1;5D'),('alt+Right',b'\x1b[1;3C'),
                     ('shift+Left',b'\x1b[1;2D'),('ctrl+Home',b'\x1b[1;5H')]
            cases += [(f'F{i}',seq) for i,seq in enumerate(
                [b'\x1bOP',b'\x1bOQ',b'\x1bOR',b'\x1bOS',b'\x1b[15~',
                 b'\x1b[17~',b'\x1b[18~',b'\x1b[19~',b'\x1b[20~',
                 b'\x1b[21~',b'\x1b[23~',b'\x1b[24~'],1)]
            cases += [(f'ctrl+{letter}',bytes([ord(letter)-96]))
                      for letter in 'acdefklnprstuvwyz']
            cases += [('alt+b',b'\x1bb'),('alt+f',b'\x1bf'),
                      ('ctrl+space',b'\0'),('ctrl+backslash',b'\x1c'),
                      ('ctrl+underscore',b'\x1f')]
            for name, sequence in cases:
                key(name); expected += sequence
                wait_for(lambda: len((home/'keys').read_bytes()) >= len(expected))
                assert (home/'keys').read_bytes() == expected, (name,(home/'keys').read_bytes(),expected)
            run(['setxkbmap','-layout','de'],env)
            for name, sequence in [('ISO_Level3_Shift+e','€'),('dead_acute e','é')]:
                key(*name.split()); expected += sequence.encode()
                wait_for(lambda: len((home/'keys').read_bytes()) >= len(expected))
                assert (home/'keys').read_bytes() == expected, name
            run(['setxkbmap','-layout','us'],env)
            key('ctrl+bracketright')
            wait_for(lambda: (home/'keys-done').exists())
            (home/'keys-ready').unlink(); (home/'keys-done').unlink()
            command(f"python3 '{root}/tests/terminal-pty-probe.py' --application")
            wait_for(lambda: (home/'keys-ready').exists())
            key('Up','Down','Right','Left')
            expected = b'\x1bOA\x1bOB\x1bOC\x1bOD'
            wait_for(lambda: len((home/'keys').read_bytes()) >= len(expected))
            assert (home/'keys').read_bytes() == expected
            key('ctrl+bracketright'); wait_for(lambda: (home/'keys-done').exists())

            # Clipboard paste, including UTF-8, travels through bracketed paste.
            subprocess.run(['xclip','-selection','clipboard'],env=env,
                input='printf "čšž" > pasted\n'.encode(),check=True)
            key('ctrl+shift+v','Return')
            wait_for(lambda: (home/'pasted').exists())
            assert (home/'pasted').read_text() == 'čšž'

            command("vi -Nu NONE -n -c 'silent !touch editor-ready' editor-file; touch editor-done")
            wait_for(lambda: (home/'editor-ready').exists())
            time.sleep(0.5)
            type_text('iEditor works'); key('Escape')
            type_text(':wq'); key('Return')
            wait_for(lambda: (home/'editor-done').exists())
            assert (home/'editor-file').read_text() == 'Editor works\n'

            # Selection, copy and hyperlink activation use actual pointer input.
            command("printf '\\033[2J\\033[Hcopy-value\\n'; touch copy-ready")
            wait_for(lambda: (home/'copy-ready').exists())
            time.sleep(0.5)
            run(['xdotool','mousemove','--window',window,'2','10','mousedown','1',
                 'mousemove','--window',window,'88','10','mouseup','1'],env)
            key('ctrl+shift+c')
            wait_for(lambda: run(['xclip','-selection','clipboard','-o'],env) == 'copy-value')
            command("printf '\\033[2J\\033[H\\033]8;;https://example.org\\033\\\\linked\\033]8;;\\033\\\\\\n'; touch link-ready")
            wait_for(lambda: (home/'link-ready').exists())
            time.sleep(0.5)
            run(['xdotool','keydown','Control_L','mousemove','--window',window,
                 '20','10','click','1','keyup','Control_L'],env)
            wait_for(lambda: (home/'link-opened').exists())
            assert (home/'link-opened').read_text() == 'https://example.org'

            original = run(['xdotool','getwindowgeometry','--shell',window],env)
            dimensions = dict(line.split('=',1) for line in original.splitlines())
            run(['xdotool','windowsize',window,'700','500'],env)
            time.sleep(0.3)
            command('stty size > size')
            wait_for(lambda: (home/'size').exists() and (home/'size').read_text())
            rows,cols = map(int,(home/'size').read_text().split())
            assert 1 < rows < 45 and 1 < cols < 110, (rows,cols)
            run(['xdotool','windowsize',window,dimensions['WIDTH'],dimensions['HEIGHT']],env)
            time.sleep(0.3)
            command("for i in $(seq 1 100); do echo scrollback-$i; done; touch scroll-done")
            wait_for(lambda: (home/'scroll-done').exists())
            run(['import','-window',window,str(artifacts/'scroll-bottom.png')],env)
            key('shift+Prior')
            run(['import','-window',window,str(artifacts/'scroll-up.png')],env)
            assert (artifacts/'scroll-bottom.png').read_bytes() != (artifacts/'scroll-up.png').read_bytes()
            key('shift+Next')

            command('clear')
            command(f"sh '{root}/tests/data/terminal-ninja-test.sh'; touch ninja-done")
            wait_for(lambda: (home/'ninja-done').exists())
            time.sleep(0.5)
            run(['import','-window','root',str(artifacts/'terminal-ninja.png')],env)
            assert app.poll() is None
            key('ctrl+d')
            assert app.wait(timeout=8) == 0

            # Exercise the WM close protocol with a live PTY child.
            closer = home/'window-close'
            run(['cc',str(root/'tests/mosaix-window-close.c'),'-lX11','-o',str(closer)],env)
            # Closing as soon as the frame maps must also work before its
            # first repaint. Repeat to exercise startup/child-exit ordering.
            for attempt in range(10):
                (home/'child-pid').unlink(missing_ok=True)
                (home/'hangup').unlink(missing_ok=True)
                with (artifacts/f'close-{attempt}.log').open('w') as log:
                    app = subprocess.Popen([str(runtime/'bin/cmdtool'),'-e','/bin/bash','-c',
                        'trap \'touch "$HOME/hangup"; exit\' HUP; '
                        'echo $$ > "$HOME/child-pid"; while :; do sleep 1; done'],
                        env=env,cwd=home,stdout=log,stderr=log)
                processes.append(app)
                wait_for(lambda: (home/'child-pid').exists())
                wait_for(windows)
                run([str(closer),windows()[-1]],env)
                assert app.wait(timeout=8) == 0
                wait_for(lambda: (home/'hangup').exists())
                assert not (artifacts/f'close-{attempt}.log').read_text()
            print('PTY environment, shell shortcuts, normal/application keys, clipboard, '
                  'Vim, resize, scrollback, hyperlinks, terminal.ninja, shell exit and WM close passed.')
        except Exception:
            if env.get('DISPLAY'):
                run(['import','-window','root',str(artifacts/'failure.png')],env)
            raise
        finally:
            for process in reversed(processes):
                if process.poll() is None:
                    process.terminate()
                    try: process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill(); process.wait(timeout=5)

if __name__ == '__main__':
    main()
