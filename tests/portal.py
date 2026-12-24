# Okno wyboru plików widziane oczami programu – przez magistralę D-Bus. Użycie:
#   portal.py xdp              prawdziwy xdg-desktop-portal wybiera Kafel-Pliki, przekazuje opcje i wycofuje prośbę
#   portal.py ask KIND PLIK [UCHWYT]   sama prośba do zaplecza (dla scripts/test-portal.sh); odpowiedź do PLIKU
import os, signal, subprocess, sys, time
from gi.repository import Gio, GLib

BACKEND = 'org.freedesktop.impl.portal.desktop.kafel-pliki'
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
V = GLib.Variant
FILTERS = V('a(sa(us))', [('Obrazy', [(0, '*.png')]), ('Tekst', [(1, 'text/plain')])])
CHOICES = V('a(ssa(ss)s)', [('enc', 'Kodowanie', [('utf8', 'UTF-8'), ('l2', 'ISO 8859-2')], 'l2'), ('ro', 'Tylko do odczytu', [], 'true')])

def ask(kind, out, parent=''):
    folder = V('ay', os.environ['KAFEL_PLIKI_TEST_DIR'].encode() + b'\0')
    method, opts = {'open': ('OpenFile', {'multiple': V('b', True), 'filters': FILTERS, 'current_filter': V('(sa(us))', ('Tekst', [(1, 'text/plain')]))}),
                    'save': ('SaveFile', {'current_name': V('s', 'raport.txt'), 'choices': CHOICES, 'accept_label': V('s', '_Zapisz')})}[kind]
    r = bus.call_sync(BACKEND, '/org/freedesktop/portal/desktop', 'org.freedesktop.impl.portal.FileChooser', method,
                      V('(osssa{sv})', (f'/org/freedesktop/portal/desktop/request/1_1/{kind}', 'org.test', parent, 'Okno testowe', {'current_folder': folder, **opts})),
                      GLib.VariantType('(ua{sv})'), 0, 60000, None)
    with open(out + '.tmp', 'w') as f: f.write(repr(r.unpack()))
    os.rename(out + '.tmp', out)

fail = 0
def check(name, good, info=''):
    global fail
    print(('OK    ' if good else 'BŁĄD  ') + name + ('' if good else f' {info}'), flush=True)
    fail |= not good

def windows():      # procesy okna wyboru z tej próby (ten sam prywatny XDG_RUNTIME_DIR)
    mine = b'XDG_RUNTIME_DIR=' + os.environ['XDG_RUNTIME_DIR'].encode()
    found = []
    for p in filter(str.isdigit, os.listdir('/proc')):
        try:
            if open(f'/proc/{p}/cmdline', 'rb').read().endswith(b'\0--choose\0') and mine in open(f'/proc/{p}/environ', 'rb').read().split(b'\0'): found.append(int(p))
        except OSError: pass
    return found

def wait(cond, secs=10):
    ctx, end = GLib.MainContext.default(), time.time() + secs
    while time.time() < end:
        while ctx.pending(): ctx.iteration(False)
        if cond(): return True
        time.sleep(0.05)
    return False

def xdp():
    got = {}
    n = [0]
    def call(method, opts):
        n[0] += 1
        token = f'k{n[0]}'
        path = f"/org/freedesktop/portal/desktop/request/{bus.get_unique_name()[1:].replace('.', '_')}/{token}"
        bus.signal_subscribe('org.freedesktop.portal.Desktop', 'org.freedesktop.portal.Request', 'Response', path, None, 0, lambda *a: got.__setitem__(path, a[5].unpack()))
        bus.call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.FileChooser', method,
                      V('(ssa{sv})', ('', 'Próba', {'handle_token': V('s', token), **opts})), None, 0, 20000, None)
        return path
    a = call('OpenFile', {'multiple': V('b', True), 'filters': FILTERS, 'choices': CHOICES})
    check('xdg-desktop-portal otwiera okno Kafel-Pliki', wait(lambda: len(windows()) == 1), windows())
    b = call('SaveFile', {'current_name': V('s', 'x.txt')})
    check('drugie okno działa obok pierwszego', wait(lambda: len(windows()) == 2), windows())
    first = min(windows())
    os.kill(first, signal.SIGKILL)
    check('okno padło: program dostaje odpowiedź', wait(lambda: a in got) and got[a][0] == 2, got)
    check('…a drugie okno zostaje', len(windows()) == 1 and b not in got, (windows(), got))
    bus.call_sync('org.freedesktop.portal.Desktop', b, 'org.freedesktop.portal.Request', 'Close', None, None, 0, 5000, None)
    check('program wycofał prośbę: okno znika', wait(lambda: not windows()), windows())
    call('SaveFiles', {'files': V('aay', [b'a.txt\0', b'b.txt\0'])})
    check('kolejna prośba działa', wait(lambda: len(windows()) == 1), windows())
    for p in windows(): os.kill(p, signal.SIGTERM)

if sys.argv[1] == 'ask': ask(*sys.argv[2:])
else: xdp()
sys.exit(fail)
