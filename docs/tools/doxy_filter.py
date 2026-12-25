#!/usr/bin/env python3
r"""Doxygen INPUT_FILTER: turns the engine's plain '//' comments into doxygen comments.

Usage (by doxygen): doxy_filter.py <file>   -> filtered text on stdout. Source files are not edited.
 - A '//' block directly above a declaration (no blank line between) becomes '///'.
 - The block at the top of a file (before the first code, after '#pragma once') becomes one
   '/** @file name text */' block.
 - Blocks followed by a blank line, trailing comments after code and '//' in strings are left alone.
 - Files under engine/ go to the 'engine' group (the editor's to 'editor'), game/ to 'game' (docs/groups.dox).
 - Line numbers are preserved (except one extra line for files without a header comment).
"""
import re
import sys

LINE_COMMENT = re.compile(r"^\s*//(?!/)")


PLACEHOLDER = re.compile(r"<([A-Za-z_][\w .|-]*)>")


def safe(line):
    """Make one line of prose safe for doxygen: placeholders like <name> are not HTML, a lone
    backtick is not a code span."""
    if line.count("`") % 2:
        line = line.replace("`", "'")
    parts = line.split("`")  # even parts are outside code spans
    for k in range(0, len(parts), 2):
        parts[k] = PLACEHOLDER.sub(r"&lt;\1&gt;", parts[k]).replace("/*", "/ *")
    return "`".join(parts)


def convert(path, text):
    lines = text.split("\n")
    n = len(lines)
    out = list(lines)
    seen_code = False
    hdr_end = None
    i = 0
    while i < n:
        if LINE_COMMENT.match(lines[i]):
            j = i
            while j < n and LINE_COMMENT.match(lines[j]):
                j += 1
            nxt = lines[j].strip() if j < n else ""
            if not seen_code:  # file header: one /** @file ... */ block
                body = [safe(re.sub(r"^\s*//\s?", "", lines[k])).replace("*/", "* /") for k in range(i, j)]
                name = path.replace("\\", "/").rsplit("/", 1)[-1]
                body[0] = "/** @file %s %s" % (name, body[0])
                body[-1] += " */"
                out[i:j] = body
                hdr_end = j - 1
                seen_code = True
            elif nxt:  # attached to a declaration
                for k in range(i, j):
                    out[k] = re.sub(r"^(\s*)//", r"\1///", lines[k], count=1)
            i = j
            continue
        s = lines[i].strip()
        if s and not s.startswith("#pragma") and not s.startswith(("/*", "*")):
            seen_code = True
        i += 1

    norm = "/" + path.replace("\\", "/")
    if "/engine/src/editor/" in norm or "/dangine/editor/" in norm:
        group = "editor"
    else:
        group = "engine" if "/engine/" in norm else "game" if "/game/" in norm else None
    if group:
        opener = "/** @addtogroup %s */ /**@{*/" % group
        if hdr_end is not None:  # right after the file header: keeps line numbers
            out[hdr_end] += " " + opener
            out.append("/**@}*/")
        else:  # no header comment: one extra line at the top
            out = [opener] + out + ["/**@}*/"]
    return "\n".join(out)


def main(path):
    with open(path, encoding="utf-8", errors="replace", newline="") as f:
        text = f.read().replace("\r\n", "\n")
    if path.endswith((".h", ".cpp", ".hpp", ".inl")):
        text = convert(path, text)
    elif path.endswith(".md"):
        text = chr(10).join(safe(l) for l in text.split(chr(10)))
    sys.stdout.write(text)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    main(sys.argv[1])
