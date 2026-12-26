#!/usr/bin/env python3
"""Build data/catalog.json.gz, the offline index that Cartwright browses.

This runs on a maintainer's machine, a few times a year. The app never crawls:
it ships with the result and only contacts a site when the user installs a hack.

Every response is kept in .cache/, so a stopped run resumes where it left off and
a second run costs nothing. Delete a source's folder there to refresh it.

  build_catalog.py fetch [source ...]   smwc rhdc hylian metroid rhdn nointro
  build_catalog.py build                merge what has been fetched
"""
import collections, datetime, gzip, hashlib, html, io, json, os, pickle, re, struct, sys, time
import urllib.error, urllib.parse, urllib.request, zipfile, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, ".cache")
UA = "CartwrightIndexer/1.0 (offline romhack index; low volume, one request at a time)"
# Seconds between requests to one host. These are small community sites.
DELAY = {"www.smwcentral.net": 3.0, "api.romhacking.com": 3.0, "hylianmodding.com": 1.5,
         "web.archive.org": 2.0, "archive.org": 1.0, "raw.githubusercontent.com": 0.5}
RHDN21 = "https://archive.org/download/rhdn-20210914/RHDN-20210914.zip"
RHDN24 = "https://archive.org/download/romhackingbackup08102024/www.romhacking.net.zip"
last = {}


def request(url, headers=None, tries=5):
    host = urllib.parse.urlparse(url).hostname
    for attempt in range(tries):
        wait = last.get(host, 0) + DELAY.get(host, 2.0) - time.time()
        if wait > 0:
            time.sleep(wait)
        try:
            r = urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": UA, **(headers or {})}), timeout=120)
            data = r.read()
            # The Wayback Machine passes on pages the way they were captured,
            # compressed ones included, whether or not anyone asked for that.
            if data[:2] == b"\x1f\x8b" and not url.endswith(".gz"):
                data = gzip.decompress(data)
            last[host] = time.time()
            return r, data
        except urllib.error.HTTPError as e:
            last[host] = time.time()
            if e.code in (403, 404, 410, 508):  # 508 is how the Wayback Machine reports a redirect loop.
                raise
            # 429 and 5xx mean slow down, so back off for much longer than usual.
            pause = int(e.headers.get("Retry-After") or 0) or 30 * (attempt + 1)
            print(f"  {e.code} from {host}, waiting {pause}s", flush=True)
            time.sleep(min(pause, 300))
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            print(f"  {e!r} from {host}, retrying", flush=True)
            time.sleep(15 * (attempt + 1))
    raise RuntimeError("gave up on " + url)


def cached(source, name, url, headers=None):
    path = os.path.join(CACHE, source, name)
    if not os.path.exists(path):
        _, data = request(url, headers)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path + ".part", "wb") as f:
            f.write(data)
        os.replace(path + ".part", path)
    with open(path, "rb") as f:
        return f.read()


class RemoteFile(io.RawIOBase):
    """Just enough of a file for zipfile to read a remote central directory."""
    def __init__(self, url):
        r, _ = request(url, {"Range": "bytes=0-0"})
        self.url, self.pos = r.url, 0
        self.size = int(r.headers["Content-Range"].split("/")[1])
    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.pos
    def seek(self, off, whence=0):
        self.pos = [0, self.pos, self.size][whence] + off
        return self.pos
    def read(self, n=-1):
        if n < 0: n = self.size - self.pos
        if n == 0: return b""
        r, data = request(self.url, {"Range": f"bytes={self.pos}-{min(self.pos + n, self.size) - 1}"})
        assert r.status == 206, "the server ignored the range request"
        self.pos += len(data)
        return data


def directory(source, url):
    path = os.path.join(CACHE, source, "directory.pickle")
    if not os.path.exists(path):
        f = RemoteFile(url)
        entries = [(i.filename, i.header_offset, i.compress_size, i.file_size, i.compress_type, i.flag_bits)
                   for i in zipfile.ZipFile(f).infolist()]
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as out:
            pickle.dump((f.url, entries), out)
    with open(path, "rb") as f:
        return pickle.load(f)


# ---------------------------------------------------------------- fetching

def fetch_smwc():
    for section in ("smwhacks", "sm64hacks"):
        page = pages = 1
        while page <= pages:
            data = json.loads(cached("smwc", f"{section}-{page}.json",
                f"https://www.smwcentral.net/ajax.php?a=getsectionlist&s={section}&n={page}"))
            pages = data["last_page"]
            print(f"smwc {section} {page}/{pages}", flush=True)
            page += 1


def fetch_rhdc():
    url, n = "https://api.romhacking.com/v4/hacks?sortBy=uploaded&sortOrder=asc&pageSize=100", 1
    while url:
        data = json.loads(cached("rhdc", f"{n}.json", url))
        print(f"rhdc page {n}: {len(data['results'])}", flush=True)
        url = "https://api.romhacking.com" + data["next"] if data.get("next") and data["results"] else None
        n += 1


def fetch_hylian():
    for mod in json.loads(cached("hylian", "index.json", "https://hylianmodding.com/mods/index.json"))["mods"]:
        try:
            cached("hylian", re.sub(r"\W", "_", mod) + ".mod.json", f"https://hylianmodding.com/mods/{urllib.parse.quote(mod)}/mod.json")
        except urllib.error.HTTPError as e:
            print("hylian", mod, e.code)
    print("hylian done", flush=True)


def wayback(url):
    return "https://web.archive.org/web/2026id_/" + url


def fetch_metroid():
    # Metroid Construction asks robots to prove they are browsers, so the site
    # itself is left alone and the public Wayback Machine copy is read instead.
    ids = set()
    for page in range(1, 18):
        url = "https://metroidconstruction.com/hacks.php" + (f"?sort=&dir=&search=&page={page}" if page > 1 else "")
        try:
            text = cached("metroid", f"list-{page}.html", wayback(url)).decode("utf8", "replace")
        except urllib.error.HTTPError as e:
            print("metroid list", page, e.code, flush=True)
            continue
        ids.update(int(i) for i in re.findall(r"hack\.php\?id=(\d+)", text))
    print("metroid ids", len(ids), flush=True)
    # The Archive takes several seconds a page, so a few of these can run side by
    # side: PART=1/3 takes the first third of the ids, and so on.
    part, parts = map(int, os.environ.get("PART", "1/1").split("/"))
    for n, i in enumerate(range(part, max(ids) + 25, parts)):
        gone = os.path.join(CACHE, "metroid", f"{i}.missing")
        if os.path.exists(gone) or os.path.exists(os.path.join(CACHE, "metroid", f"{i}.html")):
            continue
        try:
            cached("metroid", f"{i}.html", wayback(f"https://metroidconstruction.com/hack.php?id={i}"))
        except (urllib.error.HTTPError, RuntimeError):
            open(gone, "w").close()
        if n % 50 == 0:
            print("metroid", i, flush=True)
    print("metroid done", flush=True)


def fetch_rhdn():
    directory("rhdn21", RHDN21)
    url, entries = directory("rhdn24", RHDN24)
    pages = sorted((e for e in entries if re.fullmatch(r"www\.romhacking\.net/hacks/\d+/index\.html", e[0])), key=lambda e: e[1])
    # The pages sit side by side in the archive, so a few large reads fetch
    # them all instead of eight thousand small ones.
    out = os.path.join(CACHE, "rhdn24", "pages.pickle")
    if os.path.exists(out):
        return
    result, i = {}, 0
    while i < len(pages):
        j, start = i, pages[i][1]
        while j < len(pages) and pages[j][1] + pages[j][2] - start < 8 << 20:
            j += 1
        end = pages[j - 1][1] + pages[j - 1][2] + 1024
        r, blob = request(url, {"Range": f"bytes={start}-{end}"})
        assert r.status == 206
        for name, off, csize, _, method, _ in pages[i:j]:
            p = off - start
            assert blob[p:p + 4] == b"PK\x03\x04"
            nlen, xlen = struct.unpack("<HH", blob[p + 26:p + 30])
            body = blob[p + 30 + nlen + xlen:][:csize]
            text = (zlib.decompress(body, -15) if method == 8 else body).decode("utf8", "replace")
            k = text.find('<div id="main">')
            result[int(name.split("/")[2])] = text[k if k >= 0 else 0:]
        print(f"rhdn24 {j}/{len(pages)}", flush=True)
        i = j
    with open(out, "wb") as f:
        pickle.dump(result, f)


DATS = {"snes": "Nintendo - Super Nintendo Entertainment System", "n64": "Nintendo - Nintendo 64",
        "nes": "Nintendo - Nintendo Entertainment System", "gb": "Nintendo - Game Boy", "gba": "Nintendo - Game Boy Advance"}


def fetch_nointro():
    for key, name in DATS.items():
        cached("nointro", key + ".dat", "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/"
               + urllib.parse.quote(name) + ".dat")
    print("nointro done", flush=True)


FETCH = {"nointro": fetch_nointro, "smwc": fetch_smwc, "rhdc": fetch_rhdc, "hylian": fetch_hylian, "rhdn": fetch_rhdn, "metroid": fetch_metroid}

if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "fetch":
        for s in sys.argv[2:] or FETCH:
            FETCH[s]()
    elif cmd == "build":
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        import merge_catalog
        merge_catalog.main()
    else:
        sys.exit(__doc__)
