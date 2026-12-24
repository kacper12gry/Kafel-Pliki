# Atrapa portfela (org.freedesktop.secrets) dla scripts/test-network.sh; zapisane hasła wypisuje do PLIKU
import json, sys
from gi.repository import Gio, GLib
X = '''<node><interface name="org.freedesktop.Secret.Service">
<method name="OpenSession"><arg type="s" direction="in"/><arg type="v" direction="in"/><arg type="v" direction="out"/><arg type="o" direction="out"/></method>
<method name="SearchItems"><arg type="a{ss}" direction="in"/><arg type="ao" direction="out"/><arg type="ao" direction="out"/></method>
<method name="Unlock"><arg type="ao" direction="in"/><arg type="ao" direction="out"/><arg type="o" direction="out"/></method></interface>
<interface name="org.freedesktop.Secret.Collection"><method name="CreateItem"><arg type="a{sv}" direction="in"/><arg type="(oayays)" direction="in"/><arg type="b" direction="in"/><arg type="o" direction="out"/><arg type="o" direction="out"/></method></interface>
<interface name="org.freedesktop.Secret.Item"><method name="GetSecret"><arg type="o" direction="in"/><arg type="(oayays)" direction="out"/></method><method name="Delete"><arg type="o" direction="out"/></method></interface></node>'''
R, items, locked = '/org/freedesktop/secrets', {}, set()
V = GLib.Variant
def dump(): json.dump([[a, bytes(s).decode()] for a, s in items.values()], open(sys.argv[1], 'w'))
def on(con, who, path, iface, m, p, inv):
    a = p.unpack(); r = None
    if m == 'OpenSession': r = V('(vo)', (V('s', ''), R + '/session/1'))
    elif m == 'SearchItems':
        hit = [k for k, (at, s) in items.items() if all(at.get(x) == y for x, y in a[0].items())]
        r = V('(aoao)', ([k for k in hit if k not in locked], [k for k in hit if k in locked]))
    elif m == 'Unlock': locked.difference_update(a[0]); r = V('(aoo)', (a[0], '/'))
    elif m == 'CreateItem':
        at = a[0]['org.freedesktop.Secret.Item.Attributes']; k = next((k for k, v in items.items() if v[0] == at), f'{R}/collection/x/{len(items) + 1}')
        items[k] = (at, a[1][2]); locked.add(k); dump(); r = V('(oo)', (k, '/'))         # następne odczytanie przez Unlock
        con.register_object(k, N.interfaces[2], on, None, None)
    elif m == 'GetSecret': r = V('((oayays))', ((a[0], b'', bytes(items[path][1]), 'text/plain'),))
    elif m == 'Delete': items.pop(path); dump(); r = V('(o)', ('/',))
    inv.return_value(r)
N = Gio.DBusNodeInfo.new_for_xml(X)
b = Gio.bus_get_sync(Gio.BusType.SESSION)
b.register_object(R, N.interfaces[0], on, None, None)
b.register_object(R + '/aliases/default', N.interfaces[1], on, None, None)
Gio.bus_own_name_on_connection(b, 'org.freedesktop.secrets', 0, None, None)
GLib.MainLoop().run()
