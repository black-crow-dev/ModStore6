"""Reads parts of files on GitHub, so that a mod of 900 MB costs a few KB."""
import re
import struct
import time
import urllib.request
import zlib


def get(url, first=None, last=None, most=32 << 20, seconds=25):
    if not url.startswith('https://'):
        raise ValueError('not https')
    asks = {'User-Agent': 'modstore-list'}
    if first is not None:
        asks['Range'] = f'bytes={first}-{last}'
        most = last - first + 1
    end, out = time.monotonic() + seconds, bytearray()
    with urllib.request.urlopen(urllib.request.Request(url, headers=asks), timeout=10) as reply:
        if first is not None and reply.status != 206:
            raise ValueError('the server sends whole files only')
        while part := reply.read1(1 << 16):
            out += part
            if len(out) > most:
                raise ValueError('too large')
            if time.monotonic() > end:
                raise TimeoutError('too slow')
    return bytes(out)


class Zip:
    """The names in a ZIP, and single files from it. A plain .asi or .dll counts as a ZIP with one file."""

    def __init__(self, url, size):
        self.url, self.size, self.files = url, size, {}
        if not url.lower().endswith('.zip'):
            self.files[url.rsplit('/', 1)[1]] = None
            return
        tail = min(size, 65557)
        end = get(url, size - tail, size - 1)
        at = end.rfind(b'PK\5\6')
        if at < 0:
            raise ValueError('not a ZIP')
        count, length, start = struct.unpack('<HII', end[at + 10:at + 20])
        if 0xffffffff in (length, start) or count == 0xffff or length > 32 << 20 or start + length > size:
            raise ValueError('a kind of ZIP that is not read here')
        shift = size - tail
        table = end[start - shift:start - shift + length] if start >= shift else get(url, start, start + length - 1)
        at = 0
        while table[at:at + 4] == b'PK\1\2':
            flags, method = struct.unpack('<HH', table[at + 8:at + 12])
            packed, whole, name, extra, note = struct.unpack('<IIHHH', table[at + 20:at + 34])
            offset, = struct.unpack('<I', table[at + 42:at + 46])
            text = table[at + 46:at + 46 + name]
            path = text.decode('utf-8' if flags & 0x800 else 'cp437', 'replace').replace('\\', '/')
            self.files[path] = (offset, packed, whole, method, flags)
            at += 46 + name + extra + note
        if len(self.files) == 0:
            raise ValueError('an empty ZIP')

    def names(self):
        return list(self.files)

    def read(self, path, most=48 << 20):
        entry = self.files[path]
        if entry is None:
            return get(self.url, 0, self.size - 1) if self.size <= most else b''
        offset, packed, whole, method, flags = entry
        if packed > most or whole > 4 * most or flags & 1 or method not in (0, 8):
            raise ValueError('a file that is not read here')
        if not packed:
            return b''
        head = get(self.url, offset, offset + 29)
        name, extra = struct.unpack('<HH', head[26:30])
        start = offset + 30 + name + extra
        data = get(self.url, start, start + packed - 1)
        return data if method == 0 else zlib.decompressobj(-15).decompress(data, 4 * most)


def program(data):
    """The names a program file gives to others, and the program files it takes names from, lowercase."""
    try:
        head, = struct.unpack_from('<I', data, 60)
        if data[head:head + 4] != b'PE\0\0' or struct.unpack_from('<H', data, head + 24)[0] != 0x20b:
            return set(), set()
        count, = struct.unpack_from('<H', data, head + 6)
        size, = struct.unpack_from('<H', data, head + 20)
        parts = [struct.unpack_from('<IIII', data, head + 24 + size + 40 * i + 8) for i in range(count)]

        def at(address):
            for whole, start, raw, place in parts:
                if start <= address < start + max(whole, raw):
                    return address - start + place
            raise ValueError

        def text(address):
            i = at(address)
            return data[i:data.index(b'\0', i)].decode('latin1')

        exports, _, imports, _ = struct.unpack_from('<IIII', data, head + 24 + 112)
        gives, takes = set(), set()
        if exports:
            i = at(exports)
            n, = struct.unpack_from('<I', data, i + 24)
            names = at(struct.unpack_from('<I', data, i + 32)[0])
            gives = {text(struct.unpack_from('<I', data, names + 4 * k)[0]) for k in range(min(n, 2000))}
        if imports:
            i = at(imports)
            while name := struct.unpack_from('<I', data, i + 12)[0]:
                takes.add(text(name).lower())
                i += 20
        return gives, takes
    except (struct.error, ValueError, IndexError):
        return set(), set()


def pictures(repo):
    """The pictures an author shows on the project's page."""
    try:
        page = get(f'https://raw.githubusercontent.com/{repo}/HEAD/README.md', most=2 << 20, seconds=10).decode('utf-8', 'replace')
    except Exception:
        return []
    out = []
    for url in re.findall(r'!\[[^\]]*\]\(\s*<?([^\s)>]+)', page) + re.findall(r'<img[^>]+src=["\']([^"\']+)', page, re.I):
        url = url.split('?')[0].split('#')[0]
        if not url.startswith('http'):
            url = f'https://raw.githubusercontent.com/{repo}/HEAD/' + re.sub(r'^(\./|/)+', '', url)
        blob = re.match(r'https://github\.com/([^/]+/[^/]+)/(?:blob|raw)/(.+)', url)
        if blob:
            url = f'https://raw.githubusercontent.com/{blob[1]}/{blob[2]}'
        if re.match(r'https://(raw|user-images)\.githubusercontent\.com/[^\s"<>\\]+\.(png|jpe?g|webp)$', url, re.I) and '..' not in url and url not in out:
            out.append(url)
    return out[:4]
