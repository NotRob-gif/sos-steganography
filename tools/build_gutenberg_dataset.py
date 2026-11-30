"""
Build the Phase 3 cover dataset from public-domain Project Gutenberg books.

Source and access rules (decided by the repository owner):
  - Files are downloaded ONLY from a third-party mirror on Project
    Gutenberg's official mirror list (MIRROR below). gutenberg.org itself
    is never contacted.
  - One request at a time, at least MIN_DELAY_SECONDS between requests,
    a generic User-Agent, and every downloaded file is cached so a rebuild
    does not download it again.
  - A book is skipped (and the next candidate used instead) if:
      * Gutenberg's own index marks it as copyrighted (a "C" after the
        eBook number in GUTINDEX), or
      * its front matter mentions copyright (skipped to be safe), or
      * the index lists a language other than English.
  - All Project Gutenberg license text and references are removed: only
    the text between the "*** START" and "*** END" markers is kept, and any
    paragraph that mentions "Gutenberg" is dropped.
  - The manifest keeps book ID, title and author for attribution, and the
    mirror URL each book was taken from.

Output (committed):
  dataset/gutenberg-covers/gb_<id>_<n>.txt    cleaned covers (UTF-8, LF)
  dataset/gutenberg-manifest.csv              one row per cover
  dataset/gutenberg-candidates.csv            every candidate book and its outcome

Cache (not committed): dataset/gutenberg-raw/

Usage, from the repository root:
  python tools/build_gutenberg_dataset.py            (download missing files, then build)
  python tools/build_gutenberg_dataset.py --offline  (build from the cache only)
"""

import csv
import hashlib
import io
import pathlib
import re
import statistics
import sys
import time
import urllib.error
import urllib.request
import zipfile

MIRROR = "https://mirrors.xmission.com/gutenberg"
USER_AGENT = "cdp-dataset-builder/1.0"
MIN_DELAY_SECONDS = 2.0

TARGET_COVERS = 120          # total covers to build
MAX_COVERS_PER_BOOK = 3      # keep the dataset spread over many books
TARGET_ELIGIBLE = 6000       # b/d/p/q letters per cover
FRAME_BYTES = 640            # Phase 4 frame size
FRAME_BITS = FRAME_BYTES * 8 # eligible positions a cover needs for Phase 4
SKIP_FRONT_MATTER = 10_000   # characters skipped at the start of each book
                             # (title pages, contents, prefaces)

# Candidate books in priority order (Gutenberg eBook numbers), chosen to
# mix novels, essays, philosophy, history, science, travel and memoirs.
# Title and author come from Gutenberg's index, not from this list.
CANDIDATES = [
    1342, 205, 1228, 84, 3300, 148, 98, 1497, 2701, 3207,
    1661, 5827, 345, 7370, 174, 3176, 1260, 34901, 768, 1232,
    76, 23, 215, 4363, 36, 2680, 120, 815, 158, 1400,
    4300, 2600, 1184, 135, 2554, 28054, 1399, 145, 730, 161,
    105, 141, 1727, 996, 64317, 2814, 4217, 244, 1952, 5200,
    11, 35, 43, 74, 6130, 2591, 1080, 147, 1998, 2500,
]

ROOT = pathlib.Path(__file__).resolve().parents[1]
RAW_DIR = ROOT / "dataset" / "gutenberg-raw"
COVER_DIR = ROOT / "dataset" / "gutenberg-covers"
MANIFEST = ROOT / "dataset" / "gutenberg-manifest.csv"
CANDIDATE_LOG = ROOT / "dataset" / "gutenberg-candidates.csv"
SYNTHETIC_DIR = ROOT / "dataset" / "synthetic-covers"

ELIGIBLE = set(b"bdpqBDPQ")
_last_request = [0.0]


# ------------------------------------------------------------------
# Polite downloading
# ------------------------------------------------------------------
def polite_get(url, offline):
    """Download url (one at a time, MIN_DELAY_SECONDS apart). None on 404."""
    if offline:
        return None
    wait = _last_request[0] + MIN_DELAY_SECONDS - time.monotonic()
    if wait > 0:
        time.sleep(wait)
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    try:
        with urllib.request.urlopen(request, timeout=120) as response:
            data = response.read()
    except urllib.error.HTTPError as error:
        _last_request[0] = time.monotonic()
        if error.code == 404:
            return None
        raise
    _last_request[0] = time.monotonic()
    return data


def cached_get(url, cache_name, offline):
    """Return (bytes, url) from the cache, downloading once if needed."""
    path = RAW_DIR / cache_name
    if path.exists():
        return path.read_bytes(), url
    data = polite_get(url, offline)
    if data is not None:
        path.write_bytes(data)
    return data, url


def book_dir(book_id):
    """Mirror layout: 1342 -> 1/3/4/1342/, 84 -> 8/84/, 5 -> 0/5/."""
    digits = str(book_id)
    if len(digits) == 1:
        return f"0/{digits}"
    return "/".join(digits[:-1]) + f"/{digits}"


# ------------------------------------------------------------------
# Gutenberg index (titles, authors, copyright flag, language)
# ------------------------------------------------------------------
def load_index(offline):
    data, _ = cached_get(f"{MIRROR}/GUTINDEX.zip", "GUTINDEX.zip", offline)
    if data is None:
        sys.exit("GUTINDEX.zip is not available (run once without --offline).")
    archive = zipfile.ZipFile(io.BytesIO(data))
    name = [n for n in archive.namelist() if n.upper().startswith("GUTINDEX.ALL")][0]

    # The index is mostly UTF-8, but some older lines use Windows-1252
    # (for example the "e" in Bronte). Decode line by line.
    decoded_lines = []
    for raw_line in archive.read(name).split(b"\n"):
        try:
            decoded_lines.append(raw_line.decode("utf-8"))
        except UnicodeDecodeError:
            decoded_lines.append(raw_line.decode("cp1252", errors="replace"))
    text = "\n".join(decoded_lines).replace("\r", "")

    index = {}
    lines = text.split("\n")
    entry = re.compile(r"^(\S.*?)\s{2,}(\d+)(C?)\s*$")
    for i, line in enumerate(lines):
        match = entry.match(line)
        if not match:
            continue
        book_id = int(match.group(2))
        description = match.group(1).strip()
        notes = []
        j = i + 1
        while j < len(lines) and lines[j].startswith(" "):
            part = lines[j].strip()
            if part.startswith("["):
                notes.append(part)
            elif not notes:
                description += " " + part
            j += 1
        title, _, author = description.rpartition(", by ")
        if not title:
            title, author = description, ""
        if author.startswith("by "):
            author = author[3:]   # a few index entries say "by by"
        language = "English"
        for note in notes:
            found = re.match(r"\[Language:\s*([^\]]+)\]", note)
            if found:
                language = found.group(1).strip()
        index.setdefault(book_id, {
            "title": " ".join(title.split()),
            "author": " ".join(author.split()),
            "copyrighted": match.group(3) == "C",
            "language": language,
        })
    return index


# ------------------------------------------------------------------
# Cleaning
# ------------------------------------------------------------------
START = re.compile(r"^\*\*\*\s*START OF (THE|THIS) PROJECT GUTENBERG EBOOK.*$", re.M | re.I)
END = re.compile(r"^\*\*\*\s*END OF (THE|THIS) PROJECT GUTENBERG EBOOK.*$", re.M | re.I)


def decode(data, variant):
    if variant == "-8":
        return data.decode("latin-1")
    return data.decode("utf-8-sig", errors="replace")


def clean_book(text):
    """Text between the START and END markers, LF line endings, no Gutenberg references."""
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    start = START.search(text)
    end = END.search(text)
    if not start or not end or end.start() <= start.end():
        return None
    body = text[start.end():end.start()]

    paragraphs = re.split(r"\n\s*\n", body)
    kept = []
    for paragraph in paragraphs:
        paragraph = "\n".join(line.rstrip() for line in paragraph.split("\n")).strip("\n")
        if not paragraph.strip():
            continue
        if "gutenberg" in paragraph.lower():
            continue
        kept.append(paragraph)
    return "\n\n".join(kept) + "\n"


def front_matter_mentions_copyright(clean_text):
    return "copyright" in clean_text[:SKIP_FRONT_MATTER * 2].lower()


def eligible_count(data):
    return sum(1 for byte in data if byte in ELIGIBLE)


def cut_covers(clean_text):
    """Split into covers of whole paragraphs, each with >= TARGET_ELIGIBLE eligible letters."""
    body = clean_text[SKIP_FRONT_MATTER:]
    first_break = body.find("\n\n")
    if first_break < 0:
        return []
    offset = SKIP_FRONT_MATTER + first_break + 2   # start at a paragraph boundary
    paragraphs = clean_text[offset:].split("\n\n")

    covers = []
    current = []
    current_eligible = 0
    start = offset
    position = offset
    for paragraph in paragraphs:
        piece = paragraph.strip("\n")
        if not current:
            start = position
        current.append(piece)
        current_eligible += eligible_count(piece.encode("utf-8"))
        position += len(paragraph) + 2
        if current_eligible >= TARGET_ELIGIBLE:
            covers.append(("\n\n".join(current) + "\n", start, position))
            current, current_eligible = [], 0
            if len(covers) == MAX_COVERS_PER_BOOK:
                break
    return covers


# ------------------------------------------------------------------
# Quality measures
# ------------------------------------------------------------------
def unique_sentence_ratio(text):
    sentences = [s.strip() for s in text.split(".") if len(s.strip()) > 20]
    return len(set(sentences)) / len(sentences) if sentences else 0.0


def sha256(data):
    return hashlib.sha256(data).hexdigest()


# ------------------------------------------------------------------
# Main
# ------------------------------------------------------------------
def main():
    offline = "--offline" in sys.argv
    RAW_DIR.mkdir(parents=True, exist_ok=True)
    COVER_DIR.mkdir(parents=True, exist_ok=True)

    index = load_index(offline)
    candidate_rows = []
    accepted = []   # (book_id, info, source_url, raw_bytes, clean_text, covers)
    total_covers = 0

    for book_id in CANDIDATES:
        if total_covers >= TARGET_COVERS:
            break
        info = index.get(book_id)
        row = {"book_id": book_id, "title": "", "author": "", "outcome": "", "detail": "", "source_url": ""}
        if info is None:
            row.update(outcome="skipped", detail="not in Gutenberg index")
            candidate_rows.append(row)
            continue
        row.update(title=info["title"], author=info["author"])
        if info["copyrighted"]:
            row.update(outcome="skipped", detail="marked copyrighted (C) in Gutenberg index")
            candidate_rows.append(row)
            continue
        if info["language"].lower() != "english":
            row.update(outcome="skipped", detail=f"language {info['language']}")
            candidate_rows.append(row)
            continue

        raw = None
        for variant in ("-0", "-8", ""):
            url = f"{MIRROR}/{book_dir(book_id)}/{book_id}{variant}.txt"
            raw, source_url = cached_get(url, f"{book_id}{variant}.txt", offline)
            if raw is not None:
                break
        if raw is None:
            row.update(outcome="skipped", detail="no plain-text file on the mirror")
            candidate_rows.append(row)
            continue
        row["source_url"] = source_url

        clean = clean_book(decode(raw, variant))
        if clean is None:
            row.update(outcome="skipped", detail="START/END markers not found")
            candidate_rows.append(row)
            continue
        if front_matter_mentions_copyright(clean):
            row.update(outcome="skipped", detail="front matter mentions copyright (skipped to be safe)")
            candidate_rows.append(row)
            continue

        covers = cut_covers(clean)
        covers = covers[: TARGET_COVERS - total_covers]
        if not covers:
            row.update(outcome="skipped", detail="too short for one cover")
            candidate_rows.append(row)
            continue

        row.update(outcome="accepted", detail=f"{len(covers)} cover(s)")
        candidate_rows.append(row)
        accepted.append((book_id, info, source_url, raw, clean, covers))
        total_covers += len(covers)
        print(f"accepted {book_id}: {info['title'][:50]} / {info['author'][:30]} -> {len(covers)} cover(s)")

    # Train/test split by book: every 4th accepted book (sorted by ID) is test.
    split_of = {}
    for position, book_id in enumerate(sorted(b[0] for b in accepted)):
        split_of[book_id] = "test" if position % 4 == 3 else "train"

    for old in COVER_DIR.glob("gb_*.txt"):
        old.unlink()

    manifest_rows = []
    for book_id, info, source_url, raw, clean, covers in accepted:
        for number, (cover_text, start, end) in enumerate(covers, start=1):
            data = cover_text.encode("utf-8")
            name = f"gb_{book_id}_{number}.txt"
            (COVER_DIR / name).write_bytes(data)
            eligible = eligible_count(data)
            manifest_rows.append({
                "cover_file": name,
                "book_id": book_id,
                "title": info["title"],
                "author": info["author"],
                "split": split_of[book_id],
                "source_url": source_url,
                "raw_sha256": sha256(raw),
                "cleaned_book_sha256": sha256(clean.encode("utf-8")),
                "start_char": start,
                "end_char": end,
                "cover_bytes": len(data),
                "eligible_positions": eligible,
                "qualifies_640_byte_frame": "yes" if eligible >= FRAME_BITS else "no",
                "unique_sentence_ratio": f"{unique_sentence_ratio(cover_text):.4f}",
                "cover_sha256": sha256(data),
            })

    with open(MANIFEST, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(manifest_rows[0].keys()), lineterminator="\n")
        writer.writeheader()
        writer.writerows(manifest_rows)

    with open(CANDIDATE_LOG, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(candidate_rows[0].keys()), lineterminator="\n")
        writer.writeheader()
        writer.writerows(candidate_rows)

    # ---------------- report ----------------
    ratios = [float(r["unique_sentence_ratio"]) for r in manifest_rows]
    qualifying = sum(r["qualifies_640_byte_frame"] == "yes" for r in manifest_rows)
    synthetic = sorted(SYNTHETIC_DIR.glob("*.txt"))
    synthetic_eligible = [eligible_count(p.read_bytes()) for p in synthetic]
    synthetic_ratios = [unique_sentence_ratio(p.read_text(encoding="utf-8", errors="replace")) for p in synthetic]
    books_train = sorted({r["book_id"] for r in manifest_rows if r["split"] == "train"})
    books_test = sorted({r["book_id"] for r in manifest_rows if r["split"] == "test"})

    print()
    print(f"covers: {len(manifest_rows)} from {len(accepted)} books "
          f"(train {len(books_train)} books, test {len(books_test)} books)")
    print(f"candidates skipped: {sum(r['outcome'] == 'skipped' for r in candidate_rows)}")
    print(f"median unique-sentence ratio: Gutenberg {statistics.median(ratios):.4f}, "
          f"synthetic {statistics.median(synthetic_ratios):.4f}")
    print(f"covers qualifying for the {FRAME_BYTES}-byte frame (>= {FRAME_BITS} eligible): "
          f"Gutenberg {qualifying}/{len(manifest_rows)}, "
          f"synthetic {sum(e >= FRAME_BITS for e in synthetic_eligible)}/{len(synthetic)}")
    print(f"eligible positions per Gutenberg cover: min {min(r['eligible_positions'] for r in manifest_rows)}, "
          f"max {max(r['eligible_positions'] for r in manifest_rows)}")
    print(f"total cover bytes: {sum(r['cover_bytes'] for r in manifest_rows):,}")

    problems = []
    if statistics.median(ratios) < 0.9:
        problems.append("median unique-sentence ratio below 0.9")
    if set(books_train) & set(books_test):
        problems.append("a book appears in both splits")
    if any("gutenberg" in (COVER_DIR / r["cover_file"]).read_text(encoding="utf-8").lower() for r in manifest_rows):
        problems.append("a cover still mentions Gutenberg")
    if len(manifest_rows) < TARGET_COVERS:
        problems.append(f"only {len(manifest_rows)} covers (target {TARGET_COVERS})")
    print("QUALITY GATE:", "PASS" if not problems else "FAIL - " + "; ".join(problems))
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
