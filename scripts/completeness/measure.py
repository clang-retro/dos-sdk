#!/usr/bin/env python3
"""Measure the completeness of the DOS sysroot against a reference API.

Refer to docs/completeness.md for the method. Usage:

    scripts/completeness/measure.py --toolchain DIR [--model small]
        [--reference FILE] [--markdown] [--missing]

DIR is an extracted clang-retro toolchain package. The script uses its
clang, its llvm-nm and its i8086-msdos sysroot.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def parse_reference(path):
    """Read the reference file. Return a list of areas.

    Each area is a dict with the keys "id", "title" and "entries". Each
    entry is a (header, name) tuple. The function removes duplicate
    entries in one area.
    """
    areas = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            m = re.match(r"^\[(\S+)\]\s+(.*)$", line)
            if m:
                areas.append({"id": m.group(1), "title": m.group(2),
                              "entries": []})
                continue
            header, _, names = line.partition(":")
            for name in names.split():
                entry = (header.strip(), name)
                if entry not in areas[-1]["entries"]:
                    areas[-1]["entries"].append(entry)
    return areas


def library_symbols(nm, libdir):
    """Return the set of symbols that the libraries in LIBDIR define."""
    files = [os.path.join(libdir, f) for f in sorted(os.listdir(libdir))
             if f.endswith((".a", ".obj"))]
    out = subprocess.run([nm, "--defined-only", "--format=just-symbols"]
                         + files, capture_output=True, text=True).stdout
    return {s.strip() for s in out.splitlines()
            if s.strip() and not s.endswith(":")}


def make_probe(header, names):
    """Write C source that uses each name in NAMES from HEADER.

    Return the source text and a dict that maps each line number to the
    name on that line. A macro gives a variable. Any other name gives a
    global pointer that refers to the name, so the compiler must find a
    declaration and the object must refer to the symbol.
    """
    lines = ["#include <%s>" % header]
    where = {}
    for i, name in enumerate(names):
        lines.append("#ifdef %s" % name)
        lines.append("int __probe_macro_%d;" % i)
        lines.append("#else")
        where[len(lines) + 1] = name
        lines.append("__typeof__(&%s) volatile __probe_%d = &%s;"
                     % (name, i, name))
        lines.append("#endif")
    return "\n".join(lines) + "\n", where


def compile_probe(clang, cflags, source, outpath):
    """Compile SOURCE to LLVM IR at OUTPATH. Return (ok, diagnostics)."""
    with tempfile.NamedTemporaryFile("w", suffix=".c", delete=False) as f:
        f.write(source)
        src = f.name
    try:
        r = subprocess.run([clang] + cflags +
                           ["-S", "-emit-llvm", "-O0", "-ferror-limit=0",
                            "-w", "-o", outpath, src],
                           capture_output=True, text=True)
        return r.returncode == 0, r.stderr.replace(src, "probe.c")
    finally:
        os.unlink(src)


def check_header(clang, cflags, header, names, syms):
    """Check the NAMES of one HEADER. Return a dict name -> reason.

    The reason is None when the name is present. Otherwise it is
    "no header", "not declared" or "no definition".
    """
    result = {}
    with tempfile.TemporaryDirectory() as tmp:
        ir = os.path.join(tmp, "probe.ll")
        ok, err = compile_probe(clang, cflags, "#include <%s>\n" % header, ir)
        if not ok:
            return {n: "no header" for n in names}
        todo = list(names)
        source, where = make_probe(header, todo)
        ok, err = compile_probe(clang, cflags, source, ir)
        if not ok:
            for m in re.finditer(r"^probe\.c:(\d+):\d+: error", err, re.M):
                name = where.get(int(m.group(1)))
                if name:
                    result[name] = "not declared"
            todo = [n for n in todo if n not in result]
            source, where = make_probe(header, todo)
            ok, err = compile_probe(clang, cflags, source, ir)
            if not ok:
                sys.exit("probe of <%s> does not compile:\n%s" % (header, err))
        with open(ir, encoding="utf-8") as f:
            text = f.read()
        external = set(re.findall(r'^declare [^@]*@"?\\?0?1?([\w$]+)"?\(',
                                  text, re.M))
        external |= set(re.findall(r'^@"?([\w$]+)"? = external ', text, re.M))
        for name in todo:
            # A macro, or an inline definition in the header, is present.
            # An external reference needs a library definition.
            if name in external and name not in syms \
                    and "_" + name not in syms:
                result[name] = "no definition"
            else:
                result[name] = None
    return result


def measure(args):
    """Measure each area. Return the areas with their results."""
    tc = os.path.abspath(args.toolchain)
    clang = os.path.join(tc, "bin", "clang")
    nm = os.path.join(tc, "bin", "llvm-nm")
    cflags = ["--target=i8086-pc-msdos",
              "--sysroot=" + os.path.join(tc, "i8086-msdos"),
              "-mcmodel=" + args.model,
              # The far-pointer overloads make "&name" ambiguous.
              "-D__I86_NO_OVERLOADS"]
    syms = library_symbols(nm, os.path.join(tc, "i8086-msdos", "lib",
                                            args.model))
    areas = parse_reference(args.reference)
    cache = {}
    for area in areas:
        byheader = {}
        for header, name in area["entries"]:
            byheader.setdefault(header, []).append(name)
        for header, names in byheader.items():
            need = [n for n in names if (header, n) not in cache]
            if need:
                for n, why in check_header(clang, cflags, header, need,
                                           syms).items():
                    cache[(header, n)] = why
        area["results"] = [(h, n, cache[(h, n)]) for h, n in area["entries"]]
    return areas


def percent(have, total):
    """Return HAVE / TOTAL as a whole percent, rounded down."""
    return 100 * have // total if total else 0


def report(areas, markdown, missing):
    """Print the result table and, if MISSING, the missing names."""
    rows = []
    have_all = total_all = 0
    for a in areas:
        have = sum(1 for r in a["results"] if r[2] is None)
        total = len(a["results"])
        have_all += have
        total_all += total
        rows.append((a["title"], have, total))
    if markdown:
        print("| Area | Present | Total | Completeness |")
        print("| --- | ---: | ---: | ---: |")
        for title, have, total in rows:
            print("| %s | %d | %d | %d%% |"
                  % (title, have, total, percent(have, total)))
        print("| **All areas** | **%d** | **%d** | **%d%%** |"
              % (have_all, total_all, percent(have_all, total_all)))
    else:
        for title, have, total in rows:
            print("%-70s %4d/%-4d %3d%%"
                  % (title, have, total, percent(have, total)))
        print("%-70s %4d/%-4d %3d%%"
              % ("All areas", have_all, total_all,
                 percent(have_all, total_all)))
    if missing:
        for a in areas:
            gone = [r for r in a["results"] if r[2] is not None]
            if not gone:
                continue
            print()
            print("### %s" % a["title"] if markdown else "== " + a["title"])
            print()
            byreason = {}
            for h, n, why in gone:
                byreason.setdefault((h, why), []).append(n)
            for (h, why), names in byreason.items():
                text = ", ".join("`%s`" % n if markdown else n for n in names)
                prefix = "- " if markdown else ""
                print("%s`<%s>`, %s: %s" % (prefix, h, why, text)
                      if markdown else "<%s>, %s: %s" % (h, why, text))


def main():
    """Parse the command line, measure and print the report."""
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--toolchain", required=True,
                   help="extracted clang-retro toolchain package")
    p.add_argument("--model", default="small",
                   help="memory model of the libraries to check")
    p.add_argument("--reference",
                   default=os.path.join(HERE, "reference.txt"))
    p.add_argument("--markdown", action="store_true")
    p.add_argument("--missing", action="store_true",
                   help="also list the missing names")
    args = p.parse_args()
    report(measure(args), args.markdown, args.missing)


if __name__ == "__main__":
    main()
