#!/usr/bin/env python3
"""Compare an actual BDS observation file with bedrock_reference_columns output.

A match compares primary block identifiers only (not states or the liquid layer).
Strict by default: any difference makes the command exit nonzero.
"""
import argparse
import collections
import json
from pathlib import Path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference', type=Path)
    p.add_argument('perlite', type=Path)
    p.add_argument('--report-only', action='store_true')
    args = p.parse_args()
    fixture = json.loads(args.reference.read_text(encoding='utf-8'))
    reference = {}
    for x, z, runs in fixture['columns']:
        for lo, hi, name in runs:
            if not -64 <= lo <= hi < 320:
                p.error('invalid BDS run')
            for y in range(lo, hi + 1):
                if (x, y, z) in reference:
                    p.error('duplicate reference position')
                reference[x, y, z] = name
    actual = {}
    for line in args.perlite.read_text(encoding='utf-8').splitlines():
        x, y, z, name = line.split()
        key = (int(x), int(y), int(z))
        if key in actual:
            p.error('duplicate Perlite position')
        actual[key] = name
    if set(reference) != set(actual) or len(reference) != 6144:
        p.error('expected exactly the same 6,144 reference positions in both files')
    diff = collections.Counter((want, actual[key]) for key, want in reference.items() if want != actual[key])
    mismatched = sum(diff.values())
    underground = [key for key in reference if key[1] < 63]
    print(f"BDS {fixture['server_version']}, seed {fixture['seed']}, chunk {fixture['chunk']}")
    print(f"Exact primary identifiers: {len(reference)-mismatched}/{len(reference)}; mismatches: {mismatched}")
    print(f"Below y=63: {sum(reference[k]==actual[k] for k in underground)}/{len(underground)}")
    for (want, got), count in diff.most_common(20):
        print(f"{count:5}  BDS {want} -> Perlite {got}")
    return 0 if args.report_only or not mismatched else 1


if __name__ == '__main__':
    raise SystemExit(main())
