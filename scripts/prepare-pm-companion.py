#!/usr/bin/env python3
"""Prepare the optional PM companion build from a source archive or Git checkout."""
import argparse
from pathlib import Path
import shutil


def stage(source, dest):
    # Only build inputs. In particular, do not copy an existing build, checkout
    # metadata, privately supplied Windows binaries, or a generated font header.
    for name in ('Makefile', 'LICENSE'):
        if (source / name).is_file():
            shutil.copy2(source / name, dest / name)
    for path in source.glob('*.patch'):
        shutil.copy2(path, dest / path.name)
    folders = {
        'src': {'.c', '.h', '.S'},
        'scripts': {'.py', '.sh'},
        'patches': {'.patch'},
        'drivers': {'.c', '.h'},
        'dependencies': {'.patch', '.md'},
        'tests': {'.py', '.sh', '.c', '.S', '.h'},
        'test': {'.py', '.sh', '.c', '.C', '.S', '.h', '.RC', '.rc'},
        'tools': {'.py'},
    }
    for folder, ext in folders.items():
        directory = source / folder
        for path in directory.rglob('*'):
            rel = path.relative_to(source)
            if (not path.is_file() or any(p.startswith('.') or p == '__pycache__'
                                          for p in rel.parts)
                    or path.name in ('rasterfont-data.h', 'prepare-pm-companion.py')):
                continue
            if (path.suffix not in ext and path.name not in
                    ('Makefile', 'ELKS-COPYING', 'Microwindows-LICENSE')):
                continue
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path, help='new directory; never overwrites a previous build')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    variant = root / 'profiles' / 'pm-companion'
    dest = args.destination.resolve()
    if not (variant / 'src' / 'Makefile').is_file():
        parser.error('PM companion source overlay is missing')
    if root in dest.parents and dest.relative_to(root).parts[0] != 'build':
        parser.error('use an external destination or a new directory under build/')
    if dest.exists():
        parser.error('destination already exists')
    dest.mkdir(parents=True, exist_ok=False)
    stage(root, dest)
    stage(variant, dest)
    print(f'PM companion source prepared in {dest}')


if __name__ == '__main__':
    main()
