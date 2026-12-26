"""Turns the cached responses into data/catalog.json.gz. See build_catalog.py."""
import collections, datetime, gzip, html, json, os, pickle, re, glob, urllib.parse
from build_catalog import CACHE, ROOT, RHDN21, directory

PLATFORMS = {"SNES": "snes", "N64": "n64"}
METROID = {"SM": ("snes", "Super Metroid"), "M1": ("nes", "Metroid"), "M2": ("gb", "Metroid II: Return of Samus"),
           "MF": ("gba", "Metroid Fusion"), "MZM": ("gba", "Metroid: Zero Mission")}
MONTHS = {m: i + 1 for i, m in enumerate("jan feb mar apr may jun jul aug sep oct nov dec".split())}


def slug(platform, name):
    return platform + "-" + re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")


def key(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def plain(s, limit=1500):
    """HTML or BBCode to text, short enough to be an index entry."""
    s = re.sub(r"(?i)<br\s*/?>\s*|</p>|</li>|</div>", "\n", s or "")
    s = html.unescape(re.sub(r"<[^>]+>", "", s)).replace("\r", "")
    s = re.sub(r"\[/?[a-zA-Z]+(=[^\]]*)?\]", "", s)
    s = re.sub(r"[ \t]+", " ", s)
    s = re.sub(r"\s*\n\s*\n\s*", "\n\n", s).strip()
    return s if len(s) <= limit else s[:limit].rsplit(" ", 1)[0] + "…"


def date(s):
    """'21 March 2023', 'Aug 21, 2023' or ISO to ISO."""
    m = re.match(r"(\d{4})-(\d{1,2})-(\d{1,2})", s or "")
    if m:
        return "%04d-%02d-%02d" % tuple(map(int, m.groups()))
    m = re.search(r"(\d{1,2}) ([A-Za-z]{3})\w* (\d{4})", s or "")
    if m and m[2].lower() in MONTHS:
        return f"{m[3]}-{MONTHS[m[2].lower()]:02d}-{int(m[1]):02d}"
    m = re.search(r"([A-Za-z]{3})\w* (\d{1,2}), (\d{4})", s or "")
    if m and m[1].lower() in MONTHS:
        return f"{m[3]}-{MONTHS[m[1].lower()]:02d}-{int(m[2]):02d}"
    return ""


def compact(d):
    return {k: v for k, v in d.items() if v not in (None, "", [], 0, False)}


def smwc():
    for section, platform, game in (("smwhacks", "snes", "Super Mario World"), ("sm64hacks", "n64", "Super Mario 64")):
        for f in glob.glob(os.path.join(CACHE, "smwc", section + "-*.json")):
            for h in json.load(open(f))["data"]:
                x, raw = h["fields"], h["raw_fields"]
                yield platform, game, compact({
                    "id": f"smwc:{h['id']}", "t": h["name"], "a": ", ".join(a["name"] for a in h["authors"]),
                    "d": datetime.datetime.fromtimestamp(h["time"], datetime.UTC).strftime("%Y-%m-%d"),
                    "x": plain(x.get("description")), "k": h["tags"], "f": x.get("difficulty"), "y": x.get("type"),
                    "n": (x.get("length") or "").replace("(s)", "s"), "r": round(h["rating"] or 0, 2), "v": h["rating_count"],
                    "c": h["downloads"], "e": x.get("version"), "demo": x.get("demo") == "Yes", "best": x.get("hof") == "Yes",
                    "w": x.get("warnings"), "u": f"https://www.smwcentral.net/?p=section&a=details&id={h['id']}",
                    "i": h["images"][:8], "p": [{"n": urllib.parse.unquote(h["download_url"].rsplit("/", 1)[-1]), "u": h["download_url"]}],
                })


def rhdc():
    base = "https://api.romhacking.com"
    for f in glob.glob(os.path.join(CACHE, "rhdc", "*.json")):
        for h in json.load(open(f))["results"]:
            files = [compact({"n": v["download"]["fileName"], "u": base + v["download"]["directHref"], "s": v.get("patchedSha1")})
                     for v in h["versions"] if v["approved"] and not v["download"]["secured"]]
            if h["mature"] or not files or not h.get("baseRom"):
                continue
            yield "n64", h["baseRom"]["gameName"], compact({
                "id": "rhdc:" + h["hackId"], "t": h["title"], "a": ", ".join(a["username"] for a in h["authors"]),
                "d": (h.get("uploadedDate") or h["createdDate"])[:10], "x": plain(h["description"]), "k": [t.strip() for t in h["tags"]][:12],
                "y": h["category"], "n": f"{h['stars']} stars" if h.get("stars") else "", "r": round((h.get("rating") or 0) / 2, 2),
                "c": h["numDownloads"], "f": level(h.get("difficulty")), "b": "%08x" % h["baseRom"]["crc32"],
                "u": "https://romhacking.com/hack/" + h["urlTitle"],
                "i": [base + s["directHref"] for s in h["screenshots"][:8]],
                # Newest first, because that is the one people want.
                "p": files[::-1][:6],
            })


def level(d):
    """romhacking.com scores difficulty 0 to 10. Use SMW Central's words for it."""
    if not d:
        return ""
    return ["Newcomer", "Casual", "Intermediate", "Advanced", "Expert", "Master"][min(5, int(d / 10 * 6))]


def hylian():
    base = "https://hylianmodding.com"
    games = {"oot": "The Legend of Zelda: Ocarina of Time", "mm": "The Legend of Zelda: Majora's Mask"}
    for f in glob.glob(os.path.join(CACHE, "hylian", "*.mod.json")):
        try:
            h = json.loads(open(f, encoding="utf-8-sig").read(), strict=False)
        except ValueError:
            print("  unreadable:", f)
            continue
        game = games.get(str(h.get("supported_games")).lower().strip())
        link = h.get("download_link") or ""
        if not game or not link:
            continue
        link = urllib.parse.urljoin(base, link)
        direct = re.search(r"\.(zip|7z|rar|bps|ips|xdelta|ups|ppf|aps)$", link, re.I)
        yield "n64", game, compact({
            "id": "hylian:" + h["id"], "t": h["name"], "a": ", ".join(a.strip() for a in h["authors"]), "d": date(h.get("last_updated")),
            "x": plain(h["description"]), "y": str(h.get("completion_status") or "").title(), "u": base + "/mods/" + h["id"],
            "i": [urllib.parse.urljoin(base, s) for s in [h.get("thumbnail_image")] + h.get("screenshots", []) if s and "youtu" not in s][:6],
            "p": [compact({"n": urllib.parse.unquote(link.rsplit("/", 1)[-1]) or h["name"], "u": link, "web": not direct})],
        })


def metroid():
    base = "https://metroidconstruction.com/"
    for f in glob.glob(os.path.join(CACHE, "metroid", "[0-9]*.html")):
        i = os.path.basename(f)[:-5]
        raw = open(f, "rb").read()
        s = (gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw).decode("utf8", "replace")
        m = re.search(r'underboxA fonttypeB">\s*(.*?)\s*<tr>', s, re.S)
        g = re.search(r'<b>Game:</b> <img src="images/site/(\w+)\.png"', s)
        d = re.search(r'<b>Download:</b>\s*<a href="(download\.php[^"]*)">(.*?)</a>(?:.*?\(([\d,]+) downloads\))?', s, re.S)
        if g and g[1] not in METROID:
            continue  # Metroid Prime, for consoles without a cartridge.
        if not m or not g or not d or not plain(m[1]):
            print("  unreadable:", f)
            continue
        def field(name):
            x = re.search(rf"<b>{name}:</b>\s*(.*?)\s*(?:<acronym|</div>|<br>)", s, re.S)
            return plain(x[1]) if x else ""
        x = re.search(r"<b>Description</b>\s*</div>\s*<div[^>]*>(.*?)</div>", s, re.S)
        rate = re.search(r"Average Rating: ([\d.]+) chozo orbs across (\d+)", s)
        href = html.unescape(d[1])
        real = urllib.parse.unquote(urllib.parse.parse_qs(urllib.parse.urlparse(href).query).get("f", [""])[0].rsplit("/", 1)[-1])
        runtime = re.search(r'id="average_runtime"[^>]*>([\d:]+)<', s)
        platform, game = METROID[g[1]]
        yield platform, game, compact({
            "id": "metroid:" + i, "t": plain(m[1]), "a": field("Author"), "d": date(field("Release date")), "x": plain(x[1]) if x else "",
            "f": field("Difficulty").replace("Unknown", ""), "y": field("Genre").replace("Unknown", ""),
            "n": f"about {runtime[1]} hours" if runtime and runtime[1] != "0:00" else "",
            "r": float(rate[1]) if rate else 0, "v": int(rate[2]) if rate else 0, "e": re.sub(r"^(?i:version|ver\.?)\s+", "", plain(d[2])),
            "c": int((d[3] or "0").replace(",", "")), "u": f"{base}hack.php?id={i}",
            # The site challenges programs, so screenshots come from the Archive.
            "i": ["https://web.archive.org/web/2026im_/" + u for u in re.findall(r'<img src="([^"]+/files/hacks/[^"]+)" alt="Screenshot"', s)][:8],
            "p": [{"n": re.sub(r"^[0-9a-f]{10,}_", "", real) or "hack.zip", "u": base + href, "web": True}],
        })


def archive_folders():
    """Every hack in the 2021 archive: its patches and screenshots, by name."""
    folders = collections.defaultdict(lambda: ([], []))
    for name, off, csize, _, method, _ in directory("rhdn21", RHDN21)[1]:
        m = re.fullmatch(r"hacks/([^/]+)/([^/]+)/(.+)___([^/]*)/([^/]+)", name)
        if not m or m[5] in ("scraped_info.txt", "og_readme.txt") or not csize:
            continue
        # Where the file is, so the app can read just those bytes.
        ref = {"n": m[5], "z": [off, csize, method, len(name.encode())]}
        shot = re.search(r"_screenshot\d+\.(png|jpe?g|gif)$", m[5], re.I)
        folders[m[1], key(m[2]), key(m[3])][1 if shot else 0].append(ref | {"e": m[4].replace("_", ".")})
    return folders


def rhdn():
    pages = pickle.load(open(os.path.join(CACHE, "rhdn24", "pages.pickle"), "rb"))
    folders = archive_folders()
    for i, s in pages.items():
        def field(name):
            x = re.search(rf"<th>{name}</th>\s*<td[^>]*>(.*?)</td>", s, re.S)
            return plain(x[1]) if x else ""
        platform = PLATFORMS.get(field("Platform"))
        t = re.search(r"<h2>(.*?)</h2>\s*<h4[^>]*>Hack of (.*?)</h4>", s, re.S)
        if not platform or not t:
            continue
        title, game = plain(t[1]), plain(t[2])
        x = re.search(r"<h3>Description:?</h3>(.*?)(?:<h3>|<div class=\"(?:imageGallery|center)|$)", s, re.S)
        rom = re.search(r"<h3>ROM / ISO Information:?</h3>(.*?)(?:<h3>|</div>|$)", s, re.S)
        crcs = [c.lower() for c in re.findall(r"CRC-?32:?[^0-9A-Fa-f]{0,12}([0-9A-Fa-f]{8})\b", plain(rom[1], 9999) if rom else "")]
        patching = field("Patching Information")
        shots_files = folders.get((field("Platform"), key(game), key(title)))
        files, shots = shots_files or ([], [])
        page = f"https://www.romhacking.net/hacks/{i}/"
        yield platform, game, compact({
            "id": f"rhdn:{i}", "t": title, "a": field("Released By"), "d": date(field("Hack Release Date")),
            "x": plain(x[1]) if x else "", "y": field("Category"), "c": int(re.sub(r"\D", "", field("Downloads")) or 0),
            "e": files[0]["e"] if files else field("Patch Version"), "u": page, "b": crcs[0] if len(set(crcs)) == 1 else "",
            "h": "no" if patching.startswith("No-Header") else "yes" if patching.startswith("Header") else "",
            "i": [{"z": f["z"], "n": f["n"]} for f in shots][:8],
            "p": [{"z": f["z"], "n": f["n"]} for f in files] or [{"n": title, "u": page, "web": True}],
        }), crcs


def nointro():
    dats = {}
    for f in glob.glob(os.path.join(CACHE, "nointro", "*.dat")):
        games = collections.defaultdict(list)
        text = open(f, encoding="utf8").read()
        for name, size, crc, sha in re.findall(r'^\s*rom \( name "([^"]+)" size (\d+) crc (\w+) md5 \w+ sha1 (\w+)', text, re.M):
            name = name.rsplit(".", 1)[0]
            if re.search(r"\((Beta|Proto|Pirate|Sample|Aftermarket|Unl|Virtual Console|.*Hack)", name):
                continue
            title = re.sub(r"\s*\(.*", "", name)
            title = re.sub(r"^(.*?), The\b(.*)$", r"The \1\2", title)
            games[key(title)].append({"n": name, "c": crc.lower(), "s": sha.lower(), "z": int(size)})
        dats[os.path.basename(f)[:-4]] = games
    return dats


def main():
    games, hacks, votes = {}, [], collections.defaultdict(collections.Counter)

    def add(platform, name, hack):
        g = slug(platform, name)
        games.setdefault(g, {"id": g, "t": name, "m": platform, "count": 0})
        hack["g"] = g
        hacks.append(hack)

    seen = {}
    for source in (smwc, metroid, rhdc, hylian):
        n = 0
        for platform, name, hack in source():
            add(platform, name, hack)
            seen.setdefault((hack["g"], key(hack["t"])), hack)
            if hack.get("b"):
                votes[hack["g"]][hack["b"]] += 1
            n += 1
        print(f"{source.__name__}: {n}")
    n = joined = oneclick = 0
    for platform, name, hack, crcs in rhdn():
        g = slug(platform, name)
        for c in set(crcs):
            votes[g][c] += 1
        twin = seen.get((g, key(hack["t"])))
        if twin:
            twin["c"] = max(twin.get("c", 0), hack.get("c", 0))
            # The same hack from its home site. Keep that entry, and give it the
            # archived patch when the home site needs a browser to download.
            if twin["p"][0].get("web") and not hack["p"][0].get("web"):
                twin["p"] = hack["p"] + twin["p"]
                twin["i"] = hack.get("i") or twin.get("i", [])
                twin["ar"] = hack.get("e", "")
                if hack.get("h"):
                    twin["h"] = hack["h"]
            joined += 1
            continue
        add(platform, name, hack)
        n += 1
        oneclick += not hack["p"][0].get("web")
    print(f"rhdn: {n} ({oneclick} with an archived patch), {joined} already listed by their home site")

    dats = nointro()
    for g in games.values():
        found = dats.get(g["m"], {}).get(key(g["t"]), [])
        known = {r["c"]: r for rs in dats.get(g["m"], {}).values() for r in rs}
        # A checksum on a hack's page counts only when it is a real cartridge.
        extra = [known[c] for c in votes[g["id"]] if c in known and known[c] not in found]
        def order(r):
            return (-votes[g["id"]][r["c"]], "(USA" not in r["n"], "(World" not in r["n"], "Rev" in r["n"], r["n"])
        g["roms"] = sorted(found + extra, key=order)[:12]
    for h in hacks:
        games[h["g"]]["count"] += 1
        # A base checksum that matches no cartridge would only block the patch.
        if h.get("b") and h["b"] not in {r["c"] for r in games[h["g"]]["roms"]}:
            del h["b"]
    hacks.sort(key=lambda h: h.get("d", ""), reverse=True)
    out = {"version": 1, "generated": datetime.date.today().isoformat(), "archive": RHDN21,
           "games": sorted(games.values(), key=lambda g: -g["count"]), "hacks": hacks}
    path = os.path.join(ROOT, "data", "catalog.json.gz")
    blob = json.dumps(out, ensure_ascii=False, separators=(",", ":")).encode()
    with open(path, "wb") as f:
        f.write(gzip.compress(blob, 9, mtime=0))
    print(f"{len(hacks)} hacks, {len(games)} games, {len(blob) >> 10} KB, {os.path.getsize(path) >> 10} KB compressed")
    norom = [g for g in out["games"] if not g["roms"]]
    print("games without a known ROM:", len(norom), [g["t"] for g in norom[:15]])
    for g in out["games"][:22]:
        print(f"  {g['count']:5} {g['id']}  {[r['n'][-28:] + ' ' + r['c'] for r in g['roms'][:2]]}")
