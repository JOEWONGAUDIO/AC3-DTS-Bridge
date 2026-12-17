#!/usr/bin/env python3
"""Check that every bundled Mach-O loads only bundled or Apple system libraries."""
import pathlib
import subprocess
import sys
root = pathlib.Path(sys.argv[1]).resolve()
magic = {bytes.fromhex(x) for x in ('feedface','feedfacf','cefaedfe','cffaedfe','cafebabe','bebafeca','cafebabf')}
checked = 0
errors = []
for path in root.rglob('*'):
    if not path.is_file() or path.is_symlink():
        continue
    with path.open('rb') as file:
        if file.read(4) not in magic:
            continue
    checked += 1
    text = subprocess.check_output(['otool','-L',str(path)], text=True)
    for line in text.splitlines():
        if not line.startswith('\t'):
            continue
        name = line.strip().split(' (compatibility version',1)[0]
        if name.startswith(('/System/Library/','/usr/lib/')):
            continue
        candidates=[]
        if name.startswith('@rpath/'):
            tail=name[len('@rpath/'):]
            candidates=[root/'Contents/Frameworks'/tail,root/'Contents/MacOS'/tail]
        elif name.startswith('@executable_path/'):
            candidates=[root/'Contents/MacOS'/name[len('@executable_path/'):]]
        elif name.startswith('@loader_path/'):
            candidates=[path.parent/name[len('@loader_path/'):]]
        if not any(item.exists() for item in candidates):
            errors.append(f'{path.relative_to(root)}: unresolved/external {name}')
if errors:
    print('\n'.join(errors))
    sys.exit(1)
print(f'PASS: {checked} Mach-O files; all non-system dependencies resolve inside the App')
