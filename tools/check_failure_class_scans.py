#!/usr/bin/env python3
"""Run the mechanical scans that brain/failure-classes.md carries, over a diff's added lines.

A failure class in brain/failure-classes.md may carry one or more fenced blocks whose info
string is exactly `scan`.  Each block is one mechanical lead for its class: the files it reads,
the added-line patterns that mark a candidate, and a known positive and a known negative that
prove the block can report and can stay quiet.  This tool reads every block and runs it over
the lines `git diff -U0 <base>...<head>` adds.

A hit is a LEAD, not a verdict: read the site, then fix it or record why it does not apply.
No hit means no block matched an added line; it never means the class is absent, because
most classes have no mechanical form at all.

BLOCK FORMAT (one `key: value` per line; blank lines and lines starting with # are ignored)

    name:     a short id, unique across the page                      (exactly one)
    paths:    git pathspecs, whitespace-separated, magic allowed      (one or more lines)
    match:    a Python regex; a line matching any match: is a hit     (one or more)
    exclude:  a Python regex over the raw line (before strip:); a     (zero or more)
              line matching any exclude: is not a hit
    strip:    cxx | none.  cxx blanks string and character literals   (at most one)
              and comments before matching, because the preprocessor
              does not expand a macro inside them
    seed:     a path the block's pathspecs must include               (exactly one)
    positive: a line the block must report                           (one or more)
    negative: a line the block must not report                        (one or more)
    note:     free text: the block's conditions and blind spots       (zero or more)

The block belongs to the nearest preceding `### <N>. ` heading.  A block that cannot be parsed
(an unknown or missing key, a regex that does not compile, an unterminated or misspelt fence,
a block outside a class, a duplicate name) is an instrument error, never a skipped block.

MODES

    --self-test   the instrument's own cells (block parsing, diff parsing, stripping, exit
                  codes) on synthetic input, then every block of the page end to end: a
                  throwaway git repository whose head commit adds the block's seed file with
                  its positive and negative lines must report exactly the positive lines.
                  That proves the pathspecs reach the seed, not only that the regex matches.
    (default)     scan <base>...<head> (the merge base of the two, to head).  The blocks are
                  read from the working-tree page (--brain), whatever --head names, so an old
                  head is scanned with today's blocks.

Exit: 0 no hit; 1 at least one hit (or a self-test failure); 2 the instrument could not run
(a bad block, an unresolvable revision, a failing git).  Never read 2 as clean.
"""
import argparse
import codecs
import os
import re
import shutil
import subprocess
import sys
import tempfile

DEFAULT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_BRAIN = "brain/failure-classes.md"

KEYS_ONE = {"name", "seed"}
KEYS_OPT_ONE = {"strip"}
KEYS_MANY_REQ = {"paths", "match", "positive", "negative"}
KEYS_MANY_OPT = {"exclude", "note"}
ALL_KEYS = KEYS_ONE | KEYS_OPT_ONE | KEYS_MANY_REQ | KEYS_MANY_OPT
STRIP_MODES = {"cxx", "none"}

RE_CLASS = re.compile(r"^### (\d+)\. ")
RE_SECTION = re.compile(r"^## ")
RE_FENCE = re.compile(r"^(\s*)(`{3,}|~{3,})\s*(\S*)\s*$")


class BlockError(Exception):
    pass


class Block:
    def __init__(self, cls, line, fields):
        self.cls = cls
        self.line = line
        self.name = fields["name"][0]
        self.paths = [p for v in fields["paths"] for p in v.split()]
        self.match = [re.compile(r) for r in fields["match"]]
        self.exclude = [re.compile(r) for r in fields.get("exclude", [])]
        self.strip = fields.get("strip", ["none"])[0]
        self.seed = fields["seed"][0]
        self.positive = fields["positive"]
        self.negative = fields["negative"]

    def hit(self, text):
        """The first match on the (stripped) line, or None.  exclude: reads the raw line."""
        if any(x.search(text) for x in self.exclude):
            return None
        subject = strip_cxx(text) if self.strip == "cxx" else text
        for r in self.match:
            m = r.search(subject)
            if m:
                return m
        return None


# ── parsing the page ─────────────────────────────────────────────────────────

def parse_blocks(text, source="<page>"):
    """[Block] for every scan fence in text.  Raises BlockError on anything it cannot read."""
    blocks, names = [], set()
    cls = None
    lines = text.split("\n")
    i = 0
    other_fence = None  # (indent, marker) of a non-scan fence we are inside
    while i < len(lines):
        ln = lines[i]
        fm = RE_FENCE.match(ln)
        if other_fence is not None:
            if fm and fm.group(2)[0] == other_fence[0] and len(fm.group(2)) >= other_fence[1] \
                    and not fm.group(3):
                other_fence = None
            i += 1
            continue
        if RE_SECTION.match(ln):
            cls = None
        m = RE_CLASS.match(ln)
        if m:
            cls = int(m.group(1))
        if fm:
            info = fm.group(3)
            if info.lower().startswith("scan") and info != "scan":
                raise BlockError(f"{source}:{i + 1}: fence info '{info}' looks like a scan block "
                                 "but is not exactly 'scan'")
            if info != "scan":
                other_fence = (fm.group(2)[0], len(fm.group(2)))
                i += 1
                continue
            if cls is None:
                raise BlockError(f"{source}:{i + 1}: scan block outside any '### <N>.' class")
            indent, marker = fm.group(1), fm.group(2)
            start = i + 1
            fields = {}
            i += 1
            closed = False
            while i < len(lines):
                body = lines[i]
                cm = RE_FENCE.match(body)
                if cm and cm.group(2)[0] == marker[0] and len(cm.group(2)) >= len(marker) \
                        and not cm.group(3):
                    closed = True
                    break
                if body.strip() == "" or body.strip().startswith("#"):
                    i += 1
                    continue
                if not body.startswith(indent):
                    raise BlockError(f"{source}:{i + 1}: line is not indented like its fence")
                body = body[len(indent):]
                key, sep, val = body.partition(":")
                key = key.strip()
                if not sep or key not in ALL_KEYS:
                    raise BlockError(f"{source}:{i + 1}: unknown or missing key in '{body}'")
                val = val[1:] if val.startswith(" ") else val
                val = val.rstrip()
                if val == "":
                    raise BlockError(f"{source}:{i + 1}: key '{key}' has an empty value")
                fields.setdefault(key, []).append(val)
                i += 1
            if not closed:
                raise BlockError(f"{source}:{start}: scan block is never closed")
            for k in KEYS_ONE | KEYS_MANY_REQ:
                if k not in fields:
                    raise BlockError(f"{source}:{start}: scan block lacks '{k}:'")
            for k in KEYS_ONE | KEYS_OPT_ONE:
                if len(fields.get(k, [])) > 1:
                    raise BlockError(f"{source}:{start}: '{k}:' given more than once")
            if fields.get("strip", ["none"])[0] not in STRIP_MODES:
                raise BlockError(f"{source}:{start}: strip must be one of {sorted(STRIP_MODES)}")
            for k in ("match", "exclude"):
                for r in fields.get(k, []):
                    try:
                        re.compile(r)
                    except re.error as e:
                        raise BlockError(f"{source}:{start}: {k} regex '{r}' does not compile: {e}")
            name = fields["name"][0]
            if name in names:
                raise BlockError(f"{source}:{start}: duplicate block name '{name}'")
            names.add(name)
            blocks.append(Block(cls, start, fields))
        i += 1
    return blocks


# ── C++ stripping ────────────────────────────────────────────────────────────

RE_RAW = re.compile(r'R"([^()\\\s]{0,16})\((.*?)\)\1"')
RE_COMMENT_LINE = re.compile(r"^\s*(//|/\*|\*/|\*(\s|$))")


def strip_cxx(text):
    """Blank C/C++ string and character literals and comments on one line.

    Per line only: a line inside a multi-line block comment is recognised only by a leading
    '*' followed by a space or the end of the line.  Anything this cannot tell is kept, so the
    error is toward reporting a line, not toward hiding one.
    """
    if RE_COMMENT_LINE.match(text):
        return ""
    text = RE_RAW.sub(lambda m: " " * len(m.group(0)), text)
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            break
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            if j < 0:
                break
            out.append(" ")
            i = j + 2
            continue
        if c == '"' or (c == "'" and not (i > 0 and (text[i - 1].isalnum() or text[i - 1] == "_"))):
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            if j >= n:  # unterminated: keep the rest, do not hide it
                out.append(text[i:])
                break
            out.append(" ")
            i = j + 1
            continue
        out.append(c)
        i += 1
    return "".join(out)


# ── git ──────────────────────────────────────────────────────────────────────

def _env():
    env = dict(os.environ)
    for k in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_EXTERNAL_DIFF"):
        env.pop(k, None)
    return env


def git(root, *args):
    r = subprocess.run(["git", "-C", root, "-c", "core.quotepath=off", *args],
                       capture_output=True, env=_env())
    if r.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed ({r.returncode}): "
                           f"{r.stderr.decode('utf-8', 'replace').strip()}")
    return r.stdout.decode("utf-8", "replace")


def _unquote(p):
    if p.startswith('"') and p.endswith('"'):
        return codecs.escape_decode(p[1:-1].encode("utf-8"))[0].decode("utf-8", "replace")
    return p


RE_HUNK = re.compile(r"^@@ -\d+(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def added_lines(diff_text):
    """[(path, line_no, text)] for every added line of a unified diff, read by the hunk counts.

    The counts decide where a hunk ends, so an added line whose content starts with '++' (it
    arrives as '+++...') is a line, not a file header.
    """
    out = []
    path = None
    old_left = new_left = 0
    new_no = 0
    for ln in diff_text.split("\n"):
        if old_left > 0 or new_left > 0:
            if ln.startswith("\\"):
                continue
            tag, body = ln[:1], ln[1:]
            if tag == "+":
                if path is not None:
                    out.append((path, new_no, body))
                new_no += 1
                new_left -= 1
            elif tag == "-":
                old_left -= 1
            elif tag == " ":
                new_no += 1
                new_left -= 1
                old_left -= 1
            else:
                raise RuntimeError(f"diff hunk ended early at: {ln!r}")
            continue
        if ln.startswith("\\"):
            continue
        if ln.startswith("diff --git "):
            path = None
        elif ln.startswith("+++ "):
            # git ends a header path that holds a space with a tab
            p = ln[4:].rstrip("\t")
            path = None if p == "/dev/null" else _unquote(p)
            if path is not None and path.startswith("b/"):
                path = path[2:]
        else:
            m = RE_HUNK.match(ln)
            if m:
                old_left = int(m.group(1)) if m.group(1) is not None else 1
                new_no = int(m.group(2))
                new_left = int(m.group(3)) if m.group(3) is not None else 1
    if old_left > 0 or new_left > 0:
        raise RuntimeError("diff ended inside a hunk")
    return out


def block_diff(root, base, head, block):
    return git(root, "diff", "-U0", "--no-color", "--no-ext-diff", "--no-textconv",
               "--find-renames", "--src-prefix=a/", "--dst-prefix=b/",
               f"{base}...{head}", "--", *block.paths)


def scan(root, base, head, blocks, out=sys.stdout):
    """(hits, per_block) where hits are (block, path, line, text)."""
    for rev in (base, head):
        git(root, "rev-parse", "--verify", "--quiet", f"{rev}^{{commit}}")
    hits, per_block = [], []
    for b in blocks:
        lines = added_lines(block_diff(root, base, head, b))
        files = {p for p, _, _ in lines}
        mine = [(b, p, n, t) for p, n, t in lines if b.hit(t)]
        per_block.append((b, len(lines), len(files), len(mine)))
        hits.extend(mine)
    return hits, per_block


def excerpt(text, m, width=160):
    t = text.strip()
    if len(t) <= width:
        return t
    s = max(0, m.start() - width // 2)
    return ("..." if s else "") + text[s:s + width].strip() + "..."


def report(hits, per_block, out=sys.stdout):
    for b, nlines, nfiles, nh in per_block:
        print(f"class {b.cls} [{b.name}]: {nlines} added line(s) in {nfiles} file(s) examined, "
              f"{nh} hit(s)", file=out)
    if hits:
        print("", file=out)
    for b, p, n, t in hits:
        m = b.hit(t)
        print(f"class {b.cls} [{b.name}] {p}:{n}: {excerpt(t, m)}", file=out)


# ── self-test ────────────────────────────────────────────────────────────────

GIT_ID = ["-c", "user.name=scan-self-test", "-c", "user.email=scan@self.test",
          "-c", "commit.gpgsign=false", "-c", "core.hooksPath=/dev/null"]


def _repo():
    d = tempfile.mkdtemp(prefix="fc-scan-")
    subprocess.run(["git", "init", "-q", "-b", "main", d], check=True, env=_env(),
                   capture_output=True)
    return d


def _write(d, rel, text):
    p = os.path.join(d, rel)
    os.makedirs(os.path.dirname(p) or d, exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)


def _commit(d, msg):
    subprocess.run(["git", "-C", d, *GIT_ID, "add", "-A"], check=True, env=_env(),
                   capture_output=True)
    subprocess.run(["git", "-C", d, *GIT_ID, "commit", "-q", "--allow-empty", "-m", msg],
                   check=True, env=_env(), capture_output=True)
    return git(d, "rev-parse", "HEAD").strip()


def seed_run(block):
    """The line numbers the block reports in a repository whose head adds its seed file."""
    d = _repo()
    try:
        _write(d, "README", "base\n")
        base = _commit(d, "base")
        body = block.positive + block.negative
        _write(d, block.seed, "\n".join(body) + "\n")
        head = _commit(d, "head")
        hits, _ = scan(d, base, head, [block])
        return sorted(n for _, p, n, _ in hits if p == block.seed), \
            sorted({p for _, p, _, _ in hits} - {block.seed})
    finally:
        shutil.rmtree(d, ignore_errors=True)


SYNTH_GOOD = r"""# t

### 7. A class

text

```scan
name: synth-word
paths: src :(exclude)src/skip
match: \bfoo\b
exclude: KEEP-QUIET
strip: cxx
seed: src/s.cpp
positive: int foo = 1;
negative: int food = 1;
note: a synthetic block
```

## Other section
"""


def _block_text(body, cls_heading=True):
    head = "### 3. C\n\n" if cls_heading else ""
    return head + "```scan\n" + body + "\n```\n"


GOOD_BODY = ("name: x\npaths: src\nmatch: foo\nseed: src/a.cpp\n"
             "positive: foo\nnegative: bar")


def self_test(brain_path):
    ok = fail = 0

    def expect(label, got, want):
        nonlocal ok, fail
        good = got == want
        print(f"  {'ok  ' if good else 'FAIL'} want={want!r} got={got!r}  {label}")
        ok, fail = ok + good, fail + (not good)

    def parse_err(text):
        try:
            parse_blocks(text)
            return "parsed"
        except BlockError:
            return "error"

    print("block parsing -- the good block, then each malformation must be an error:\n")
    bl = parse_blocks(SYNTH_GOOD)
    expect("synthetic page -> one block, class 7, name", [(b.cls, b.name) for b in bl],
           [(7, "synth-word")])
    expect("good minimal block parses", parse_err(_block_text(GOOD_BODY)), "parsed")
    expect("indented fence (inside a list item) parses",
           parse_err("### 3. C\n\n- x\n\n  ```scan\n  " + GOOD_BODY.replace("\n", "\n  ")
                     + "\n  ```\n"), "parsed")
    for label, text in (
        ("unknown key", _block_text(GOOD_BODY + "\nmatches: x")),
        ("missing positive", _block_text(GOOD_BODY.replace("positive: foo\n", ""))),
        ("missing negative", _block_text(GOOD_BODY.replace("\nnegative: bar", ""))),
        ("missing seed", _block_text(GOOD_BODY.replace("seed: src/a.cpp\n", ""))),
        ("missing paths", _block_text(GOOD_BODY.replace("paths: src\n", ""))),
        ("regex that does not compile", _block_text(GOOD_BODY.replace("match: foo", "match: (foo"))),
        ("empty value", _block_text(GOOD_BODY + "\nexclude:")),
        ("two names", _block_text(GOOD_BODY + "\nname: y")),
        ("unknown strip mode", _block_text(GOOD_BODY + "\nstrip: python")),
        ("unterminated fence", "### 3. C\n\n```scan\n" + GOOD_BODY + "\n"),
        ("block before any class heading", _block_text(GOOD_BODY, cls_heading=False)),
        ("block after a '## ' section ends the classes", "### 3. C\n\n## H\n\n"
         + _block_text(GOOD_BODY, cls_heading=False)),
        ("misspelt fence 'Scan'", "### 3. C\n\n```Scan\n" + GOOD_BODY + "\n```\n"),
        ("misspelt fence 'scan-block'", "### 3. C\n\n```scan-block\n" + GOOD_BODY + "\n```\n"),
        ("duplicate name", _block_text(GOOD_BODY) + _block_text(GOOD_BODY, cls_heading=False)),
        ("line not indented like its fence",
         "### 3. C\n\n  ```scan\n" + GOOD_BODY + "\n  ```\n"),
    ):
        expect(label, parse_err(text), "error")
    expect("a scan fence inside another fence is not a block",
           len(parse_blocks("### 3. C\n\n````md\n```scan\nnot: parsed\n```\n````\n")), 0)

    print("\nC++ stripping -- what must stay, and what must go:\n")
    for line, want in (
        ("    auto far = f();", True),
        ("    *p = far;", True),
        ("    x = 1'000 + far;", True),
        ('    s = "unterminated far', True),
        ('    send("OUT");', False),
        ("    x = 1; // how far", False),
        ("    /* far */ x = 1;", False),
        ('    s = R"(far)";', False),
        ('    s = R"d(a "far" b)d";', False),
        ("    c = 'f';  // far", False),
        ("   * far from here", False),
        ("// far", False),
    ):
        expect(f"strip keeps a reportable 'far' in {line!r}",
               bool(re.search(r"\bfar\b", strip_cxx(line))), want)

    print("\ndiff parsing and exit codes on a throwaway repository:\n")
    d = _repo()
    try:
        _write(d, "src/a.cpp", "l1\nl2\nl3\nl4\nl5\n")
        _write(d, "src/gone.cpp", "foo\n")
        _write(d, "src/skip/b.cpp", "x\n")
        base = _commit(d, "base")
        _write(d, "src/a.cpp", "foo top\nl1\nl3\nl4\n++foo plus\nl5\nint foo = 2; // KEEP-QUIET\n"
                               "s = \"foo\";\nfoo end\n")
        os.remove(os.path.join(d, "src/gone.cpp"))
        _write(d, "src/skip/b.cpp", "foo\n")
        _write(d, "docs/c.cpp", "foo\n")
        _write(d, "src/new file.cpp", "foo spaced\n")
        head = _commit(d, "head")
        blk = parse_blocks(SYNTH_GOOD)
        hits, per = scan(d, base, head, blk)
        expect("hits: multi-hunk line numbers, a '++' line, a spaced path; not the deleted "
               "file, the excluded pathspec, the out-of-pathspec file, the exclude: line or "
               "the string literal",
               sorted((p, n) for _, p, n, _ in hits),
               [("src/a.cpp", 1), ("src/a.cpp", 5), ("src/a.cpp", 9), ("src/new file.cpp", 1)])
        expect("examined-line count covers every added line in its pathspecs",
               per[0][1], 6)
        clean = _commit(d, "nothing")
        expect("no change -> no hit", len(scan(d, head, clean, blk)[0]), 0)
        for label, args in (("a hit -> exit 1", [base, head]),
                            ("no hit -> exit 0", [head, clean]),
                            ("unresolvable base -> exit 2", ["no-such-rev", head])):
            page = os.path.join(d, "page.md")
            _write(d, "page.md", SYNTH_GOOD)
            r = subprocess.run([sys.executable, os.path.abspath(__file__), "--root", d,
                                "--brain", page, "--base", args[0], "--head", args[1]],
                               capture_output=True, env=_env())
            expect(label, r.returncode, int(label[-1]))
        _write(d, "page.md", "# no blocks\n")
        r = subprocess.run([sys.executable, os.path.abspath(__file__), "--root", d,
                            "--brain", os.path.join(d, "page.md"), "--base", base,
                            "--head", head], capture_output=True, env=_env())
        expect("a page with no scan block -> exit 2", r.returncode, 2)
        _write(d, "page.md", _block_text(GOOD_BODY + "\nbogus: 1"))
        r = subprocess.run([sys.executable, os.path.abspath(__file__), "--root", d,
                            "--brain", os.path.join(d, "page.md"), "--base", base,
                            "--head", head], capture_output=True, env=_env())
        expect("a page with a malformed block -> exit 2", r.returncode, 2)
    finally:
        shutil.rmtree(d, ignore_errors=True)

    print(f"\nthe page's blocks end to end ({brain_path}):\n")
    try:
        with open(brain_path, encoding="utf-8") as f:
            blocks = parse_blocks(f.read(), brain_path)
    except (OSError, BlockError) as e:
        expect(f"page parses ({e})", "error", "parsed")
        blocks = []
    expect("the page carries at least one block", bool(blocks), True)
    for b in blocks:
        got, stray = seed_run(b)
        want = list(range(1, len(b.positive) + 1))
        expect(f"class {b.cls} [{b.name}]: reports exactly its positive lines at {b.seed}",
               (got, stray), (want, []))

    print(f"\nself-test: {ok}/{ok + fail} pass")
    return 0 if fail == 0 else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--root", default=DEFAULT_ROOT, help="the repository to scan")
    ap.add_argument("--brain", default=None,
                    help=f"the page carrying the blocks (default <root>/{DEFAULT_BRAIN})")
    ap.add_argument("--base", default="origin/main")
    ap.add_argument("--head", default="HEAD")
    a = ap.parse_args()
    brain = a.brain or os.path.join(a.root, DEFAULT_BRAIN)

    if a.self_test:
        sys.exit(self_test(brain))

    try:
        with open(brain, encoding="utf-8") as f:
            blocks = parse_blocks(f.read(), brain)
    except OSError as e:
        print(f"check-failure-class-scans: cannot read {brain}: {e}", file=sys.stderr)
        sys.exit(2)
    except BlockError as e:
        print(f"check-failure-class-scans: {e}", file=sys.stderr)
        sys.exit(2)
    if not blocks:
        print(f"check-failure-class-scans: no scan block in {brain}; a scan with nothing to "
              "run is an instrument error, not a pass", file=sys.stderr)
        sys.exit(2)
    try:
        hits, per_block = scan(a.root, a.base, a.head, blocks)
    except RuntimeError as e:
        print(f"check-failure-class-scans: {e}", file=sys.stderr)
        sys.exit(2)
    print(f"scanning {a.base}...{a.head} with {len(blocks)} block(s) from {brain}")
    report(hits, per_block)
    sys.exit(1 if hits else 0)


if __name__ == "__main__":
    main()
