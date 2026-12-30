"""Web Studio yerel sunucusu: python3 -m http.server gibi, ama tarayıcı önbelleğini kapatır.
(Düz http.server'da tarayıcı JS modüllerini önbellekten okuyup yapılan değişiklikleri göstermeyebiliyordu.)
Ayrıca /whestudio/ yolunda whestudio.mlickn.com statik yükleme sayfasının yerel önizlemesini sunar.
Kullanım: python3 v2/studio/sunucu.py [port]   (varsayılan 8770)"""
import http.server
import os
import posixpath
import sys
import urllib.parse

WEB_ROOT = os.path.realpath(os.path.dirname(os.path.abspath(__file__)))
WHESTUDIO_ROOT = os.path.realpath(os.path.join(WEB_ROOT, "..", "yayin", "whestudio_site"))


class Onbelleksiz(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store, must-revalidate")
        super().end_headers()

    def do_GET(self):
        clean = urllib.parse.urlsplit(self.path).path
        if clean == "/whestudio":
            self.send_response(301)
            self.send_header("Location", "/whestudio/")
            self.end_headers()
            return
        super().do_GET()

    def translate_path(self, path):
        clean = urllib.parse.urlsplit(path).path
        if clean.startswith("/whestudio/"):
            rel = urllib.parse.unquote(clean[len("/whestudio/"):])
            norm = posixpath.normpath("/" + rel).lstrip("/")
            parts = [p for p in norm.split("/") if p and p not in (".", "..")]
            candidate = os.path.realpath(os.path.join(WHESTUDIO_ROOT, *parts))
            try:
                if os.path.commonpath([WHESTUDIO_ROOT, candidate]) == WHESTUDIO_ROOT:
                    return candidate
            except ValueError:
                pass
            return os.path.join(WHESTUDIO_ROOT, "__forbidden__")
        return super().translate_path(path)


class YenidenKullanSunucu(http.server.ThreadingHTTPServer):
    allow_reuse_address = True


os.chdir(WEB_ROOT)
port = int(sys.argv[1]) if len(sys.argv) > 1 else 8770
YenidenKullanSunucu(("127.0.0.1", port), Onbelleksiz).serve_forever()
