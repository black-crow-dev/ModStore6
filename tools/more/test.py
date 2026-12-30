"""python tools/more/test.py    needs no internet"""
import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path

import hub
import make
import remote
from places import Unclear, is_car, only_models, places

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
        self.assertEqual(places(['a.asi', 'a.ini', 'a/x.png', 'readme.txt', 'src/a.dll', 'Linux/a/a.ini'], HOOK), [('a.asi', '{mods}/'), ('a.ini', '{mods}/'), ('a/**', '{mods}/a/')])
        self.assertEqual(places(['x/a.asi'], VISE), [('x/a.asi', '{exe}/plugins/')])
        self.assertEqual(places(['a.luau'], VISE), [('a.luau', '{exe}/scripts/')])

    def test_doubt(self):
        self.refused(['a.asi', 'b.asi'], HOOK, 'several programs')
        self.refused(['vise/plugins/a.asi', 'hook/mods/a.asi'], HOOK, 'several sets')
        self.refused(['mods/a.asi', 'data/a.bin'], HOOK, 'beside the folders')
        self.refused(['a.asi', 'variant/a.ini'], HOOK, 'a choice')
        self.assertEqual(places(['a.asi', 'optional/a.ini'], HOOK), [('a.asi', '{mods}/')])
        self.refused(['plugins/a.asi'], HOOK, 'not for VISE')
        self.refused(['a.dll'], VISE, 'a .dll for VISE')
        self.refused(['readme.txt'], HOOK, 'nothing')

    def test_half_a_mod(self):   # what the store would put in place isn't all of it
        more = 'its installer does more'
        self.refused(['install.cmd', 'install.ps1', 'mod/a.asi', 'mod/a.ini', 'audio/pack/story000.rpf/1.opus'], {'vicehook'}, more)
        self.refused(['A/A.asi', 'A/install.bat', 'A/installer/kaw.exe', 'A/installer/packages/a.kawpak'], {'vicehook'}, 'works with a program')
        self.refused(['A/A.asi', 'A/install.bat', 'A/installer/packages/a.kawpak'], {'vicehook'}, more)
        self.refused(['Setup.ps1', 'files/plugins/a.asi', 'files/textures/a.dgtex', 'files/vise_core.dll'], {'vise'}, more)
        self.refused(['Real Badges.exe', 'Data/a.luau', 'Data/a.vcrb'], {'vise'}, 'works with a program')
        self.refused(['bridge.py', 'a.dll'], set(), 'works with a program')
        self.refused(['a.phone/mod.json', 'a.phone/scripts/a.luau'], {'vise'}, 'a part of another mod')
        self.assertEqual(len(places(['plugins/a.asi', 'scripts/a.luau', 'tool/make.py'], {'vise'})), 2)
        for spare in ('Install.cmd', 'Setup.exe', 'build.py', 'tools/a.py', 'installer/setup.json', 'cover.png', 'src/a.inc', 'compat/other/a.vian', 'payload/ViceHook.dll', '.gitignore'):
            self.assertEqual(places(['mods/a.asi', spare], {'vicehook'}), [('mods/**', '{mods}/')], spare)

    def test_models(self):
        pack = ['mods/stream/a/hat.zdd', 'mods/stream/a/hat+hi.zdd', 'README.txt', 'LICENSE']
        self.assertTrue(only_models(pack))
        self.assertEqual(places(pack, VISE), [('mods/**', '{exe}/mods/')])
        self.assertEqual(places(['x/mods/stream/a.zft', 'x/plugins/a.asi'], VISE), [('x/mods/**', '{exe}/mods/'), ('x/plugins/**', '{exe}/plugins/')])
        self.assertEqual(places(['mods/a.asi', 'mods/a/x.png'], VISE), [('mods/**', '{mods}/')])
        for more in ('a.asi', 'mods/a.dll', 'install.bat', 'scripts/a.luau', 'mods/stream/a.rpf', 'mods/stream/a.bin'):
            self.assertFalse(only_models(pack + [more]), more)
        self.assertFalse(only_models(['stream/a.zdd', 'README.txt']))   # it doesn't say where that goes

    def test_cars(self):
        car = ['README.txt', 'mods/a.dll', 'mods/0-shared.dll', 'mods/a/a.zft', 'mods/a/a.s21reg']
        self.assertTrue(is_car(car))
        extra = ['optional-spawner/scripts/a.luau', 'optional-sound/build.cmd', 'optional-sound/mods/a.dll']
        self.assertEqual(places(car + extra, {'s21carloader'}), [('mods/**', '{mods}/')])
        self.refused(car + ['mods/player.exe'], {'s21carloader'}, 'works with a program')

    def test_danger(self):
        self.refused(['mods/../../a.asi'], HOOK, 'strange name')
        self.refused(['C:/a.asi'], HOOK, 'strange name')
        self.refused(['a.asi', 'player.exe'], HOOK, 'works with a program')
        for name in ('mods/ModStore.dll', 'dxgi.dll', 'x.rpf'):
            self.refused(['a.asi', name], HOOK, 'brings')
        self.assertEqual(places(['a.asi', 'install.bat', 'Setup.exe'], HOOK), [('a.asi', '{mods}/')])

    def test_brings_the_loader(self):   # the store has its own, so only the mod is taken
        for name in ('xinput1_4.dll', 'ViceHook.dll', 'VISE_core.dll'):
            self.assertEqual(places(['a.asi', name], HOOK), [('a.asi', '{mods}/')])
            self.refused(['a.dll', name], set(), 'brings')
        self.assertEqual(places(['mods/a.asi', 'mods/a/x.png', 'mods/ViceHook.dll'], HOOK), [('mods/a/**', '{mods}/a/'), ('mods/a.asi', '{mods}/')])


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


def project(m, **more):   # what GitHub says about it
    files = [{'name': v['file_name'], 'size': v['size'], 'downloadCount': m['downloads'], 'digest': 'sha256:' + v['sha256'], 'downloadUrl': v['download_url']} for v in m['versions']]
    return {'nameWithOwner': m['homepage'][19:], 'description': m['summary'], 'createdAt': '2026-12-01T00:00:00Z', 'licenseInfo': None, 'parent': None,
            'languages': {'nodes': [{'name': 'C++'}]}, 'repositoryTopics': {'nodes': []},
            'releases': {'nodes': [{'tagName': 'v1.0', 'isDraft': False, 'isPrerelease': False, 'publishedAt': '2026-12-20T00:00:00Z', 'description': '',
                                    'releaseAssets': {'nodes': files}}]}} | more


class Whole(unittest.TestCase):
    def setUp(self):
        self.pages, self.asked = {}, []
        self.real = remote.get, make.get, hub.search, hub.facts
        self.said = {}
        hub.search = lambda everything: set(self.said)
        hub.facts = lambda names: {n: self.said[n] for n in names if n in self.said}

        def get(url, first=None, last=None, **_):
            self.asked.append(url)
            data = self.pages[url]
            return data if first is None else data[first:last + 1]
        remote.get = make.get = get

    def tearDown(self):
        remote.get, make.get, hub.search, hub.facts = self.real

    def run_with(self, mods, folder, theirs=(), denied=(), names=()):
        filler = [{'homepage': f'https://github.com/a/{i}', 'name': f'filler {i}', 'versions': []} for i in range(300)]
        many = [entry(f'co{i}', b'x', categories=['Co-op and multiplayer']) for i in range(200)]
        self.pages[make.SOURCE] = json.dumps({'mods': mods + many}).encode()
        for m in mods + many:
            self.said.setdefault(m['homepage'][19:].lower(), project(m))
        self.pages[make.AVIARY] = json.dumps({'mods': filler + [{'homepage': u, 'name': n, 'versions': []} for u, n in zip(theirs, names or theirs)]}).encode()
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

    def test_blocked(self):
        mods = [self.mod('good', {'a.asi': b'1'}), self.mod('bad', {'b.asi': b'2'})]
        real = make.BLOCKED
        with tempfile.TemporaryDirectory() as t:
            make.BLOCKED = Path(t) / 'blocked.txt'
            try:
                make.BLOCKED.write_text('# nobody yet\n', 'utf-8')
                self.assertEqual(sorted(self.run_with(mods, Path(t))[0]), ['bad', 'good'])
                make.BLOCKED.write_text('# why\nSomeone/Bad   # does harm\n', 'utf-8')
                got, left = self.run_with(mods, Path(t))
                self.assertEqual((list(got), left['why']['https://github.com/someone/bad']), (['good'], 'refused by us'))
                self.said['someone/bad'] = None   # also when GitHub doesn't answer about it
                self.assertEqual(list(self.run_with(mods, Path(t))[0]), ['good'])
                make.BLOCKED.write_text('someone\n', 'utf-8')   # everything of one owner
                self.assertEqual(self.run_with(mods, Path(t))[0], {})
            finally:
                make.BLOCKED = real

    def test_found_by_search(self):
        def found(name, title='A mod for GTA VI', downloads=900, **more):
            m = self.mod(name, {name + '.asi': b'uses ViceHook.dll ' + name.encode()}, summary=title, downloads=downloads)
            self.said['someone/' + name] = project(m, **more)
        found('plain')
        found('fresh', createdAt='2999-01-01T00:00:00Z')
        found('closed', languages={'nodes': []}, downloads=49)
        found('closed-liked', languages={'nodes': []})
        found('copied', parent={'nameWithOwner': 'Someone/Theirs'})
        found('some-launcher')
        found('older', 'Things of the new one, for GTA V (SHVDN3)')
        found('gta6-mod-theirs')
        with tempfile.TemporaryDirectory() as t:
            got, left = self.run_with([], Path(t), ['https://github.com/someone/theirs'], names=['Theirs'])
            self.assertEqual(sorted(got), ['closed liked', 'plain'])
            why = {k.rsplit('/', 1)[-1]: v for k, v in left['why'].items()}
            self.assertEqual([why[n] for n in ('fresh', 'closed', 'copied', 'some-launcher', 'older', 'gta6-mod-theirs')],
                             ['few have tried it yet', 'no source code in the project, and few have tried it', 'a copy of a mod in aVIary', 'not a mod', 'for another game', 'a copy of a mod in aVIary'])
            self.said['someone/plain'] = None   # GitHub does not answer: it stays
            got, _ = self.run_with([], Path(t), ['https://github.com/someone/theirs'], names=['Theirs'])
            self.assertEqual(sorted(got), ['closed liked', 'plain'])
            self.assertIn('someone/plain', json.loads((Path(t) / 'found.json').read_text('utf-8')))

    def test_packs(self):
        hat = {'mods/stream/hat/a.zdd': b'1'}
        mods = [self.mod('hat', hat, downloads=6, requires=['VISE']), self.mod('unknown-hat', {'mods/stream/hat/a.zdd': b'2'}, downloads=4), self.mod('hat-and-more', hat | {'mods/a.asi': b'ViceHook.dll'}, downloads=6),
                self.mod('body', {'mods/stream/a.zft': b'3'}, downloads=6), self.mod('car', {'mods/c.dll': b'', 'mods/c/c.s21reg': b'4', 'optional-menu/scripts/c.luau': b''}),
                self.mod('new-car', {'mods/d.dll': b'', 'mods/d/d.s21reg': b'5'}, downloads=6)]
        with tempfile.TemporaryDirectory() as t:
            got, left = self.run_with(mods, Path(t))
            self.assertEqual({n: (m['category'][0], [r['id'] for r in m['requires']], [r['to'] for r in m['versions'][0]['install']]) for n, m in got.items()},
                             {'hat': ('clothes', ['vise'], ['{exe}/mods/']), 'body': ('cars', ['vise'], ['{exe}/mods/']), 'car': ('cars', ['s21carloader'], ['{mods}/'])})
            self.assertEqual({left['why'][f'https://github.com/someone/{n}'] for n in ('unknown-hat', 'hat-and-more', 'new-car')}, {'few have tried it yet'})
            self.asked.clear()
            self.run_with(mods, Path(t))
            self.assertEqual(len(self.asked), 3)   # what was looked at isn't again
            mods[2]['downloads'] = 30
            self.said['someone/hat-and-more'] = project(mods[2])
            self.assertIn('hat-and-more', self.run_with(mods, Path(t))[0])   # until enough people have tried it

    def test_other_files(self):
        for name, other in (('a-installer.zip', True), ('install.zip', True), ('A-Setup.exe', True), ('a-1.1-manual-install.zip', False), ('a.zip', False)):
            self.assertEqual(bool(make.OTHER_FILES.search(name)), other, name)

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
