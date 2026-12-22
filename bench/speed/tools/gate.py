#!/usr/bin/env python3
"""Compare a speed.csv from run.sh with the baseline, and fail on a
regression.

    gate.py BASELINE.csv CURRENT.csv [--size PCT] [--work PCT]
            [--targets T1,T2,...]

A row is a regression when its file size grows by more than --size percent
(default 2) or its work (bus bytes, cycles or instructions) grows by more
than --work percent (default 3), or when it built in the baseline and does
not build now. Only the rows of the clang toolchain and of the given
targets are compared. A row that is in the baseline but was not run is
reported, but is not a failure. The exit status is 1 if there is a
regression.
"""
import argparse
import csv
import sys


def read_rows(path, targets):
    """Read a speed.csv file.

    path:    the file
    targets: the targets to keep
    Returns a dict from (target, kernel) to the row (a dict).
    """
    rows = {}
    with open(path, newline='') as f:
        for row in csv.DictReader(f):
            if row['toolchain'] == 'clang' and row['target'] in targets:
                rows[(row['target'], row['kernel'])] = row
    return rows


def change(old, new):
    """Return the change from old to new in percent, or None if a value is
    missing."""
    if not old or not new:
        return None
    return (int(new) - int(old)) * 100.0 / int(old)


def main():
    """Compare the two files, print a table and return the exit status."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('baseline')
    ap.add_argument('current')
    ap.add_argument('--size', type=float, default=2.0)
    ap.add_argument('--work', type=float, default=3.0)
    ap.add_argument('--targets', default='dos-small,dos-small-insns,cdi,bare68k')
    a = ap.parse_args()
    targets = a.targets.split(',')
    base = read_rows(a.baseline, targets)
    cur = read_rows(a.current, targets)

    failed = improved = 0
    print('| target | kernel | size | size % | work | work % | result |')
    print('|---|---|---|---|---|---|---|')
    for key in sorted(base):
        b = base[key]
        c = cur.get(key)
        if b['status'] != 'ok':
            continue
        if c is None:
            result, cs, cw, ds, dw = 'not run', '', '', None, None
        elif c['status'] != 'ok':
            result, cs, cw, ds, dw = 'FAIL: ' + c['status'], '', '', None, None
            failed += 1
        else:
            cs, cw = c['file'], c['work']
            ds, dw = change(b['file'], cs), change(b['work'], cw)
            bad = [n for n, d, lim in (('size', ds, a.size), ('work', dw, a.work))
                   if d is not None and d > lim]
            if bad:
                result = 'FAIL: ' + ' and '.join(bad)
                failed += 1
            elif (ds is not None and ds < -a.size) or (dw is not None and dw < -a.work):
                result = 'better'
                improved += 1
            else:
                result = 'ok'
        fmt = lambda d: '' if d is None else '%+.1f' % d
        print('| %s | %s | %s | %s | %s | %s | %s |' % (key[0], key[1], cs, fmt(ds), cw, fmt(dw), result))

    print()
    if failed:
        print('%d regressions. Make the code smaller or faster again, or, if the '
              'change is worth it, update the baseline (bench/speed/results/'
              'baseline.csv) in the same pull request.' % failed)
    if improved:
        print('%d results are better than the baseline: update '
              'bench/speed/results/baseline.csv to keep them.' % improved)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
