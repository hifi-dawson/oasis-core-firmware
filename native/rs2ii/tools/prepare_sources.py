"""Fetch or verify the pinned public full-player sources. Does not access a device."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request
import uuid

ROOT = Path(__file__).resolve().parents[2]
LOCK = Path(__file__).with_name('build-sources.json')


def verify_sources(git=None, fetch=False):
    git = git or shutil.which('git') or r'<path> Files\Git\cmd\git.exe'
    lock = json.loads(LOCK.read_text())
    base = ROOT / '.work/build-sources'
    base.mkdir(parents=True, exist_ok=True)
    records = []
    for item in lock['git']:
        target = ROOT / item['path']
        if not target.exists() and fetch:
            subprocess.run([git, '-c', 'http.sslBackend=openssl', 'clone', '--depth', '1',
                            '--branch', item['tag'], item['url'], str(target)], check=True)
        revision = subprocess.check_output([git, '-C', str(target), 'rev-parse', 'HEAD'], text=True).strip()
        changes = subprocess.check_output([git, '-C', str(target), 'status', '--porcelain'], text=True).strip()
        if revision != item['commit'] or changes:
            raise ValueError(f'{target} is not a clean copy of pinned commit {item["commit"]}')
        records.append({'path': item['path'], 'commit': revision})
    for item in lock['archives']:
        archive = base / item['url'].rsplit('/', 1)[-1]
        if not archive.exists() and fetch:
            with urllib.request.urlopen(item['url'], timeout=90) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != item['sha256']:
                raise ValueError('Download checksum mismatch: ' + item['url'])
            archive.write_bytes(data)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != item['sha256']:
            raise ValueError('Archive checksum mismatch: ' + str(archive))
        target = base / item['directory']
        with tarfile.open(archive) as tf:
            if not target.exists() and fetch:
                staging = base / ('.extract-' + uuid.uuid4().hex)
                staging.mkdir()
                # The extraction filter rejects escaping paths/links and devices.
                tf.extractall(staging, filter='data')
                (staging / item['directory']).rename(target)
                staging.rmdir()
            # Also verify extracted regular files. A correct archive beside an
            # accidentally edited source tree is not sufficient provenance.
            for member in tf.getmembers():
                path = (base / member.name).resolve()
                if not path.is_relative_to(target.resolve()):
                    raise ValueError('Archive member outside expected source directory')
                if member.isfile():
                    if path.read_bytes() != tf.extractfile(member).read():
                        raise ValueError('Extracted source differs from archive: ' + str(path))
        records.append({'path': target.relative_to(ROOT).as_posix(), 'archive_sha256': item['sha256']})
    return records


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--git')
    parser.add_argument('--fetch', action='store_true', help='Download missing sources; never replace existing trees')
    args = parser.parse_args()
    print(json.dumps(verify_sources(args.git, args.fetch), indent=2))
