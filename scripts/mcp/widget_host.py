"""Static widget host with an allowlisted same-origin authentication proxy."""
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import http.client
import argparse

class Handler(SimpleHTTPRequestHandler):
    def proxy(self):
        if self.path not in ('/auth/google/callback', '/auth/me', '/auth/logout'):
            self.send_error(404); return
        size = int(self.headers.get('Content-Length', 0))
        if size > 32768:
            self.send_error(413); return
        conn = http.client.HTTPConnection('127.0.0.1', 8789, timeout=15)
        try:
            headers = {k: self.headers[k] for k in ('Content-Type', 'Cookie', 'Origin') if k in self.headers}
            conn.request(self.command, self.path, self.rfile.read(size), headers)
            reply = conn.getresponse()
            self.send_response(reply.status)
            for key, value in reply.getheaders():
                if key.lower() in ('content-type', 'set-cookie', 'location'): self.send_header(key, value)
            self.send_header('Cache-Control', 'no-store'); self.end_headers()
            self.wfile.write(reply.read())
        except OSError:
            self.send_error(502)
        finally: conn.close()
    def do_GET(self):
        if self.path.startswith('/auth/'): self.proxy()
        else: super().do_GET()
    def do_POST(self): self.proxy()

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', type=int, default=8791)
    args = parser.parse_args()
    ThreadingHTTPServer(('127.0.0.1', args.port), Handler).serve_forever()
