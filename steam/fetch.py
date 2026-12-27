"""Fetch apt's binary plan and the matching source packages from signed indices."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import shlex
import subprocess
from urllib.parse import unquote

import apt_pkg

apt = ["-c", str(Path("apt.conf").resolve())]
packages = Path(__file__).with_name("packages").read_text().split()
plan = subprocess.check_output(["apt-get", *apt, "--print-uris", "--download-only",
                                "--no-install-recommends", "-y", "install", *packages], text=True)
wanted = {unquote(shlex.split(line)[0]) for line in plan.splitlines() if line.startswith("'")}


def index(kind):
    for path in Path('apt/lists').glob('*_' + kind):
        repo = path.name.split('_dists_')[0].replace('_', '/')
        with path.open('rb') as stream:
            for record in apt_pkg.TagFile(stream):
                yield 'https://' + repo + '/', record


debs, sources, versions = {}, {}, set()
for base, record in index('Packages'):
    url = base + record['Filename']
    if url not in wanted:
        continue
    debs[url] = record['SHA256']
    source = record.get('Source', record['Package']).split()
    versions.add((source[0], source[1].strip('()') if len(source) > 1 else record['Version']))

if not wanted or wanted != debs.keys():
    raise ValueError(f'Incomplete binary metadata: {wanted - debs.keys()}')
for base, record in index('Sources'):
    key = (record['Package'], record['Version'])
    if key in versions:
        versions.remove(key)
        for line in record['Checksums-Sha256'].strip().splitlines():
            checksum, size, name = line.split()
            sources[base + record['Directory'] + '/' + name] = checksum
if versions:
    raise ValueError(f'Missing sources: {versions}')


def download(item):
    url, expected = item
    path = Path('debs' if url in debs else 'sources', url.split('/')[-1])
    for attempt in range(4):
        if attempt:
            subprocess.run(['curl', '--max-time', '600', '--connect-timeout', '15',
                            '-fsSL', url, '-o', str(path)])
        if path.is_file():
            with path.open('rb') as stream:
                if hashlib.file_digest(stream, 'sha256').hexdigest() == expected:
                    return str(path)
    raise RuntimeError('Failed to fetch ' + url)


print(f'{len(debs)} packages, {len(sources)} source files', flush=True)
with ThreadPoolExecutor(10) as pool:
    for name, data in [('files', debs), ('source-files', sources)]:
        Path(name + '.sha256').write_text(''.join(
            f'{data[url]}  {url}\n' for url in sorted(data)))
        paths = list(pool.map(download, data.items()))
        Path(name).write_text("\n".join(sorted(paths)) + "\n")
