#!/usr/bin/env python3
"""List FORK:/UPSTREAM: lines whose enclosing function differs between two versions of a file.

Usage: fork_lines_by_function.py <ours.c> <result.c>

After a fork-delta apply (`patch --fuzz=0`), a hunk whose context occurs twice in the file can
land in the wrong function. Run this on the pre-merge file and the resolved one: every line it
prints must be a change you made on purpose (a fork edit you moved to where upstream moved the
logic). "-" lines exist only in ours, "+" lines only in the result.
"""
import re
import sys
from collections import Counter

# A function definition: a line starting at column 0 with a return type, a name and "(",
# not ending in ";" (that would be a prototype).
FUNC = re.compile(r'^(?!#|//|\s|typedef|return)[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\(')


def scan(path):
    current = '<file scope>'
    found = Counter()
    for line in open(path, errors='replace'):
        m = FUNC.match(line)
        if m and not line.rstrip().endswith(';'):
            current = m.group(1)
        if 'FORK' in line or 'UPSTREAM:' in line:
            found[(current, line.strip())] += 1
    return found


def main():
    ours, result = scan(sys.argv[1]), scan(sys.argv[2])
    for key in sorted(set(ours) | set(result)):
        if ours[key] != result[key]:
            sign = '-' if ours[key] > result[key] else '+'
            print(sign, key[0], '|', key[1][:120])


if __name__ == '__main__':
    main()
