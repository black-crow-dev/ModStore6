"""python tools/more/test.py    needs no internet"""
import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path

import make
import remote
from places import Unclear, places

VISE, HOOK = {'vise'}, {'vicehook'}


class Places(unittest.TestCase):
    def refused(self, names, needs, why):
        with self.assertRaises(Unclear) as e:
            places(names, needs)
        self.assertIn(why, str(e.exception))

    def test_folders(self):
        self.assertEqual(places(['A-1.0/', 'A-1.0/README.md', 'A-1.0/plugins/a.asi', 'A-1.0/scripts/a/init.luau'], VISE),
                         [('A-1.0/plugins/**', '{exe}/plugins/'), ('A-1.0/scripts/**', '{exe}/scripts/')])
        self.assertEqual(places(['mods/a.asi', 'mods/a/x.png', 'LICENSE'], HOOK), [('mods/**', '{mods}/')])

    def test_single_files(self):
        self.assertEqual(places(['a.asi'], set()), [('a.asi', '{mods}/')])
        self.assertEqual(places(['a.asi', 'a.ini', 'a/x.png', 'readme.txt', 'src/a.dll'], HOOK), [('a.asi', '{mods}/'), ('a.ini', '{mods}/'), ('a/**', '{mods}/a/')])
        self.assertEqual(places(['x/a.asi'], VISE), [('x/a.asi', '{exe}/plugins/')])
        self.assertEqual(places(['a.luau'], VISE), [('a.luau', '{exe}/scripts/')])

    def test_doubt(self):
        self.refused(['a.asi', 'b.asi'], HOOK, 'several programs')
        self.refused(['vise/plugins/a.asi', 'hook/mods/a.asi'], HOOK, 'several sets')
        self.refused(['mods/a.asi', 'data/a.bin'], HOOK, 'beside the folders')
        self.refused(['a.asi', 'optional/a.ini'], HOOK, 'a choice')
        self.refused(['plugins/a.asi'], HOOK, 'not for VISE')
        self.refused(['a.dll'], VISE, 'a .dll for VISE')
        self.refused(['readme.txt'], HOOK, 'nothing')

    def test_danger(self):
        self.refused(['mods/../../a.asi'], HOOK, 'strange name')
        self.refused(['C:/a.asi'], HOOK, 'strange name')
        self.refused(['a.asi', 'player.exe'], HOOK, 'comes with a program')
        for name in ('xinput1_4.dll', 'mods/ViceHook.dll', 'VISE_core.dll', 'mods/ModStore.dll', 'dxgi.dll', 'x.rpf'):
            self.refused(['a.asi', name], HOOK, 'brings')
        self.assertEqual(places(['a.asi', 'install.bat', 'Setup.exe'], HOOK), [('a.asi', '{mods}/')])


def zipped(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr(name, data)
    return out.getvalue()


def entry(name, data, **more):
    home = f'https://github.com/someone/{name}'
    v = {'version': '1.0', 'download_url': f'{home}/releases/download/v1/{name}.zip', 'file_name': name + '.zip', 'sha256': f'{abs(hash(data)):064x}'[:64],
         'size': len(data), 'updated_at': '2026-12-20', 'changelog': ''}
    return {'homepage': home, 'title': name, 'author': 'someone', 'version': '1.0', 'summary': 'x', 'categories': ['Gameplay and scripts'], 'downloads': 900,
            'versions': [v], 'sha256': v['sha256'], 'requires': []} | more


class Whole(unittest.TestCase):
    def setUp(self):
        self.pages, self.asked = {}, []
        self.real = remote.get, make.get

        def get(url, first=None, last=None, **_):
            self.asked.append(url)
            data = self.pages[url]
            return data if first is None else data[first:last + 1]
        remote.get = make.get = get

    def tearDown(self):
        remote.get, make.get = self.real

    def run_with(self, mods, folder, theirs=(), denied=()):
        filler = [{'homepage': f'https://github.com/a/{i}', 'versions': []} for i in range(300)]
        many = [entry(f'co{i}', b'x', categories=['Co-op and multiplayer']) for i in range(200)]
        self.pages[make.SOURCE] = json.dumps({'mods': mods + many}).encode()
        self.pages[make.AVIARY] = json.dumps({'mods': filler + [{'homepage': u, 'versions': []} for u in theirs]}).encode()
        self.pages[make.REFUSED] = json.dumps([{'repo': f'b/{i}'} for i in range(5)] + [{'repo': r} for r in denied]).encode()
        make.main(folder)
        return {m['name']: m for m in json.loads((folder / 'list.json').read_text('utf-8'))['mods']}, json.loads((folder / 'left-out.json').read_text('utf-8'))

    def mod(self, name, files, **more):
        data = zipped(files)
        m = entry(name, data, **more)
        self.pages[m['versions'][0]['download_url']] = data
        return m

    def test_list(self):
        good = self.mod('good', {'good.asi': b'uses ViceHook.dll', 'good.ini': b''}, requires=['ViceHook', 'Kerosene'])
        mods = [good, self.mod('theirs', {'a.asi': b'1'}), self.mod('bad', {'b.asi': b'2'}), self.mod('new', {'c.asi': b'3'}, downloads=3),
                self.mod('unsure', {'d.asi': b'vise_get'}, requires=['VISE'])]
        with tempfile.TemporaryDirectory() as t:
            got, left = self.run_with(mods, Path(t), ['https://github.com/Someone/Theirs'], ['someone/bad'])
            self.assertEqual(list(got), ['good'])
            m = got['good']
            self.assertEqual((m['id'], m['requires']), ('gh-someone-good', [{'id': 'vicehook'}]))
            self.assertEqual(m['versions'][0]['install'], [{'from': 'good.asi', 'to': '{mods}/'}, {'from': 'good.ini', 'to': '{mods}/'}])
            self.assertIn('Kerosene', m['how_to_use']['en'])
            self.assertEqual(left['why']['https://github.com/someone/bad'], 'refused by aVIary')
            self.asked.clear()   # nothing is read twice, neither what fits nor what doesn't
            self.run_with(mods, Path(t), ['https://github.com/Someone/Theirs'], ['someone/bad'])
            self.assertEqual(len(self.asked), 3)
            got, _ = self.run_with(mods, Path(t), denied=['someone/good', 'someone/bad'])   # refused later: it goes
            self.assertEqual(list(got), ['theirs'])

    def test_download_from_elsewhere(self):
        m = self.mod('far', {'a.asi': b'1'})
        m['versions'][0]['download_url'] = 'https://github.com/other/far/releases/download/v1/far.zip'
        with self.assertRaises(Unclear):
            make.look(m)

    def test_short_source(self):
        with tempfile.TemporaryDirectory() as t:
            self.pages[make.SOURCE] = self.pages[make.AVIARY] = b'{"mods":[]}'
            self.pages[make.REFUSED] = b'[]'
            with self.assertRaises(SystemExit):
                make.main(Path(t))
            self.assertEqual(list(Path(t).iterdir()), [])


if __name__ == '__main__':
    unittest.main()
