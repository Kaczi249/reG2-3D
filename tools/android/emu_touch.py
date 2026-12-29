# emu_touch.py <serial> <tag> [WxH density]: starts the game on an emulator (optionally with the screen set to WxH at the
# given density, a phone held upright: 720x1280 320) and takes a screenshot of the touch controls in each of their
# layouts: on foot and in a car in the 3D and the top-down view, the pause menu and its pages. Into $OUT (default .).
# Without a size it also presses the buttons and prints PASS or FAIL for what each has to do.
# Needs skip_frontend in the device's registry (port/android/README.md) and adb on the PATH.
import os, subprocess, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'audit'))
from gameapi import Game
serial, tag = sys.argv[1], sys.argv[2]
out = os.environ.get('OUT', '.')
pkg = 'io.github.kaczi249.reg23d'
files = f'/sdcard/Android/data/{pkg}/files'
def adb(*a):
    return subprocess.run(['adb', '-s', serial, *a], capture_output=True).stdout
def cap(name):
    time.sleep(1.5)
    open(f'{out}/{tag}_{name}.png', 'wb').write(adb('exec-out', 'screencap', '-p'))
adb('shell', 'am', 'force-stop', pkg)
if len(sys.argv) > 4:
    adb('shell', 'wm', 'size', sys.argv[3])
    adb('shell', 'wm', 'density', sys.argv[4])
else:
    adb('shell', 'wm', 'size', 'reset')
    adb('shell', 'wm', 'density', 'reset')
adb('shell', 'settings', 'put', 'secure', 'immersive_mode_confirmations', 'confirmed')
env = f'{out}/env.txt'
open(env, 'w').write('REG2_3D_API=4599\nREG2_3D_TIER=low\n' + os.environ.get('EXTRA', ''))
adb('push', env, f'{files}/env.txt')
adb('forward', 'tcp:4599', 'tcp:4599')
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
if not game:
    sys.exit('no test API')
def tap(x, y, finger=7):
    game.cmd(f'touch {finger} down {x} {y}')
    time.sleep(0.15)
    game.cmd(f'touch {finger} up {x} {y}')
def key(code):
    game.cmd(f'key {code} 1')
    time.sleep(0.15)
    game.cmd(f'key {code} 0')
    # a key hides the controls (the keyboard is in use): a finger brings them back
    time.sleep(0.3)
time.sleep(3)
game.tp(120.5, 140.5)
game.hour(13)
time.sleep(2)
tap(0.5, 0.45)
game.view('tpp')
cap('1_foot3d')
game.view('2d')
tap(0.5, 0.45)
cap('2_foot2d')
print(game.cmd('car 3'))
time.sleep(1)
key(0x1c)
time.sleep(4)
tap(0.5, 0.45)
cap('3_car2d')
game.view('tpp')
time.sleep(1)
tap(0.5, 0.45)
cap('4_car3d')
print(game.state())
key(0x01)
time.sleep(1)
tap(0.5, 0.03)
cap('5_pause')
key(0x01)
time.sleep(1)
# The buttons do their work (the emulator's own screen only: the places are that layout's, shares of the window).
if len(sys.argv) <= 4:
    def field(name):
        return dict(x.split('=', 1) for x in game.state().split()[1:] if '=' in x)[name]
    def check(what, ok):
        print(('PASS ' if ok else 'FAIL ') + what)
    def pos():
        # pos=x y z: the three numbers after it
        words = game.state().split()
        i = [n for n, w in enumerate(words) if w.startswith('pos=')][0]
        return float(words[i][4:]), float(words[i + 1])
    # GAS, EXIT, ENTER, CAM and PAUSE on the Pixel 6 profile at HUD SCALE 140; PLACES="x,y,x,y,..." gives another
    # screen's (read them off the 4_car3d and 1_foot3d screenshots).
    places = [float(n) for n in os.environ.get('PLACES', '0.883,0.852,0.909,0.407,0.894,0.672,0.628,0.116,0.677,0.116').split(',')]
    GAS, EXIT, ENTER, CAM, PAUSE = [tuple(places[i:i + 2]) for i in range(0, 10, 2)]
    tap(0.5, 0.45)
    a = pos()
    game.cmd(f'touch 3 down {GAS[0]} {GAS[1]}')
    time.sleep(3)
    game.cmd(f'touch 3 up {GAS[0]} {GAS[1]}')
    b = pos()
    check(f'GAS drives the car ({a} -> {b})', abs(a[0] - b[0]) + abs(a[1] - b[1]) > 1.0)
    def view_becomes(tpp):
        # the camera dives between the views: a few seconds
        for _ in range(10):
            time.sleep(0.5)
            if (field('view') == 'tpp') == tpp:
                return True
        return False
    # CAM steps behind the back -> first person -> top-down -> behind the back
    tap(*CAM)
    time.sleep(1)
    tap(*CAM)
    check('CAM (twice) leaves the 3D view', view_becomes(False))
    time.sleep(1)
    tap(*CAM)
    check('CAM returns to the 3D view', view_becomes(True))
    time.sleep(2)
    yaw = float(field('yaw'))
    game.cmd('touch 4 down 0.6 0.5')
    for i in range(1, 9):
        game.cmd(f'touch 4 move {0.6 + i * 0.01} 0.5')
        time.sleep(0.03)
    game.cmd('touch 4 up 0.68 0.5')
    time.sleep(0.5)
    check('a drag on the right half turns the camera', abs(float(field('yaw')) - yaw) > 0.05)
    time.sleep(3)
    tap(*EXIT)
    time.sleep(4)
    tap(0.5, 0.45)
    cap('6_after_exit')
    a = pos()
    # on foot the left stick walks: held up for two seconds
    game.cmd('touch 5 down 0.12 0.75')
    for i in range(1, 6):
        game.cmd(f'touch 5 move 0.12 {0.75 - i * 0.03}')
        time.sleep(0.03)
    time.sleep(2)
    game.cmd('touch 5 up 0.12 0.6')
    b = pos()
    check(f'EXIT leaves the car and the stick walks ({a} -> {b})', 0.2 < abs(a[0] - b[0]) + abs(a[1] - b[1]) < 6.0)
    tap(*ENTER)
    time.sleep(1)
    tap(*PAUSE)
    time.sleep(1.5)
    cap('7_pause_button')
# The pause menu's pages (MENU STYLE NEW), tapped by their tabs: places in the menu's 640x480 canvas, which fills the
# screen's height and is centred.
w, h = (2400, 1080) if len(sys.argv) <= 4 else sorted((int(n) for n in sys.argv[3].split('x')), reverse=True)
def canvas(cx, cy):
    return 0.5 + (cx - 320) * (h / 480) / w, cy / 480
if len(sys.argv) > 4:
    tap(0.5, 0.45)
    key(0x01)
    time.sleep(1.5)
    tap(0.5, 0.03)
for name, cx in (('options', 414), ('game', 518), ('load', 315)):
    tap(*canvas(cx, 66))
    time.sleep(0.8)
    cap('8_' + name)
tap(*canvas(414, 66))
time.sleep(0.5)
# OPTIONS: the fourth category (GRAPHICS), then the first (GAME), whose settings are more than its panel holds
tap(*canvas(70, 98 + 8 + 3 * 22 + 7 + 11))
time.sleep(0.8)
cap('9_options_graphics')
tap(*canvas(70, 98 + 8 + 11))
time.sleep(0.8)
cap('9a_options_game')
# A finger dragged up the settings scrolls them and changes none
x, y0 = canvas(450, 330)
game.cmd(f'touch 6 down {x} {y0}')
for i in range(1, 31):
    game.cmd(f'touch 6 move {x} {canvas(450, 330 - i * 7)[1]}')
    time.sleep(0.03)
game.cmd(f'touch 6 up {x} {canvas(450, 120)[1]}')
time.sleep(0.5)
cap('9b_scrolled')
game.close()
