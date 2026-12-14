#!/usr/bin/env python3
"""Refresh offline target weapon and item icons from the game-data catalog."""

import argparse
import hashlib
import html
import io
import pathlib
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor, as_completed
from html.parser import HTMLParser

from PIL import Image


SOURCE_PAGES = {
    "weapons": "https://fortnite.gs/weapons/",
    "items": "https://fortnite.gs/items/",
    "loot": "https://fortnite.gs/loot/battle-royale/",
}
IMAGE_PREFIX = "https://cdn.source.gs/fortnite/img/"
SIZE = 40


def key(name):
    return re.sub(r"[^a-z0-9]+", " ", name.casefold()).strip()


def page_text(name, local_path):
    if local_path: return local_path.read_text()
    return subprocess.run(["curl", "-fsSL", "--retry", "2", "--max-time", "30", SOURCE_PAGES[name]], check=True, stdout=subprocess.PIPE).stdout.decode()


class CatalogParser(HTMLParser):
    def __init__(self):
        super().__init__()
        self.current = None
        self.depth = 0
        self.rows = []

    def handle_starttag(self, tag, attributes):
        fields = dict(attributes)
        if tag == "a" and "data-row" in fields and "data-n" in fields:
            self.current = {"name": html.unescape(fields["data-n"]), "id": fields.get("href", ""), "url": None}
            self.depth = 1
        elif self.current is not None:
            if tag == "a": self.depth += 1
            if tag == "img" and self.current["url"] is None and fields.get("src", "").startswith(IMAGE_PREFIX): self.current["url"] = fields["src"]

    def handle_endtag(self, tag):
        if tag != "a" or self.current is None: return
        self.depth -= 1
        if self.depth == 0:
            if self.current["url"] and key(self.current["name"]): self.rows.append(self.current)
            self.current = None


def catalog_rows(page):
    parser = CatalogParser()
    parser.feed(page)
    return parser.rows


def loot_rows(page):
    found = re.findall(r'<img src="(https://cdn\.source\.gs/fortnite/img/[^\"]+)"[^>]*></span><span class="bd"><span class="n1">([^<]+)', page)
    return [{"name": html.unescape(name), "id": "loot", "url": url} for url, name in found]


def fetch_icon(url):
    source = subprocess.run(["curl", "-fsSL", "--retry", "3", "--retry-all-errors", "--retry-delay", "1", "--max-time", "25", url], check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout
    if len(source) > 4_000_000: raise ValueError("icon exceeds size limit")
    image = Image.open(io.BytesIO(source)).convert("RGBA")
    image.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (SIZE, SIZE))
    canvas.alpha_composite(image, ((SIZE - image.width) // 2, (SIZE - image.height) // 2))
    return canvas.tobytes()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--weapons-html", type=pathlib.Path, help="Use a downloaded weapons page")
    parser.add_argument("--items-html", type=pathlib.Path, help="Use a downloaded items page")
    parser.add_argument("--loot-html", "--html", type=pathlib.Path, help="Use a downloaded loot page")
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[1] / "assets" / "item-icons")
    args = parser.parse_args()
    pages = {"weapons": page_text("weapons", args.weapons_html), "items": page_text("items", args.items_html), "loot": page_text("loot", args.loot_html)}
    rows = loot_rows(pages["loot"]) + catalog_rows(pages["weapons"]) + catalog_rows(pages["items"])
    entries = {}
    for row in rows:
        normalized = key(row["name"])
        if normalized and row["url"].startswith(IMAGE_PREFIX): entries.setdefault(normalized, row)
    if len(entries) < 500: raise SystemExit(f"catalog incomplete: only {len(entries)} named icons found")
    urls = {row["url"] for row in entries.values()}
    args.output.mkdir(parents=True, exist_ok=True)
    files = {}
    failures = []
    with ThreadPoolExecutor(max_workers=8) as executor:
        futures = {executor.submit(fetch_icon, url): url for url in urls}
        for future in as_completed(futures):
            url = futures[future]
            try: pixels = future.result()
            except Exception as error:
                failures.append(f"{url}: {error}")
                continue
            filename = hashlib.sha1(url.encode()).hexdigest()[:16] + ".rgba"
            (args.output / filename).write_bytes(pixels)
            files[url] = filename
    catalog = []
    for normalized, row in sorted(entries.items()):
        if row["url"] not in files: continue
        catalog.append((normalized, files[row["url"]], row["name"], row["id"], row["url"]))
    if len(catalog) < 500: raise SystemExit(f"download incomplete: only {len(catalog)} icons succeeded; {len(failures)} errors")
    with tempfile.NamedTemporaryFile("w", dir=args.output, delete=False) as temporary:
        temporary.write("# normalized name\tfile\tdisplay name\tsource path\tsource URL\n")
        for row in catalog: temporary.write("\t".join(row) + "\n")
        catalog_path = pathlib.Path(temporary.name)
    catalog_path.replace(args.output / "catalog.tsv")
    (args.output / "SOURCE.txt").write_text("Sources: " + ", ".join(SOURCE_PAGES.values()) + f"\nIcons: source.gs CDN URLs in catalog.tsv; game artwork belongs to Epic Games.\nFormat: {SIZE}x{SIZE} RGBA, row-major bytes.\n")
    print(f"saved {len(catalog)} named icons from {len(files)} images; {len(failures)} failures")
    for failure in failures: print(failure)


if __name__ == "__main__":
    main()
