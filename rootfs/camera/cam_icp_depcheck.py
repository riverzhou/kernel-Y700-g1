#!/usr/bin/env python3
"""Static dependency scan for the SM8250 camera techpack against mainline.

Usage: cam_icp_depcheck.py <reference-techpack-camera-dir> <mainline-linux-dir>

This is a read-only feasibility check.  It does not compile or load anything.
It reports camera headers that exist in neither tree after resolving relative
includes, plus the file/line scale of the downstream camera stack.
"""
import collections
import os
import re
import sys

INC_RE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')


def index_basenames(base):
    index = collections.defaultdict(list)
    for root, _, files in os.walk(base):
        for f in files:
            index[f].append(os.path.join(root, f))
    return index


def main(ref, mainline):
    files = []
    for sub in ('drivers', 'include'):
        for root, _, fs in os.walk(os.path.join(ref, sub)):
            for f in fs:
                if f.endswith(('.c', '.h')):
                    files.append(os.path.join(root, f))
    ref_names = index_basenames(ref)
    main_names = collections.defaultdict(list)
    for base in ('include', 'arch/arm64/include'):
        for k, v in index_basenames(os.path.join(mainline, base)).items():
            main_names[k].extend(v)
    missing = collections.Counter()
    missing_files = collections.defaultdict(set)
    total_lines = 0
    for f in files:
        with open(f, encoding='utf-8', errors='replace') as fh:
            lines = fh.readlines()
        total_lines += len(lines)
        for line in lines:
            m = INC_RE.match(line)
            if not m:
                continue
            name = m.group(2)
            b = os.path.basename(name)
            if b in ref_names or b in main_names:
                continue
            missing[name] += 1
            missing_files[name].add(os.path.relpath(f, ref))
    print(f'files={len(files)} lines={total_lines}')
    print(f'missing_header_names={len(missing)} refs={sum(missing.values())}')
    for name, count in missing.most_common():
        print(f'{count:4} {name}')
    print('files_with_missing_headers=')
    all_files = sorted({f for fs in missing_files.values() for f in fs})
    for f in all_files:
        print(f)
    print('cam_icp_file_count=',
          sum(1 for f in files if '/cam_icp/' in f or f.endswith('/cam_icp')))
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
