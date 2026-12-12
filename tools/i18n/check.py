#!/usr/bin/env python3
"""Lists the display texts of the plugin and checks them against data/locale/en-US.tsv.

Display texts are the string literals wrapped in tl("...") (adjacent literals joined, as the compiler does),
the Japanese literals of the tables marked with `// i18n: table` (up to the closing "};") and of the lines
marked with `// i18n: key` (translated where they are shown).

    check.py <repo>            report missing and unused entries; exit 1 when an entry is missing, when an English
                               text contains Japanese, or when it contains "&" (Qt reads it as a shortcut marker)
    check.py <repo> --keys     print every key (one per line, escaped as in the table)
"""
import pathlib
import re
import sys

JP = re.compile(r'[\u3040-\u30ff\u4e00-\u9fff\uff01-\uff5e\u3000-\u303f]')
ESC = {"n": "\n", "t": "\t", "\\": "\\", '"': '"', "'": "'"}


def c_unescape(body):
    out, i = [], 0
    while i < len(body):
        ch = body[i]
        if ch == "\\":
            out.append(ESC.get(body[i + 1], body[i + 1]))
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def tsv_escape(text):
    return text.replace("\\", "\\\\").replace("\n", "\\n").replace("\t", "\\t")


def tsv_unescape(text):
    out, i = [], 0
    while i < len(text):
        if text[i] == "\\" and i + 1 < len(text):
            out.append({"n": "\n", "t": "\t", "\\": "\\"}[text[i + 1]])
            i += 2
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


LIT = r'"((?:[^"\\\n]|\\.)*)"'
CALL = re.compile(r'(?<![A-Za-z0-9_])tl\(\s*(' + LIT + r'(?:\s*' + LIT + r')*)\s*\)')


def strip_comments(s):
    out, i, n = [], 0, len(s)
    while i < n:
        if s.startswith("//", i):
            j = s.find("\n", i)
            j = n if j < 0 else j
            out.append(s[i:j] if "i18n:" in s[i:j] else "")
            i = j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif s[i] == '"':
            j = i + 1
            while s[j] != '"':
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        elif s[i] == "'":
            j = i + 1
            while s[j] != "'":
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


def keys(repo):
    found = {}
    for p in sorted((repo / "src").rglob("*.[ch]pp")):
        s = strip_comments(p.read_text())
        rel = str(p.relative_to(repo))
        for m in CALL.finditer(s):
            text = "".join(c_unescape(b) for b in re.findall(LIT, m.group(1)))
            found.setdefault(text, rel)
        # Tables marked `// i18n: table`: every Japanese literal up to the closing "};".
        for m in re.finditer(r"// i18n: table", s):
            end = s.find("};", m.end())
            for b in re.findall(LIT, s[m.end():end]):
                text = c_unescape(b)
                if JP.search(text):
                    found.setdefault(text, rel)
        # Lines marked `// i18n: key`: their Japanese literals.
        for line in s.split("\n"):
            if "// i18n: key" in line:
                for b in re.findall(LIT, line.split("// i18n: key")[0]):
                    text = c_unescape(b)
                    if JP.search(text):
                        found.setdefault(text, rel)
    return found


def table(repo):
    out = {}
    for line in (repo / "data/locale/en-US.tsv").read_text().split("\n"):
        if not line or line.startswith("#"):
            continue
        ja, en = line.split("\t", 1)
        out[tsv_unescape(ja)] = tsv_unescape(en)
    return out


def main():
    repo = pathlib.Path(sys.argv[1])
    k = keys(repo)
    if "--keys" in sys.argv:
        for text in k:
            print(tsv_escape(text))
        return 0
    t = table(repo)
    missing = [x for x in k if x not in t]
    unused = [x for x in t if x not in k]
    left_jp = [x for x in k if x in t and JP.search(t[x])]
    amp = [x for x in k if x in t and "&" in t[x]]
    print(f"keys {len(k)}, translated {len(k) - len(missing)}, missing {len(missing)}, unused {len(unused)}, "
          f"english containing Japanese {len(left_jp)}, containing & {len(amp)}")
    for x in missing:
        print("missing:", tsv_escape(x), "(" + k[x] + ")")
    for x in unused:
        print("unused:", tsv_escape(x))
    for x in left_jp:
        print("japanese in english:", tsv_escape(x))
    for x in amp:
        print("& in english:", tsv_escape(x))
    return 1 if missing or left_jp or amp else 0


if __name__ == "__main__":
    sys.exit(main())
