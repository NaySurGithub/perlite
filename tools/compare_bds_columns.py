#!/usr/bin/env python3
"""Strict positional primary-block comparison against BDS Script API fixtures.

Counts include air; non-air and structure-marker scores are reported separately.
Markers are a deliberately limited proxy for construction, not all structure blocks.
"""
import argparse
import collections
import json
from pathlib import Path

Y_RANGES = {'overworld': (-64, 320), 'nether': (0, 128), 'the_end': (0, 256)}
AIR = 'minecraft:air'


def load_reference(path):
    fixture = json.loads(path.read_text(encoding='utf-8'))
    dimension = fixture.get('dimension', 'overworld')
    if dimension not in Y_RANGES:
        raise ValueError('invalid dimension')
    ymin, ymax = Y_RANGES[dimension]
    if tuple(fixture.get('y_range', (ymin, ymax))) != (ymin, ymax):
        raise ValueError('incorrect dimension height range')
    reference = {}
    for x, z, runs in fixture['columns']:
        for lo, hi, name in runs:
            if not ymin <= lo <= hi < ymax:
                raise ValueError('invalid BDS run')
            for y in range(lo, hi + 1):
                if (x, y, z) in reference:
                    raise ValueError('duplicate reference position')
                reference[x, y, z] = name
    step = fixture.get('column_step', 4)
    if step not in (1, 2, 4):
        raise ValueError('invalid column step')
    cx, cz = fixture['chunk']
    expected = {(cx*16+x, y, cz*16+z) for x in range(0,16,step) for z in range(0,16,step) for y in range(ymin,ymax)}
    if set(reference) != expected:
        raise ValueError(f'expected exactly {len(expected):,} reference positions')
    return fixture, reference


def load_actual(path):
    actual = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        x, y, z, name = line.split()
        key = (int(x), int(y), int(z))
        if key in actual:
            raise ValueError('duplicate Perlite position')
        actual[key] = name
    return actual


def structure_marker(fixture, block):
    # Use the same marker predicate for both worlds, so incorrect extra structures
    # cannot inflate the score. Some markers may also occur naturally.
    name = block.removeprefix('minecraft:')
    return (name in fixture.get('structure_marker_ids', ()) or
            any(name.endswith(s) for s in fixture.get('structure_marker_suffixes', ())))


def compare(fixture, reference, actual):
    if reference.keys() != actual.keys():
        raise ValueError(f'expected exactly the same {len(reference):,} positions in both files')
    diff = collections.Counter((want, actual[key]) for key, want in reference.items() if want != actual[key])
    nonair = [key for key, block in reference.items() if block != AIR]
    out = {'positions': len(reference), 'matched': len(reference)-sum(diff.values()),
           'nonair': len(nonair), 'nonair_matched': sum(reference[k]==actual[k] for k in nonair)}
    if fixture.get('dimension') == 'nether':
        # Solid/open occupancy is a coarse proxy; air and lava are open, all
        # other primary identifiers (including vegetation) count as occupied.
        open_ids = {AIR, 'minecraft:lava', 'minecraft:flowing_lava'}
        bedrock = 'minecraft:bedrock'
        union_bedrock = {k for k in reference if reference[k] == bedrock or actual[k] == bedrock}
        out.update(occupancy_positions=len(reference),
                   occupancy_matched=sum((reference[k] in open_ids) == (actual[k] in open_ids) for k in reference),
                   bedrock_positions=len(union_bedrock),
                   bedrock_matched=sum(reference[k] == actual[k] for k in union_bedrock))
    if fixture.get('structure'):
        expected = {k for k,v in reference.items() if structure_marker(fixture,v)}
        generated = {k for k,v in actual.items() if structure_marker(fixture,v)}
        union = expected | generated
        out.update(marker_positions=len(union), marker_matched=sum(reference[k]==actual[k] for k in union),
                   marker_reference=len(expected), marker_reference_matched=sum(reference[k]==actual[k] for k in expected),
                   marker_extras=len(generated-expected))
    return out, diff


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference', type=Path)
    p.add_argument('perlite', type=Path)
    p.add_argument('--report-only', action='store_true')
    args = p.parse_args()
    try:
        fixture, reference = load_reference(args.reference)
        result, diff = compare(fixture, reference, load_actual(args.perlite))
    except (ValueError, KeyError, OSError) as e:
        p.error(str(e))
    print(f"BDS {fixture['server_version']}, {fixture.get('dimension','overworld')}, seed {fixture['seed']}, chunk {fixture['chunk']}")
    print(f"Exact primary identifiers: {result['matched']}/{result['positions']}; mismatches: {result['positions']-result['matched']}")
    print(f"Non-air BDS positions: {result['nonair_matched']}/{result['nonair']}")
    if 'marker_positions' in result:
        print(f"Construction-marker union: {result['marker_matched']}/{result['marker_positions']}; BDS reference markers matched: {result['marker_reference_matched']}/{result['marker_reference']}; extra marker positions: {result['marker_extras']}")
    for (want, got), count in diff.most_common(20):
        print(f"{count:5}  BDS {want} -> Perlite {got}")
    return 0 if args.report_only or result['matched']==result['positions'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
