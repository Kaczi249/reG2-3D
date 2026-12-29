# emu_tiers.py <serial> <tag> [tier...]: starts the game on an emulator once per tier and collects the log lines, the frame
# rate and a screenshot by day and by night. Needs skip_frontend in the device's registry and adb on the PATH.
import os, subprocess, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'audit'))
from gameapi import Game
serial, tag = sys.argv[1], sys.argv[2]
tiers = sys.argv[3:] or ['low', 'medium', 'high', 'ultra']
out = os.environ.get('OUT', '.')
pkg = 'io.github.kaczi249.reg23d'
files = f'/sdcard/Android/data/{pkg}/files'
def adb(*a, **k):
    return subprocess.run(['adb', '-s', serial, *a], capture_output=True, **k).stdout
def cap(name):
    time.sleep(3)
    open(f'{out}/{tag}_{name}.png', 'wb').write(adb('exec-out', 'screencap', '-p'))
adb('forward', 'tcp:4599', 'tcp:4599')
for tier in tiers:
    adb('shell', 'am', 'force-stop', pkg)
    env = f'{out}/env.txt'
    open(env, 'w').write(f'REG2_3D_API=4599\nREG2_3D_TIER={tier}\n' + os.environ.get('EXTRA', ''))
    adb('push', env, f'{files}/env.txt')
    adb('logcat', '-c')
    adb('shell', 'monkey', '-p', pkg, '-c', 'android.intent.category.LAUNCHER', '1')
    game = None
    for _ in range(40):
        time.sleep(2)
        try:
            game = Game(port=4599, timeout=30)
            game.state()
            break
        except Exception:
            game = None
    print(f'== {tag} {tier}')
    if not game:
        print('no test API')
    else:
        try:
            game.tp(120.5, 140.5)
            time.sleep(4)
            game.hour(13)
            cap(f'{tier}_day')
            a = game.state()
            game.hour(23)
            cap(f'{tier}_night')
            time.sleep(5)
            b = game.state()
            fa = {k: v for k, v in (x.split('=') for x in a.split()[1:] if '=' in x)}
            fb = {k: v for k, v in (x.split('=') for x in b.split()[1:] if '=' in x)}
            print('fps day', fa.get('fps'), 'night', fb.get('fps'), 'renderer', fb.get('renderer'))
        except Exception as e:
            print('api error', e)
        game.close()
    log = adb('logcat', '-d').decode('utf-8', 'replace').splitlines()
    for line in log:
        if ' reG2 ' not in line:
            continue
        low = line.lower()
        if 'ped look' in low:
            continue
        if any(w in low for w in ('[tier]', 'light budget', 'error', 'fail', 'cannot', 'opengl:', 'fatal', 'not supported', 'fallback', 'simple shader')):
            print('  ' + line.split(' reG2 ', 1)[1][:330])
    crash = [l for l in log if 'FATAL' in l or 'SIGSEGV' in l or 'backtrace' in l]
    if crash:
        print('  CRASH:', crash[0][:300])
adb('shell', 'am', 'force-stop', pkg)
