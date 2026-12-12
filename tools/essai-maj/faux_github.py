"""Faux GitHub pour essayer la mise a jour sur l'ordinateur (voir essai.sh).

Sert une version dont la liste et les fichiers viennent de `tools/publier.py --essai DOSSIER`.
Options : --coupe N (coupe la connexion apres N octets, une fois par fichier),
--abime (sert un fichier faux), --sans-plage (ignore les reprises).
"""
import argparse
import http.server
import json
import pathlib

parser = argparse.ArgumentParser()
parser.add_argument("dossier", type=pathlib.Path)
parser.add_argument("--port", type=int, default=8765)
parser.add_argument("--cle", default="cle_essai")
parser.add_argument("--coupe", type=int, default=0)
parser.add_argument("--abime", action="store_true")
parser.add_argument("--sans-plage", action="store_true")
options = parser.parse_args()
coupes = set()
served = {"octets": 0}


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            pass  # le client a coupe : normal pendant les essais de coupure

    def send(self, code, body=b"", kind="application/json", extra=None):
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        base = f"http://127.0.0.1:{options.port}"
        if self.path == "/stats":
            return self.send(200, json.dumps(served).encode())
        if self.path.startswith("/blob/"):
            return self.blob(self.path[len("/blob/"):])
        if self.headers.get("Authorization") != f"Bearer {options.cle}":
            return self.send(401, b'{"message":"Bad credentials"}')
        if self.path.startswith("/repos/") and "/releases" in self.path:
            listing = options.dossier / "milara-maj.json"
            version = json.loads(listing.read_text())["version"]
            releases = [{"tag_name": "v0.0.1", "draft": False, "assets": [{"name": "autre.zip", "url": base + "/assets/x"}]}]
            releases.insert(0, {"tag_name": "v" + version, "draft": False,
                                "assets": [{"name": "milara-maj.json", "url": base + "/assets/milara-maj.json"}]})
            releases.insert(0, {"tag_name": "v9.9.9", "draft": True,
                                "assets": [{"name": "milara-maj.json", "url": base + "/assets/brouillon"}]})
            return self.send(200, json.dumps(releases).encode())
        if self.path.startswith("/assets/"):
            if self.headers.get("Accept") != "application/octet-stream":
                return self.send(415)
            return self.send(302, b"", extra={"Location": base + "/blob/" + self.path[len("/assets/"):]})
        return self.send(404)

    def blob(self, name):
        path = options.dossier / name
        if "/" in name or not path.is_file():
            return self.send(404)
        data = path.read_bytes()
        if options.abime and name.startswith("p-"):
            spoiled = bytearray(data)
            for i in range(0, len(spoiled), 1000):
                spoiled[i] ^= 1
            data = bytes(spoiled)
        start, end = 0, len(data) - 1
        rng = self.headers.get("Range")
        if rng and not options.sans_plage:
            first, last = rng.split("=")[1].split("-")
            start, end = int(first), min(int(last) if last else len(data) - 1, len(data) - 1)
            if start >= len(data):
                return self.send(416)
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{end}/{len(data)}")
        else:
            self.send_response(200)
        body = data[start:end + 1]
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        key = (name, start)
        if options.coupe and key not in coupes and len(body) > options.coupe:
            coupes.add(key)
            self.wfile.write(body[:options.coupe])
            served["octets"] += options.coupe
            self.close_connection = True
            return
        self.wfile.write(body)
        served["octets"] += len(body)


http.server.ThreadingHTTPServer(("127.0.0.1", options.port), Handler).serve_forever()
