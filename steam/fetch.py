"""Download apt's package plan into a private build directory."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import shlex
from urllib.parse import unquote
import subprocess

apt = ["-c", str(Path("apt.conf").resolve())]
packages = Path(__file__).with_name("packages").read_text().split()
plan = subprocess.check_output(["apt-get", *apt, "--print-uris", "--download-only",
                                "--no-install-recommends", "-y", "install", *packages], text=True)
todo = [shlex.split(line) for line in plan.splitlines() if line.startswith("'")]
names = [name.split('_')[0]+(':'+name.split('_')[-1][:-4] if not name.endswith('_all.deb') else '')
         for _, name, _, _ in todo]
data = subprocess.check_output(['apt-cache', *apt, 'show', *names], text=True)
hashes = {}
for record in data.split('\n\n'):
    fields = dict(line.split(': ',1) for line in record.splitlines() if ': ' in line and not line.startswith(' '))
    if 'Filename' in fields:
        hashes[fields['Filename']] = fields['SHA256']

def download(row):
    url, name, size, _ = row
    path = Path('debs',name)
    expected = hashes[unquote(url.split('/ubuntu/')[1])]
    for mirror in [None, "archive.ubuntu.com", "au.archive.ubuntu.com", "archive.ubuntu.com"]:
        if mirror:
            subprocess.run(['curl','--max-time','100','--connect-timeout','8','-fsSL',
                            url.replace('archive.ubuntu.com',mirror),'-o',str(path)])
        if path.exists() and path.stat().st_size==int(size) and hashlib.sha256(path.read_bytes()).hexdigest()==expected:
            return str(path)
    raise RuntimeError('Failed to fetch '+name)

print('Packages:',len(todo),flush=True)
with ThreadPoolExecutor(10) as pool:
    paths = list(pool.map(download, sorted(todo,key=lambda row:-int(row[2]))))
Path("files").write_text("\n".join(sorted(paths))+"\n")
