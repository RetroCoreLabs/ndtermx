#!/usr/bin/env python3
"""
Write the source of the docs site into build/docs-site/ (ignored by git).

    python3 docs/site/gen_docs.py
    mkdocs build --strict -f build/docs-site/mkdocs.yml -d ../site

What it writes:
    docs/<path>.md          copies of the repository's own Markdown pages, at the path SITE_PATHS
                            gives, with their links to each other corrected for it
    docs/reference/c/       one page per public C header, read from the header and the .c files
    docs/reference/web/     one page per TypeScript file with exports, read from typedoc's JSON
                            (npm ci must have been run in src/web)
    mkdocs.yml              docs/site/mkdocs.yml plus the page tree

Only files that git tracks are used, so a note lying in the working tree is never published.
A new .md file in a folder of SECTIONS gets on the site by itself; NOT_ON_SITE lists what stays
off. A .md file in neither is named on stderr. A broken link stops the script.
"""

import fnmatch
import json
import os
import posixpath
import re
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "build", "docs-site")
DOCS = os.path.join(OUT, "docs")
BLOB = "https://github.com/RetroCoreLabs/ndtermx/blob/main/"
TREE = "https://github.com/RetroCoreLabs/ndtermx/tree/main/"

WEB = "src/web/shared/"  # the TypeScript library

# Where the files of a folder stand on the site. The addresses were given out before the folders of
# the repository were changed (26 December 2026), so they stay as they were. A file goes by the first
# entry it matches; one that matches none keeps its own path.
SITE_PATHS = [
    ("src/c/ndtermx-rp2350pc/", "c/ports/rp2350pc/"),
    ("src/c/", "c/"),
    ("src/shared/assets/", "c/assets/"),
    ("src/shared/spec/", "spec/"),
    ("docs/c/", "c/docs/"),
    ("docs/site/", "docs-site/"),
    ("docs/CHANGELOG.md", "CHANGELOG.md"),
    (".github/", ""),
]

# Section of the page tree -> the files in it. A file goes to the first pattern it matches, but one
# that a section names in full goes there.
SECTIONS = [
    ("Guides", ["docs/getting-started.md", "docs/ndterm.md", "docs/ndtermx.md", "docs/ndtermx-rp2350pc.md", "docs/*.md"]),
    ("The C library", ["src/c/README.md", "docs/c/*.md"]),
    ("The RP2350pc board", ["src/c/ndtermx-rp2350pc/README.md", "docs/c/rp2350pc/*.md"]),
    ("TDV 2200 specification",
     ["src/shared/spec/tdv2200/README.md", "src/shared/spec/tdv2200/*.md"]),
    ("Project", ["docs/CHANGELOG.md", ".github/CONTRIBUTING.md", ".github/SECURITY.md"]),
]

# Plans, old designs, research reports and hand-test lists: a reader could take an old plan for how the
# program works today. The rest describes test files and copied sources to those who open the
# folder. Links to these files go to GitHub.
NOT_ON_SITE = [
    "src/c/PLAN.md",
    "docs/c/manual-tests.md",
    "docs/c/research/*",
    "docs/c/rp2350pc/README.md",  # the design from before the board build existed
    "docs/c/rp2350pc/line-io-plan.md",
    "docs/c/rp2350pc/port-analysis.md",
    "docs/c/rp2350pc/software-options.md",
    "docs/c/rp2350pc/SOURCES.md",
    "src/c/shared/*",
    "src/c/tests/*",
    "src/shared/assets/*",
    "src/shared/test-data/*",
    "src/web/tests/*",
]

C_LIBRARIES = [
    ("The terminal library", "src/c/shared/terminal/include/retroterm", "retroterm",
     ["src/c/shared/terminal/*.c"]),
    ("The connection library rtnet", "src/c/shared/net/include/rtnet", "rtnet",
     ["src/c/shared/net/*.c"]),
]

IMAGES = (".svg", ".png", ".jpg", ".jpeg", ".gif", ".ico")
GENERATED = "<!-- written by docs/site/gen_docs.py; edit the comments in the source instead -->\n\n"

errors = []


def tracked_files():
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True, capture_output=True)
    return [f for f in out.stdout.decode("utf-8").split("\0") if f]


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as fh:
        return fh.read()


def site_path(path):
    """The place of a file of the repository on the site."""
    for old, new in SITE_PATHS:
        if path.startswith(old):
            return new + path[len(old):]
    return path


def write(path, text):
    full = os.path.join(DOCS, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    if text.startswith(GENERATED):
        # MkDocs takes a page's name from its # title only when that is the first thing on it
        text = text[len(GENERATED):].rstrip("\n") + "\n\n" + GENERATED
    with open(full, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)


def matches(path, pattern):
    """A * in the last part of a pattern stays in its folder; "folder/*" of NOT_ON_SITE does not
    come here."""
    return (posixpath.dirname(path) == posixpath.dirname(pattern)
            and fnmatch.fnmatch(posixpath.basename(path), posixpath.basename(pattern)))


# ---------------------------------------------------------------- the pages of the repository

class Pages:
    def __init__(self, tracked):
        self.tracked = set(tracked)
        self.folders = {posixpath.dirname(f) for f in tracked}
        self.sections = []
        markdown = [f for f in tracked if f.endswith(".md")]
        off = {f for f in markdown if any(fnmatch.fnmatch(f, p) for p in NOT_ON_SITE)}
        self.on = {"README.md"}
        named = {p for _, patterns in SECTIONS for p in patterns if "*" not in p}
        for title, patterns in SECTIONS:
            files = []
            for pattern in patterns:
                found = [f for f in markdown if f not in off and f not in self.on
                         and matches(f, pattern) and (f == pattern or f not in named)]
                if not found and "*" not in pattern:
                    errors.append("SECTIONS names %s, which is not a tracked file" % pattern)
                files += found
                self.on.update(found)
            self.sections.append((title, files))
        for pattern in NOT_ON_SITE:
            if not any(fnmatch.fnmatch(f, pattern) for f in markdown):
                errors.append("NOT_ON_SITE: %s matches no tracked .md file" % pattern)
        for f in markdown:
            if f not in self.on and f not in off:
                print("not on the site, and not in NOT_ON_SITE: " + f, file=sys.stderr)

    def link(self, page, target):
        """Where a relative link of a page goes: itself when the target is on the site, and the
        file or folder on GitHub when it is not."""
        path, hash_mark, anchor = target.partition("#")
        full = posixpath.normpath(posixpath.join(posixpath.dirname(page), path))
        def here(file):
            return posixpath.relpath(site_path(file), posixpath.dirname(site_path(page)) or ".")

        if full in self.on:
            return here(full) + hash_mark + anchor
        if full in self.tracked:
            if full.lower().endswith(IMAGES):
                copy_file(full)
                return here(full)
            return BLOB + full + hash_mark + anchor
        if any(d == full or d.startswith(full + "/") for d in self.folders):
            readme = posixpath.join(full, "README.md")
            if readme in self.on:
                return here(readme) + hash_mark + anchor
            return TREE + full
        errors.append("%s: link to %s, which git does not track" % (page, target))
        return target

    def copy(self, page):
        text = re.sub(r"<!--.*?-->\n?", "", read(page), flags=re.S)
        lines = []
        fence = None
        for line in text.split("\n"):
            mark = re.match(r"\s*(```+|~~~+)", line)
            if mark:
                if fence is None:
                    fence = mark.group(1)
                elif mark.group(1).startswith(fence):
                    fence = None
            elif fence is None:
                line = self.links_of_line(page, line)
            lines.append(line)
        text = "\n".join(lines)
        if page == "README.md":
            text = home_page(text)
        write(site_path(page), text)

    def links_of_line(self, page, line):
        def fix(m):
            if re.match(r"[a-z][a-z0-9+.-]*:|#", m.group(2), re.I):
                return m.group(0)
            return m.group(1) + self.link(page, m.group(2)) + m.group(3)

        # code spans are kept as they are: `CSI [x](y)` is not a link
        parts = re.split(r"(?<!`)(`[^`]+`)(?!\()", line)
        for i in range(0, len(parts), 2):
            parts[i] = re.sub(r"(\]\()([^)\s]+)(\)|\s)", fix, parts[i])
            parts[i] = re.sub(r'(\b(?:src|href)=")([^"]+)(")', fix, parts[i])
        return "".join(parts)


def home_page(text):
    """The README is the home page. Its reader on GitHub is at the source already; the reader of
    the site gets the way there, and to the reference, under the first paragraph."""
    mark = "\n[The programs](#the-programs)"
    if text.count(mark) != 1:
        errors.append("README.md: the line that starts with [The programs](#the-programs) is gone; "
                      "home_page() puts the GitHub and reference links above it")
    links = ("\nThe source and the issues are on [GitHub](https://github.com/RetroCoreLabs/ndtermx). "
             "Every function, type and class is in the [API reference](reference/index.md).\n")
    return text.replace(mark, links + mark)


def copy_file(path):
    full = os.path.join(DOCS, site_path(path))
    os.makedirs(os.path.dirname(full), exist_ok=True)
    shutil.copyfile(os.path.join(ROOT, path), full)


# ---------------------------------------------------------------- comments to Markdown

def escape(text):
    return re.sub(r"([\\`*_\[\]<>|#{}~])", lambda m: "&#%d;" % ord(m.group(1)), text)


def inline(text, names, page):
    """One run of comment text as Markdown: names of the library become links, `code` stays."""
    out = []
    for i, part in enumerate(re.split(r"`([^`]+)`", text)):
        if i % 2:
            out.append(code_link(part, names, page))
            continue
        for j, word in enumerate(re.split(r"\b(\w+\.h|\w+)\b", part)):
            if j % 2 and (word in names or re.fullmatch(r"(rt|RT)_\w+(\.h)?", word)):
                out.append(code_link(word, names, page))
            else:
                out.append(escape(word))
    return "".join(out)


def code_link(name, names, page):
    target = names.get(name)
    if target is None or target == page:
        return "`%s`" % name
    return "[`%s`](%s)" % (name, relative(target, page))


def relative(target, page):
    """The link from one page of docs/ to another; both may carry an #anchor."""
    path, hash_mark, anchor = target.partition("#")
    page = page.partition("#")[0]
    if path == page:
        return hash_mark + anchor
    return posixpath.relpath(path, posixpath.dirname(page)) + hash_mark + anchor


def blocks(text, names, page):
    """Comment text as Markdown. Paragraphs and "- " lists are kept; indented lines are a table
    or an example made with spaces, and become a code block."""
    out = []
    run = []       # lines of the open paragraph or list entry
    kind = None

    def close():
        nonlocal run, kind
        if run and kind == "code":
            # a blank line inside the example stays, one at its end does not
            while run and not run[-1].strip():
                run.pop()
            cut = min(len(r) - len(r.lstrip()) for r in run if r.strip())
            out.append("```text\n" + "\n".join(r[cut:] for r in run) + "\n```\n")
        elif run:
            out.append(("- " if kind == "list" else "") + inline(" ".join(run), names, page) + "\n")
        run, kind = [], None

    for line in text.split("\n"):
        line = line.rstrip()
        if not line:
            if kind == "code":
                run.append("")
            else:
                close()
        elif kind != "code" and re.match(r"\s*[-*] ", line):
            close()
            run, kind = [line.strip()[2:]], "list"
        elif line.startswith("  ") and kind != "list":
            if kind != "code":
                close()
                kind = "code"
            run.append(line)
        elif kind == "list" and not line.startswith(" "):
            close()
            run, kind = [line], "text"
        else:
            if kind == "code":
                close()
            if kind is None:
                kind = "text"
            run.append(line.strip())
    close()
    # entries of one list stand together
    return re.sub(r"(?m)^(- .*)\n\n(?=- )", r"\1\n", "\n".join(out))


def first_sentence(text):
    text = " ".join(text.split())
    m = re.match(r"(.+?[.;:])(\s|$)", text)
    return (m.group(1).rstrip(";:.") if m else text)


def fold(title, language, lines, limit=400):
    """A closed box with source text; very long tables are cut, with a line that says so."""
    note = ""
    if len(lines) > limit:
        note = "\n    The first %d of %d lines; the link above has them all.\n" % (limit, len(lines))
        lines = lines[:limit]
    body = "\n".join(("    " + s) if s else "" for s in lines)
    return '??? quote "%s"\n%s\n    ```%s\n%s\n    ```\n\n' % (title, note, language, body)


def mermaid(edges, kinds):
    """A left-to-right diagram. The two colour pairs have a contrast of 9 to 1 or more."""
    ids = {}
    out = ["```mermaid", "flowchart LR"]
    for a, b in edges:
        for n in (a, b):
            if n not in ids:
                ids[n] = "n%d" % len(ids)
                out.append('    %s["%s"]:::%s' % (ids[n], n, kinds(n)))
    out += ["    %s --> %s" % (ids[a], ids[b]) for a, b in edges]
    out += ["    classDef blue fill:#E3F2FD,stroke:#0D47A1,color:#000",
            "    classDef teal fill:#E0F7FA,stroke:#00838F,color:#000", "```", ""]
    return "\n".join(out)


# ---------------------------------------------------------------- the C headers

class Item:
    """One declaration of a header."""

    def __init__(self, kind, name, line, code, doc):
        self.kind, self.name, self.line, self.code, self.doc = kind, name, line, code, doc
        self.anchor = name


def strip_comments(text):
    return re.sub(r"/\*.*?\*/", " ", text, flags=re.S)


def comment_text(raw):
    raw = re.sub(r"^\s*/\*\*?<?", "", raw)
    raw = re.sub(r"\*/\s*$", "", raw)
    lines = [re.sub(r"^\s*\*(?: |$)", "", s) if i else s.strip()
             for i, s in enumerate(raw.split("\n"))]
    return "\n".join(lines).strip("\n")


def parse_header(path):
    """The comment at the top, the headers it includes from this repository, and the
    declarations in order."""
    lines = read(path).split("\n")
    items, includes = [], []
    intro = doc = None
    i = 0
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        start = i
        if s.startswith("/*"):
            while "*/" not in lines[i]:
                i += 1
            raw = "\n".join(lines[start:i + 1])
            if intro is None:
                intro = comment_text(raw)
            doc = comment_text(raw) if s.startswith("/**") else None
        elif s.startswith("#"):
            while lines[i].endswith("\\"):
                i += 1
            m = re.match(r"#define (\w+)(\(.*?\))?\s*(.*)", s)
            inc = re.match(r'#include "(.+)"', s)
            if inc:
                includes.append(posixpath.basename(inc.group(1)))
            elif m and not m.group(1).endswith("_H"):
                if "/*" in s:
                    while "*/" not in lines[i]:
                        i += 1
                raw = "\n".join(lines[start:i + 1])
                note = re.search(r"/\*.*\*/", raw, re.S)
                if note:
                    doc = " ".join(comment_text(note.group(0)).split())
                value = " ".join(strip_comments(raw).replace("\\\n", " ").split()[2:])
                items.append(Item("define", m.group(1), start + 1, value, " ".join((doc or "").split())))
            doc = None
        elif s:
            while True:
                bare = strip_comments("\n".join(lines[start:i + 1]))
                if "/*" not in bare and bare.count("{") == bare.count("}") and (
                        bare.rstrip().endswith(";") or bare.rstrip().endswith("}")
                        and s.startswith("static inline")):
                    break
                i += 1
            items.append(declaration(path, start + 1, "\n".join(lines[start:i + 1]), bare, doc or ""))
            doc = None
        i += 1
    return intro or "", includes, items


def declaration(path, line, code, bare, doc):
    flat = " ".join(bare.split())
    if flat.startswith("typedef"):
        m = (re.search(r"\(\*(\w+)\)", flat) if "{" not in flat else None) or re.search(r"(\w+)\s*;$", flat)
        item = Item("type", m.group(1), line, code, doc)
        if flat.startswith("typedef enum"):
            item.members = re.findall(r"[{,]\s*(\w+)", flat)
        item.forward = re.fullmatch(r"typedef struct (\w+) \1;", flat) is not None
        return item
    if flat.startswith("enum"):
        members = re.findall(r"[{,]\s*(\w+)", flat)
        prefix = os.path.commonprefix(members)
        item = Item("enum", prefix[:prefix.rfind("_") + 1] + "*", line, code, doc)
        item.anchor = members[0]
        item.members = members
        return item
    m = re.search(r"(\w+)\s*\(", flat)
    if m is None:
        errors.append("%s:%d: a declaration gen_docs.py can not read" % (path, line))
        m = re.search(r"(\w+)", flat)
    return Item("function", m.group(1), line, code, doc)


def definitions(files):
    """name -> (file, first line, lines) of the functions with outside linkage in .c files."""
    found = {}
    for path in files:
        lines = read(path).split("\n")
        for i, line in enumerate(lines):
            m = re.match(r"(?!static\b|typedef\b|return\b|else\b)[A-Za-z_][\w \*]*?\b(rt_\w+)\(", line)
            if not m:
                continue
            j = i
            while j < len(lines) and lines[j] != "}" and not lines[j].endswith(";"):
                j += 1
            # a prototype ends with ; before any { on a line of its own
            if "{" in [s.strip() for s in lines[i:j + 1]] or lines[i].endswith("{"):
                while lines[j] != "}":
                    j += 1
                found[m.group(1)] = (path, i + 1, lines[i:j + 1])
    return found


def function_doc(doc):
    """@brief, @param and @return apart. They may stand on one line."""
    parts = re.split(r"@(brief|param|returns?|note)\b[ \t]*", doc)
    text, params, result = parts[0], [], ""
    for tag, body in zip(parts[1::2], parts[2::2]):
        if tag == "param":
            name, _, rest = body.strip().partition(" ")
            params.append((name, " ".join(rest.split())))
        elif tag.startswith("return"):
            result = " ".join(body.split())
        else:
            text += body
    unknown = re.findall(r"@[a-z]{4,}", text)
    if unknown:
        print("comment tag not known to gen_docs.py: " + ", ".join(unknown), file=sys.stderr)
    # the lines after @brief are indented to stand under it, that is not an example
    return re.sub(r"\n[ \t]+", "\n", text.strip()), params, result


def c_reference(tracked):
    names, headers = {}, []
    for library, folder, short, sources in C_LIBRARIES:
        code = definitions([f for f in tracked for p in sources if matches(f, p)])
        for path in sorted(f for f in tracked if matches(f, folder + "/*.h")):
            page = "reference/c/%s.md" % posixpath.basename(path)[:-2]
            headers.append((library, short, path, page, code) + parse_header(path))
    whole = {it.name for h in headers for it in h[7] if it.kind == "type" and not it.forward}
    for h in headers:
        names[posixpath.basename(h[2])] = h[3]
        h[7][:] = [it for it in h[7] if not (it.kind == "type" and it.forward and it.name in whole)]
        for it in h[7]:
            names[it.name] = h[3] + "#" + ("constants" if it.kind == "define" else it.anchor)
            for member in getattr(it, "members", []):
                names[member] = h[3] + "#" + it.anchor
    users = {}
    for h in headers:
        for it in h[7]:
            for word in set(re.findall(r"\w+", strip_comments(it.code))):
                if it.kind != "define" and word != it.name and re.match(r"Rt[A-Z]", word):
                    users.setdefault(word, []).append(it.name)

    for library, short, path, page, code, intro, includes, items in headers:
        file = posixpath.basename(path)
        out = [GENERATED, "# %s\n\n" % file, "[%s](%s)\n\n" % (path, BLOB + path)]
        intro = re.sub(r"^%s - " % re.escape(file), "", intro)
        intro = re.sub(r"(?m)^(SPDX-License-Identifier|Copyright).*\n?", "", intro)
        text = blocks(intro, names, page)
        out.append(text[:1].upper() + text[1:] + "\n")
        out.append('```c\n#include "%s/%s"\n```\n\n' % (short, file))
        defines = [it for it in items if it.kind == "define"]
        if defines:
            out.append("## Constants { #constants }\n\n| Name | Value | |\n|---|---|---|\n")
            for it in defines:
                out.append("| [`%s`](%s#L%d) | `%s` | %s |\n" % (
                    it.name, BLOB + path, it.line, it.code, inline(it.doc, names, page)))
            out.append("\n")
        for title, kinds in (("Types", ("type", "enum")), ("Functions", ("function",))):
            chosen = [it for it in items if it.kind in kinds]
            if not chosen:
                continue
            out.append("## %s\n\n" % title)
            for it in chosen:
                out.append("### `%s` { #%s }\n\n" % (it.name, it.anchor))
                text, params, result = function_doc(it.doc)
                out.append(blocks(text, names, page) + "\n")
                out.append("```c\n%s\n```\n\n" % it.code)
                if params:
                    out.append("| Parameter | |\n|---|---|\n")
                    out += ["| `%s` | %s |\n" % (n, inline(d, names, page)) for n, d in params]
                    out.append("\n")
                if result:
                    out.append("**Returns** %s\n\n" % inline(result, names, page))
                uses = sorted({w for w in re.findall(r"\bRt[A-Z]\w+", strip_comments(it.code))
                               if w != it.name and w in names})
                if uses:
                    out.append("Uses %s.\n\n" % ", ".join(code_link(w, names, page) for w in uses))
                if it.name in users:
                    out.append("Used by %s.\n\n" % ", ".join(
                        code_link(w, names, page) for w in sorted(set(users[it.name]))))
                where = "[Declared at line %d](%s#L%d)" % (it.line, BLOB + path, it.line)
                if it.name in code:
                    f, n, body = code[it.name]
                    out.append("%s, [written in %s](%s#L%d).\n\n" % (where, f, BLOB + f, n))
                    out.append(fold("Source", "c", body))
                else:
                    if it.kind == "function" and "static inline" not in it.code:
                        print("no definition found for " + it.name, file=sys.stderr)
                    out.append(where + ".\n\n")
        write(page, "".join(out))
    c_index(headers, names)
    return headers


def c_index(headers, names):
    page = "reference/c/index.md"
    out = [GENERATED, "# C libraries\n\n"]
    for library, short in dict((h[0], h[1]) for h in headers).items():
        out.append("## %s\n\n| Header | |\n|---|---|\n" % library)
        for h in headers:
            if h[0] == library:
                about = re.sub(r"^\S+\.h - ", "", h[5].split("\n\n")[0])
                out.append("| [%s](%s) | %s |\n" % (posixpath.basename(h[2]), posixpath.basename(h[3]),
                                                    inline(" ".join(about.split()), names, page)))
        out.append("\n")
    files = {posixpath.basename(h[2]) for h in headers}
    edges = [(posixpath.basename(h[2]), inc) for h in headers for inc in h[6] if inc in files]
    out.append("## Which header includes which\n\n")
    out.append(mermaid(edges, lambda n: "blue") + "\n")
    for title, kinds in (("All functions", ("function",)), ("All types", ("type",))):
        out.append("## %s\n\n| Name | |\n|---|---|\n" % title)
        for it in sorted((it for h in headers for it in h[7] if it.kind in kinds),
                         key=lambda it: it.name.lower()):
            out.append("| %s | %s |\n" % (code_link(it.name, names, page), inline(
                first_sentence(function_doc(it.doc)[0]), names, page)))
        out.append("\n")
    write(page, "".join(out))


# ---------------------------------------------------------------- the TypeScript library

# typedoc's numbers for the kinds of declarations (ReflectionKind)
ENUM, VARIABLE, FUNCTION, CLASS, INTERFACE = 8, 32, 64, 128, 256
KIND_NAMES = {ENUM: "enum", VARIABLE: "constant", FUNCTION: "function", CLASS: "class",
              INTERFACE: "interface", 2097152: "type"}
WEB_GROUPS = {"terminal": "Terminal", "emulators": "Emulators", "buffer": "Buffer", "parser": "Parser",
              "keyboard": "Keyboard", "renderer": "Drawing", "fonts": "Fonts", "features": "Features"}


def typedoc():
    target = os.path.join(OUT, "typedoc.json")
    subprocess.run(["npx", "--no-install", "typedoc", "--json", target, "--readme", "none",
                    "--excludePrivate", "--excludeExternals", "--logLevel", "Error",
                    "shared/index.ts"], cwd=os.path.join(ROOT, "src", "web"), check=True)
    with open(target, encoding="utf-8") as fh:
        return json.load(fh)["children"]


def source_block(lines, first):
    """The lines of the declaration that starts at line number first. The end is found by the
    indentation, which the whole of src/web/shared/ keeps."""
    start = first - 1
    pad = re.match(r"\s*", lines[start]).group(0)
    end = start
    while True:
        text = "\n".join(lines[start:end + 1])
        if text.rstrip().endswith((";", "}", ",")) and all(
                text.count(a) == text.count(b) for a, b in ("{}", "()", "[]")):
            break
        if end > start and re.match(re.escape(pad) + r"[}\]]", lines[end]):
            break
        end += 1
        if end >= len(lines):
            errors.append("no end found for: " + lines[start].strip())
            return lines[start:start + 1]
    return [s[len(pad):] if s.startswith(pad) else s for s in lines[start:end + 1]]


def signature(block):
    """The head of a function: the lines before its body."""
    depth = 0
    for i, line in enumerate(block):
        depth += line.count("(") - line.count(")")
        if depth == 0 and line.rstrip().endswith("{"):
            return block[:i] + [line.rstrip()[:-1].rstrip()]
        if depth == 0 and i == 0 and len(block) == 1:
            return [re.sub(r"\s*\{.*\}$", "", line)] if "(" in line else block
    return block


def references(node, found):
    """The ids of every type of this library that a declaration names."""
    if isinstance(node, dict):
        if node.get("type") == "reference" and isinstance(node.get("target"), int):
            found.add(node["target"])
        for key, value in node.items():
            if key not in ("comment", "extendedBy", "implementedBy", "inheritedFrom", "overwrites"):
                references(value, found)
    elif isinstance(node, list):
        for value in node:
            if not (isinstance(value, dict) and (value.get("flags") or {}).get("isInherited")):
                references(value, found)


def ts_comment(node):
    """(text, {parameter: text}, returns, deprecated) of a declaration or its first signature."""
    heads = node.get("signatures") or [node.get("getSignature") or node.get("setSignature") or node]
    comment = node.get("comment") or heads[0].get("comment") or {}

    def plain(parts):
        return "".join("`%s`" % p["text"].strip("`") if p["kind"] != "text" else p["text"]
                       for p in parts)

    tags = {t["tag"]: plain(t["content"]) for t in comment.get("blockTags", [])}
    params = {p["name"]: plain(p["comment"]["summary"])
              for p in heads[0].get("parameters", []) if p.get("comment")}
    # typedoc keeps the one space after the * of a continued line
    text = re.sub(r"(?m)^ (?! )", "", plain(comment.get("summary", [])))
    return text, params, tags.pop("@returns", ""), tags.pop("@deprecated", None), tags


def web_reference():
    exports = typedoc()
    ids, names, pages = {}, {}, {}
    for d in exports:
        file = d["sources"][0]["fileName"]
        page = "reference/web/%s.md" % posixpath.basename(file)[:-3]
        if pages.setdefault(page, (file, []))[0] != file:
            errors.append("two source files give the page " + page)
        pages[page][1].append(d)
        ids[d["id"]] = d["name"]
        names[d["name"]] = page + "#" + d["name"]
    uses, users = {}, {}
    for d in exports:
        found = set()
        references(d, found)
        uses[d["name"]] = sorted(ids[i] for i in found if i in ids and ids[i] != d["name"])
        for n in uses[d["name"]]:
            users.setdefault(n, []).append(d["name"])

    empty = 0
    for page, (file, decls) in pages.items():
        path = WEB + file
        lines = read(path).split("\n")
        out = [GENERATED, "# %s\n\n" % posixpath.basename(file)[:-3],
               "[%s](%s)\n\n" % (path, BLOB + path)]
        about = file_comment(path)
        if about:
            out.append(blocks(about, names, page) + "\n")
        for d in sorted(decls, key=lambda d: d["sources"][0]["line"]):
            text, params, returns, deprecated, tags = ts_comment(d)
            if about and text.split() == about.split():
                text = ""
            first = d["sources"][0]["line"]
            block = source_block(lines, first)
            out.append("## %s `%s` { #%s }\n\n" % (KIND_NAMES[d["kind"]].capitalize(), d["name"], d["name"]))
            out.append(blocks(text, names, page) + "\n")
            for label, key in (("Extends", "extendedTypes"), ("Extended by", "extendedBy"),
                               ("Implements", "implementedTypes"), ("Implemented by", "implementedBy")):
                if d.get(key):
                    out.append("%s %s.\n\n" % (label, ", ".join(
                        code_link(t["name"], names, page) for t in d[key])))
            if uses[d["name"]]:
                out.append("Uses %s.\n\n" % ", ".join(code_link(n, names, page) for n in uses[d["name"]]))
            if d["name"] in users:
                out.append("Used by %s.\n\n" % ", ".join(code_link(n, names, page) for n in sorted(users[d["name"]])))
            if d["kind"] == CLASS:
                members = [m for m in d.get("children", []) if not m["flags"].get("isInherited")
                           and not m["flags"].get("isProtected") and m.get("sources")
                           and m["sources"][0]["fileName"] == file]
                out.append("```ts\n%s\n```\n\n" % "\n".join(signature(block)))
                out.append("[Line %d](%s#L%d).\n\n" % (first, BLOB + path, first))
                for m in sorted(members, key=lambda m: m["sources"][0]["line"]):
                    empty += 0 if ts_member(out, d, m, lines, path, names, page) else 1
            elif d["kind"] == FUNCTION:
                out.append("```ts\n%s\n```\n\n" % "\n".join(signature(block)))
                ts_details(out, params, returns, deprecated, names, page)
                out.append("[Line %d](%s#L%d).\n\n" % (first, BLOB + path, first))
                out.append(fold("Source", "ts", block))
            else:
                out.append("[Line %d](%s#L%d).\n\n" % (first, BLOB + path, first))
                if len(block) > 60:
                    out.append(fold("Source", "ts", block))
                else:
                    out.append("```ts\n%s\n```\n\n" % "\n".join(block))
        write(page, "".join(out))
    if empty:
        print("%d public members of TypeScript classes have no comment" % empty, file=sys.stderr)
    return web_index(exports, pages, names)


def file_comment(path):
    """The comment at the top of a .ts file, when a blank line parts it from the first
    declaration: it is about the file. typedoc drops it, or gives it to whatever comes first."""
    m = re.match(r"(/\*\*.*?\*/)[ \t]*\n(?=\s*\n|import\b)", read(path), re.S)
    return comment_text(m.group(1)) if m else ""


def ts_member(out, owner, m, lines, path, names, page):
    text, params, returns, deprecated, _ = ts_comment(m)
    n = m["sources"][0]["line"]
    block = source_block(lines, n)
    out.append("### `%s` { #%s.%s }\n\n" % (m["name"], owner["name"], m["name"]))
    out.append(blocks(text, names, page) + "\n")
    head = signature(block)
    out.append("```ts\n%s\n```\n\n" % "\n".join(head))
    ts_details(out, params, returns, deprecated, names, page)
    out.append("[Line %d](%s#L%d).\n\n" % (n, BLOB + path, n))
    if len(block) > 1 and head != block:
        out.append(fold("Source", "ts", block))
    return bool(text)


def ts_details(out, params, returns, deprecated, names, page):
    if deprecated is not None:
        out.append("**Do not use in new code.** %s\n\n" % inline(" ".join(deprecated.split()), names, page))
    if params:
        out.append("| Parameter | |\n|---|---|\n")
        out += ["| `%s` | %s |\n" % (k, inline(" ".join(v.split()), names, page)) for k, v in params.items()]
        out.append("\n")
    if returns:
        out.append("**Returns** %s\n\n" % inline(" ".join(returns.split()), names, page))


def web_index(exports, pages, names):
    page = "reference/web/index.md"
    out = [GENERATED, "# Web library\n\nWhat `@retroterm/web` exports. How to use it in a page: "
           "[the web library](../../docs/web-library.md).\n\n"
           "Private and protected members are left out; the source links lead to them.\n\n"]
    nav = []
    for group in list(WEB_GROUPS) + sorted({f.split("/")[0] for f, _ in pages.values()} - set(WEB_GROUPS)):
        chosen = sorted((p for p, (f, _) in pages.items() if f.split("/")[0] == group), key=str.lower)
        if not chosen:
            continue
        title = WEB_GROUPS.get(group, group.capitalize())
        nav.append((title, chosen))
        out.append("## %s\n\n| Name | Kind | |\n|---|---|---|\n" % title)
        for p in chosen:
            about = file_comment(WEB + pages[p][0])
            for d in pages[p][1]:
                text = ts_comment(d)[0]
                if d["name"] == posixpath.basename(p)[:-3]:
                    text = text or about
                elif text.split() == about.split():
                    text = ""
                out.append("| %s | %s | %s |\n" % (code_link(d["name"], names, page), KIND_NAMES[d["kind"]],
                           inline(first_sentence(text), names, page)))
        out.append("\n")
    known = {d["name"] for d in exports}
    edges = [(t["name"], d["name"]) for d in exports for t in d.get("extendedTypes", []) if t["name"] in known]
    if edges:
        out.append("## Which class extends which\n\nThe class at the start of an arrow is the base "
                   "of the one at its end.\n\n")
        bases = {a for a, _ in edges}
        out.append(mermaid(edges, lambda n: "blue" if n in bases else "teal"))
    write(page, "".join(out))
    return nav


# ---------------------------------------------------------------- the page tree

def title_of(page):
    m = re.search(r"(?m)^# (.+)$", read(page))
    if m is None:
        errors.append(page + " has no # title")
        return page
    return m.group(1).replace("`", "")


def write_config(pages, headers, web_nav):
    q = json.dumps
    out = ["# written by docs/site/gen_docs.py", "INHERIT: ../../docs/site/mkdocs.yml",
           "docs_dir: docs", "nav:", "  - Home: README.md", "  - API reference:",
           "      - Overview: reference/index.md", "      - C libraries:",
           "          - All functions and types: reference/c/index.md"]
    out += ["          - %s: %s" % (q(posixpath.basename(h[2])), h[3]) for h in headers]
    out += ["      - Web library:", "          - All classes: reference/web/index.md"]
    for title, files in web_nav:
        out.append("          - %s:" % q(title))
        out += ["              - %s: %s" % (q(posixpath.basename(f)[:-3]), f) for f in files]
    # the guides come before the reference in the tree
    tree = ["  - %s:\n%s" % (q(title), "\n".join("      - %s: %s" % (q(title_of(f)), site_path(f)) for f in files))
            for title, files in pages.sections]
    at = out.index("  - API reference:")
    out[at:at] = tree[:1]
    out += tree[1:]
    with open(os.path.join(OUT, "mkdocs.yml"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(out) + "\n")


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(DOCS)
    tracked = tracked_files()
    pages = Pages(tracked)
    for page in sorted(pages.on):
        pages.copy(page)
    for f in ("src/shared/assets/ndtermx.svg", "src/shared/assets/ndtermx.ico",
              "docs/site/extra.css"):
        copy_file(f)
    headers = c_reference(tracked)
    web_nav = web_reference()
    write("reference/index.md", GENERATED + "# API reference\n\n"
          "Made from the comments in the source.\n\n"
          "- [C libraries](c/index.md): the terminal, its keyboards and drawing, and the "
          "connections to a host. All functions and types in one list.\n"
          "- [Web library](web/index.md): the TypeScript classes of `@retroterm/web`.\n")
    write_config(pages, headers, web_nav)
    for e in errors:
        print("ERROR: " + e, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
