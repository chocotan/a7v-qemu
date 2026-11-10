#!/usr/bin/env python3
"""Archive every source package linked from Sony's ILCE-7M5 Ver.2.00 page.

Standard library only; downloads atomically (`.part`), records size and SHA256
per package, rejects HTML/XML error bodies and verifies archive magic and
member readability with `tar -tf` / `unzip -t` (RPM: lead + header magic, since
no rpm tools are installed). `--self-test` runs offline logic/format checks.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
import hashlib
from html.parser import HTMLParser
import io
import json
import lzma
import os
from pathlib import Path
import re
import struct
import subprocess
import tarfile
import tempfile
import time
from urllib.error import HTTPError
from urllib.parse import unquote, urldefrag, urljoin, urlsplit, urlunsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener
import zipfile

PAGE = 'https://oss.sony.net/Products/Linux/DI/ILCE-7M5_Ver200.html'
HOSTS = {'oss.sony.net', 'prodgpl.blob.core.windows.net'}
ARCHIVE = re.compile(r'\.(?:tar(?:\.(?:gz|bz2|xz))?|tgz|tbz2|txz|zip|rpm)$', re.I)
KINDS = ('.tar.gz', '.tar.bz2', '.tar.xz', '.tgz', '.tbz2', '.txz', '.tar', '.zip', '.rpm')
MAGIC = {'.tar.gz': b'\x1f\x8b', '.tgz': b'\x1f\x8b', '.tar.bz2': b'BZh', '.tbz2': b'BZh',
         '.tar.xz': b'\xfd7zXZ\x00', '.txz': b'\xfd7zXZ\x00', '.tar': None,
         '.zip': b'PK\x03\x04', '.rpm': b'\xed\xab\xee\xdb'}
BLOCK = 1024 * 1024


def now():
    return datetime.now(timezone.utc).isoformat()


def checked_url(url):
    parts = urlsplit(url)
    if (parts.scheme not in ('http', 'https') or parts.hostname not in HOSTS or parts.username
            or parts.password or parts.port not in (None, 80, 443)):
        raise ValueError('URL outside Sony public source hosts: ' + url)
    return urlunsplit(('https', parts.netloc, parts.path, parts.query, ''))


class SonyRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return super().redirect_request(req, fp, code, msg, headers, checked_url(newurl))


def request(url):
    return build_opener(SonyRedirect()).open(Request(checked_url(url), headers={
        'User-Agent': 'ILCE-7M5-public-source-archiver/1.0 (Python urllib)',
        'Accept-Encoding': 'identity',
    }), timeout=120)


class Links(HTMLParser):
    """Collect every URL a browser could follow from this page."""

    def __init__(self, base):
        super().__init__(convert_charrefs=True)
        self.base = base
        self.urls = []

    def add(self, value):
        if value:
            self.urls.append(urldefrag(urljoin(self.base, value.strip()))[0])

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag in ('a', 'area'):
            self.add(attrs.get('href'))
        elif tag in ('iframe', 'frame'):
            self.add(attrs.get('src'))
        elif tag == 'meta' and attrs.get('http-equiv', '').lower() == 'refresh':
            match = re.search(r'url\s*=\s*[\'"]?([^\'";]+)', attrs.get('content', ''), re.I)
            if match:
                self.add(match[1])


def archive_url(url):
    return bool(ARCHIVE.search(unquote(urlsplit(url).path)))


def package_name(url):
    parts = urlsplit(url)
    path = unquote(parts.path)
    segments = [s for s in path.split('/') if s]
    name = segments[-1] if segments else ''
    if parts.query or '..' in segments or '\\' in name or not re.fullmatch(r'[A-Za-z0-9_.+~-]+', name) \
            or name.startswith('.') or not archive_url(name):
        raise ValueError('Unsafe or unexpected package filename: ' + path)
    return name


def packages_from(urls):
    """Map package URL -> filename; URLs dedupe, equal filenames are a conflict."""
    found = {}
    for url in urls:
        if archive_url(url):
            found.setdefault(checked_url(url), None)
    names = {url: package_name(url) for url in found}
    if len(set(names.values())) != len(names):
        raise ValueError('Duplicate package filename across distinct URLs')
    if not names:
        raise ValueError('No source packages found')
    return names


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(BLOCK), b''):
            digest.update(chunk)
    return digest.hexdigest()


def tool(cmd, limit):
    try:
        done = subprocess.run(cmd, capture_output=True, timeout=1800)
    except FileNotFoundError:
        raise RuntimeError(cmd[0] + ' not installed; archive check cannot run')
    out = done.stdout
    return done.returncode, out[:limit].decode('utf-8', 'replace'), out


def kind_of(name):
    lower = name.lower()
    for suffix in KINDS:
        if lower.endswith(suffix):
            return suffix
    raise ValueError('Not a supported archive name: ' + name)


def rpm_check(path, head):
    if len(head) < 112 or head[96:100] != b'\x8e\xad\xe8\x01' or head[100:104] != b'\0\0\0\0':
        raise ValueError('Invalid RPM signature header magic')
    nindex, hsize = struct.unpack('>II', head[104:112])
    offset = 96 + 16 + nindex * 16 + hsize
    if not 0 < nindex < 65536 or path.stat().st_size <= offset + 16:
        raise ValueError('Implausible RPM signature header size')
    with path.open('rb') as stream:
        stream.seek(offset)
        header = stream.read(16)
    if len(header) < 16 or header[:4] != b'\x8e\xad\xe8\x01' or header[4:8] != b'\0\0\0\0':
        raise ValueError('RPM main header magic missing at computed offset')
    return {'format': 'rpm', 'check': 'RPM lead, signature header and main header magic at computed offset; '
                                     'rpm/rpm2cpio absent so payload was not opened'}


def validate(path, name):
    kind = kind_of(name)
    with path.open('rb') as stream:
        head = stream.read(513)
    if not head or head.lstrip().lower().startswith(
            (b'<!doctype html', b'<html', b'<?xml', b'<error', b'{"', b'{ \n', b'{"error')):
        raise ValueError('Empty package or HTML/XML/JSON error page: ' + name)
    magic = MAGIC[kind]
    if magic is not None and head[:len(magic)] != magic:
        raise ValueError('Archive magic mismatch for %s: expected %s got %s'
                         % (name, magic.hex(), head[:len(magic)].hex()))
    if kind == '.rpm':
        return rpm_check(path, head)
    if kind == '.zip':
        code, _, _ = tool(['unzip', '-tqq', str(path)], BLOCK)
        with zipfile.ZipFile(path) as archive:
            count = len(archive.infolist())
            bad = archive.testzip()
        if code != 0 or not count or bad:
            raise ValueError('ZIP unzip -t failed or empty (%s, rc=%d): %s' % (bad, code, name))
        return {'format': 'zip', 'members': count, 'check': 'unzip -tqq plus per-member CRC'}
    if kind == '.tar' and head[257:262] != b'ustar':
        raise ValueError('Uncompressed TAR without ustar header: ' + name)
    code, text, raw = tool(['tar', '-tf', str(path)], 4 * BLOCK)
    count = len([line for line in text.splitlines() if line.strip()])
    if code != 0 or not count or len(raw) >= 4 * BLOCK:
        raise ValueError('tar -tf failed, empty or oversized listing (rc=%d): %s' % (code, name))
    return {'format': kind.lstrip('.'), 'members': count,
            'check': 'magic plus full `tar -tf` listing (decompression stream read to end)'}


def checkpoint(path, report):
    part = path.with_name(path.name + '.part')
    if path.is_symlink() or part.is_symlink():
        raise ValueError('Refusing manifest symlink')
    with part.open('w', encoding='utf-8') as stream:
        json.dump(report, stream, indent=2, ensure_ascii=False)
        stream.write('\n')
        stream.flush()
        os.fsync(stream.fileno())
    part.replace(path)


def metadata(response):
    return {'final_url': checked_url(response.geturl()), 'http_status': response.status,
            'content_type': response.headers.get('Content-Type'),
            'content_length': response.headers.get('Content-Length'),
            'content_md5': response.headers.get('Content-MD5'),
            'last_modified': response.headers.get('Last-Modified'),
            'etag': response.headers.get('ETag')}


def fetch_page(dest, report):
    path = dest / 'index.html'
    part = dest / 'index.html.part'
    if path.is_symlink() or part.is_symlink():
        raise ValueError('Refusing page symlink')
    with request(PAGE) as response:
        raw = response.read(4 * BLOCK + 1)
        record = metadata(response)
    if len(raw) > 4 * BLOCK or b'<html' not in raw[:4096].lower():
        raise ValueError('Unexpected source page content')
    text = raw.decode('utf-8', errors='replace')
    if 'ILCE-7M5' not in text or 'Ver.2.00' not in text:
        raise ValueError('Sony page model/version differs from ILCE-7M5 Ver.2.00')
    part.write_bytes(raw)
    part.replace(path)
    record.update(path=path.name, bytes=len(raw), sha256=sha(path), fetched_at=now())
    parser = Links(record['final_url'])
    parser.feed(text)
    record['links'] = sorted(set(parser.urls))
    report['pages'][path.name] = record
    checkpoint(dest / 'manifest.json', report)
    return record['links']


def download(dest, url, name, previous):
    path = dest / name
    part = dest / (name + '.part')
    if path.is_symlink() or part.is_symlink():
        raise ValueError('Refusing package symlink: ' + name)
    if (previous and previous.get('url') == url and path.is_file()
            and path.stat().st_size == previous.get('bytes') and sha(path) == previous.get('sha256')):
        previous.update(validation=validate(path, name), reused=True)
        return previous
    record = {'url': url, 'name': name, 'attempts': []}
    for attempt in range(1, 4):
        started = now()
        try:
            with request(url) as response, part.open('wb') as output:
                record.update(metadata(response))
                digest = hashlib.sha256()
                md5 = hashlib.md5()
                size = 0
                for chunk in iter(lambda: response.read(BLOCK), b''):
                    output.write(chunk)
                    digest.update(chunk)
                    md5.update(chunk)
                    size += len(chunk)
                output.flush()
                os.fsync(output.fileno())
            if not size:
                raise ValueError('Empty response body')
            if record['content_length'] is not None and size != int(record['content_length']):
                raise ValueError('Truncated response: %d of %s bytes' % (size, record['content_length']))
            if 'html' in (record['content_type'] or '').lower():
                raise ValueError('Server returned HTML for an archive')
            if record['content_md5'] and base64.b64encode(md5.digest()).decode() != record['content_md5']:
                raise ValueError('Server Content-MD5 mismatch')
            record['validation'] = validate(part, name)
            if sha(part) != digest.hexdigest():
                raise ValueError('Disk readback SHA256 mismatch')
            part.replace(path)
            record.update(bytes=size, sha256=digest.hexdigest(), downloaded_at=now(), reused=False)
            record['attempts'].append({'attempt': attempt, 'started_at': started, 'ok': True})
            return record
        except Exception as error:
            failure = {'attempt': attempt, 'started_at': started, 'ok': False,
                       'error': type(error).__name__ + ': ' + str(error)}
            if isinstance(error, HTTPError):
                failure['http_status'] = error.code
                part.write_bytes(error.read(BLOCK))
                error.close()
            if part.exists():
                saved = dest / 'failures' / (name + '.' + str(time.time_ns()) + '.part')
                saved.parent.mkdir(exist_ok=True)
                part.replace(saved)
                failure.update(path=str(saved.relative_to(dest)), bytes=saved.stat().st_size,
                               sha256=sha(saved))
            record['attempts'].append(failure)
            if attempt == 3:
                record['error'] = failure['error']
                return record
            time.sleep(attempt)
    raise AssertionError('unreachable')


def summary(report, self_test=False):
    return {'page': PAGE, 'model': 'ILCE-7M5', 'version': '2.00', 'checked_at': now(),
            'complete': report['complete'], 'packages': len(report['files']),
            'total_bytes': report['total_bytes'],
            'files': [{'name': name, 'url': record['url'], 'bytes': record['bytes'],
                       'sha256': record['sha256'], 'validation': record['validation']['check']}
                      for name, record in sorted(report['files'].items())],
            'failures': [{'name': name, 'url': record['url'], 'error': record['error']}
                         for name, record in sorted(report['errors'].items())],
            'self_test': self_test,
            'archive_checks': 'tar -tf on every tar.* (magic checked first), unzip -t on zip, '
                              'RPM lead+header magic; packages are never extracted or executed.'}


def self_test():
    base = PAGE
    parser = Links(base)
    parser.feed('<a href="a.tar.xz#x">A</a><a href="a.tar.xz">A again</a>'
                '<a href="/Products/Linux/notice.html">N</a>'
                '<map><area href="../DI/b.tar.gz"></map>'
                '<meta http-equiv="refresh" content="0; URL=next.htm">'
                '<iframe src="c.zip"></iframe>')
    assert parser.urls == [urljoin(base, 'a.tar.xz'), urljoin(base, 'a.tar.xz'),
                           'https://oss.sony.net/Products/Linux/notice.html',
                           urljoin(base, '../DI/b.tar.gz'), urljoin(base, 'next.htm'),
                           urljoin(base, 'c.zip')], parser.urls
    links = [u for u in parser.urls if archive_url(u)]
    found = packages_from(links)
    assert len(links) == 4, links
    assert sorted(found.values()) == ['a.tar.xz', 'b.tar.gz', 'c.zip'], found
    assert list(found).count(urljoin(base, 'a.tar.xz')) == 1, found
    assert not archive_url('https://oss.sony.net/Products/Linux/DI/category01.html')
    for bad in ('https://oss.sony.net@example.com/evil.tar.gz', 'http://example.com/evil.tar.gz',
                'https://oss.sony.net:8080/x.tar.gz', 'ftp://oss.sony.net/x.tar.gz'):
        try:
            checked_url(bad)
        except ValueError:
            pass
        else:
            raise AssertionError('Host validation failed: ' + bad)
    try:
        packages_from(['https://prodgpl.blob.core.windows.net/a/x.tar.gz',
                       'https://prodgpl.blob.core.windows.net/b/x.tar.gz'])
    except ValueError:
        pass
    else:
        raise AssertionError('Accepted duplicate package filename')
    assert package_name('https://prodgpl.blob.core.windows.net/d/sub/b.tar.gz') == 'b.tar.gz'
    for bad in ('../evil.tar.gz', '.hidden.tar.gz', 'a%2f..%2fevil.tar.gz', '%2e%2e%2fevil.tar.gz',
                'evil.tar.gz?x=1', '', 'evil.tar.gz%00'):
        try:
            package_name('https://prodgpl.blob.core.windows.net/d/' + bad)
        except ValueError:
            pass
        else:
            raise AssertionError('Accepted unsafe package name: ' + bad)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        bad_bodies = (b'', b'<!DOCTYPE html><html>error</html>', b'<?xml version="1.0"?><Error/>')
        for name in ('s.tar.gz', 's.tar.xz', 's.zip', 's.src.rpm'):
            path = tmp / (name + '.probe')
            for body in bad_bodies:
                path.write_bytes(body)
                try:
                    validate(path, name)
                except (ValueError, RuntimeError):
                    pass
                else:
                    raise AssertionError('Accepted bad body as ' + name)
        gz = tmp / 'good.tar.gz'
        with tarfile.open(gz, 'w:gz') as archive:
            info = tarfile.TarInfo('hello.txt')
            info.size = 5
            archive.addfile(info, io.BytesIO(b'hello'))
        assert validate(gz, 'good.tar.gz')['members'] == 1
        xz = tmp / 'good.tar.xz'
        with tarfile.open(xz, 'w:xz') as archive:
            info = tarfile.TarInfo('hello.txt')
            info.size = 5
            archive.addfile(info, io.BytesIO(b'hello'))
        assert validate(xz, 'good.tar.xz')['members'] == 1
        swapped = tmp / 'swapped.tar.xz'
        swapped.write_bytes(gz.read_bytes())
        try:
            validate(swapped, 'swapped.tar.xz')
        except ValueError:
            pass
        else:
            raise AssertionError('gzip bytes accepted as .tar.xz')
        damaged = bytearray(gz.read_bytes())
        damaged[-8] ^= 1
        gz.write_bytes(damaged)
        try:
            validate(gz, 'good.tar.gz')
        except (ValueError, OSError, subprocess.SubprocessError):
            pass
        else:
            raise AssertionError('Accepted corrupt gzip CRC')
        zpath = tmp / 'good.zip'
        with zipfile.ZipFile(zpath, 'w') as archive:
            archive.writestr('hello.txt', 'hello')
        assert validate(zpath, 'good.zip')['members'] == 1
        corrupt = bytearray(zpath.read_bytes())
        corrupt[14] ^= 0xff
        zpath.write_bytes(corrupt)
        try:
            validate(zpath, 'good.zip')
        except (ValueError, zipfile.BadZipFile):
            pass
        else:
            raise AssertionError('Accepted corrupt ZIP')
        rpm = tmp / 'good.src.rpm'
        lead = b'\xed\xab\xee\xdb' + b'\0' * 92
        sig = b'\x8e\xad\xe8\x01' + b'\0' * 4 + struct.pack('>II', 1, 0) + b'\0' * 16
        rpm.write_bytes(lead + sig + b'\x8e\xad\xe8\x01' + b'\0' * 4 + b'payload' * 8)
        assert validate(rpm, 'good.src.rpm')['format'] == 'rpm'
        bad_rpm = tmp / 'bad.src.rpm'
        bad_rpm.write_bytes(lead.replace(b'\xed\xab\xee\xdb', b'\xed\xab\xee\xdc') + sig)
        try:
            validate(bad_rpm, 'bad.src.rpm')
        except ValueError:
            pass
        else:
            raise AssertionError('Accepted corrupt RPM lead')

        from unittest.mock import patch
        valid = (tmp / 'fresh.tar.gz')
        with tarfile.open(valid, 'w:gz') as archive:
            info = tarfile.TarInfo('hello.txt')
            info.size = 5
            archive.addfile(info, io.BytesIO(b'hello'))
        payload = valid.read_bytes()
        for label, body, content_type, length, ok in (
                ('good', payload, 'application/gzip', len(payload), True),
                ('html', b'<html>error</html>', 'text/html', 18, False),
                ('truncated', payload, 'application/gzip', len(payload) + 1, False)):
            name = label + '.tar.gz'
            target = tmp / name
            target.write_bytes(b'existing file')

            def fake_request(url, body=body, content_type=content_type, length=length):
                response = io.BytesIO(body)
                response.headers = {'Content-Type': content_type, 'Content-Length': str(length)}
                response.status = 200
                response.geturl = lambda: url
                return response

            with patch.dict(globals(), {'request': fake_request}), patch.object(time, 'sleep'):
                record = download(tmp, 'https://prodgpl.blob.core.windows.net/d/' + name, name, None)
            assert ('error' not in record) == ok, record
            assert target.read_bytes() == (body if ok else b'existing file')
            assert not target.with_name(name + '.part').exists()
            if not ok:
                assert len(record['attempts']) == 3
                assert all((tmp / entry['path']).read_bytes() == body for entry in record['attempts'])
                assert all(entry['error'] for entry in record['attempts'])
    print('SELF_TEST_OK', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dest', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'sources' / 'sony-ilce7m5-ver200')
    parser.add_argument('--summary', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'validation' / 'source-downloads.json')
    parser.add_argument('--workers', type=int, choices=range(1, 9), default=6)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    dest = args.dest.resolve()
    dest.mkdir(parents=True, exist_ok=True)
    previous = json.loads((dest / 'manifest.json').read_text()) if (dest / 'manifest.json').exists() else {}
    report = {'source_page': PAGE, 'model': 'ILCE-7M5', 'version': '2.00', 'started_at': now(),
              'complete': False, 'workers': args.workers, 'pages': {}, 'files': {}, 'errors': {},
              'validation_scope': 'Page link enumeration, Content-Length/Content-MD5 when provided, '
                                  'disk-readback SHA256, archive magic plus tar -tf / unzip -t / RPM header; '
                                  'no extraction or execution.'}
    checkpoint(dest / 'manifest.json', report)
    try:
        names = packages_from(fetch_page(dest, report))
    except Exception as error:
        report['errors']['discovery'] = {'error': type(error).__name__ + ': ' + str(error)}
        checkpoint(dest / 'manifest.json', report)
        raise
    report.update(expected_count=len(names), listed_files=sorted(names.values()))
    checkpoint(dest / 'manifest.json', report)
    print('SOURCE_LIST', len(names), 'page_links', len(report['pages']['index.html']['links']), flush=True)
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = {pool.submit(download, dest, url, name,
                               previous.get('files', {}).get(name)): name
                   for url, name in sorted(names.items())}
        for future in as_completed(futures):
            name = futures[future]
            try:
                record = future.result()
                if record.get('error'):
                    report['errors'][name] = record
                    print('SOURCE_FAILED', name, record['error'], flush=True)
                else:
                    report['files'][name] = record
                    print('SOURCE_OK', name, record['bytes'], record['sha256'],
                          record['validation']['format'], flush=True)
            except Exception as error:
                report['errors'][name] = {'url': None, 'error': type(error).__name__ + ': ' + str(error)}
                print('SOURCE_FAILED', name, str(error), flush=True)
            report['total_bytes'] = sum(r['bytes'] for r in report['files'].values())
            checkpoint(dest / 'manifest.json', report)
    report['finished_at'] = now()
    report['complete'] = not report['errors'] and len(report['files']) == len(names)
    checkpoint(dest / 'manifest.json', report)
    checksums = ''.join(record['sha256'] + '  ' + name + '\n'
                        for name, record in sorted(report['files'].items()))
    checksums += ''.join(record['sha256'] + '  ' + name + '\n'
                         for name, record in sorted(report['pages'].items()))
    part = dest / 'SHA256SUMS.part'
    if part.is_symlink() or (dest / 'SHA256SUMS').is_symlink():
        raise ValueError('Refusing checksum symlink')
    part.write_text(checksums)
    part.replace(dest / 'SHA256SUMS')
    data = summary(report)
    args.summary.parent.mkdir(parents=True, exist_ok=True)
    checkpoint(args.summary, data)
    print('SOURCE_COMPLETE' if report['complete'] else 'SOURCE_INCOMPLETE',
          len(report['files']), report['total_bytes'],
          'failed', len(report['errors']), flush=True)
    return 0 if report['complete'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
