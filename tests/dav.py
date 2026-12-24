# Mały serwer WebDAV z hasłem dla scripts/test-network.sh: dav.py KATALOG PORT UŻYTKOWNIK:HASŁO
import base64, os, shutil, sys, urllib.parse as U
from email.utils import formatdate
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
root, port, cred = sys.argv[1], int(sys.argv[2]), base64.b64encode(sys.argv[3].encode()).decode()
class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def p(s, u=None): return os.path.normpath(root + '/' + U.unquote(U.urlparse(u or s.path).path))
    def out(s, code, body=b'', **h):
        s.send_response(code)
        for k, v in h.items(): s.send_header(k.replace('_', '-'), v)
        s.send_header('Content-Length', str(len(body))); s.end_headers()
        if s.command != 'HEAD': s.wfile.write(body)
    def go(s):
        print(s.command, s.path, base64.b64decode((s.headers.get('Authorization') or ' ').split(' ')[1]), flush=True)
        body = s.rfile.read(int(s.headers.get('Content-Length') or 0))
        if s.headers.get('Transfer-Encoding') == 'chunked':
            while n := int(s.rfile.readline(), 16): body += s.rfile.read(n); s.rfile.readline()
            s.rfile.readline()
        if s.headers.get('Authorization') != 'Basic ' + cred: return s.out(401, WWW_Authenticate='Basic realm="proba"')
        p, m = s.p(), s.command
        if m == 'OPTIONS': return s.out(200, DAV='1,2', Allow='OPTIONS,GET,HEAD,PUT,DELETE,MKCOL,MOVE,PROPFIND')
        if m == 'PUT': open(p, 'wb').write(body); return s.out(201)
        if m == 'MKCOL': os.mkdir(p); return s.out(201)
        if not os.path.exists(p): return s.out(404)
        if m == 'DELETE': (shutil.rmtree if os.path.isdir(p) else os.remove)(p); return s.out(204)
        if m == 'MOVE': os.rename(p, s.p(s.headers['Destination'])); return s.out(201)
        if m == 'PROPFIND':
            l = [p] + ([p + '/' + n for n in os.listdir(p)] if os.path.isdir(p) and s.headers.get('Depth') != '0' else [])
            r = ''
            for f in l:
                st, d = os.stat(f), os.path.isdir(f)
                r += f'<D:response><D:href>{U.quote("/" + os.path.relpath(f, root)) if f != root else "/"}{"/" if d and f != root else ""}</D:href><D:propstat><D:prop><D:resourcetype>{"<D:collection/>" if d else ""}</D:resourcetype><D:getcontentlength>{st.st_size}</D:getcontentlength><D:getlastmodified>{formatdate(st.st_mtime, usegmt=True)}</D:getlastmodified></D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>'
            return s.out(207, f'<?xml version="1.0"?><D:multistatus xmlns:D="DAV:">{r}</D:multistatus>'.encode(), Content_Type='application/xml')
        s.out(200, b'' if os.path.isdir(p) else open(p, 'rb').read(), Content_Type='application/octet-stream')
    do_GET = do_HEAD = do_PUT = do_DELETE = do_MKCOL = do_MOVE = do_PROPFIND = do_OPTIONS = go
ThreadingHTTPServer(('127.0.0.1', port), H).serve_forever()
