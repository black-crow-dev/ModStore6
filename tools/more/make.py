"""Makes the second list of mods: those on GitHub that aVIary doesn't have. See docs/MORE-MODS.md.

    python tools/more/make.py <folder>      writes list.json and left-out.json there, and starts from those that are there already
"""
import concurrent.futures as jobs
import datetime
import json
import re
import sys
from pathlib import Path

from places import CODE, Unclear, places
from remote import Zip, get, pictures, program

SOURCE = 'https://raw.githubusercontent.com/Zcc09/awesome-gta6-mods/main/catalog.json'
AVIARY = 'https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/published/index.json'
REFUSED = 'https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/main/denylist.json'
RULES = 1             # one more when the rules change: everything is looked at again
FEWEST = 50           # downloads: a file nobody has tried yet can wait
KEPT = 5              # versions
CATEGORIES = {'Mod menus and trainers': 'menus', 'Gameplay and scripts': 'gameplay', 'Quality of life': 'gameplay', 'Interface and HUD': 'gameplay',
              'Appearance and characters': 'characters', 'Vehicles and driving': 'vehicles', 'Audio and radio': 'music',
              'Graphics and weather': 'tools', 'Localization and subtitles': 'tools', 'Utilities and fixes': 'tools'}
OTHER_FILES = re.compile(r'install|setup|source|linux|ps5|macos|debug|symbols|sdk', re.I)
OTHER_LOADERS = {'ScriptHookVI', 'Veyra', 'OpenSix'}


def repo(url):
    m = re.match(r'https://github\.com/([\w.-]+/[\w.-]+?)(\.git)?(/|$)', url or '')
    return m[1] if m else ''


def made_for(package, names, said):
    """VISE or ViceHook: the program itself says it, and the list's word only counts when it doesn't."""
    asi = [n for n in names if n.lower().endswith('.asi')]
    if len(asi) > 6:
        raise Unclear('many programs')
    needs = set()
    for name in asi:
        data = package.read(name)
        gives, takes = program(data)
        if any(g.startswith('vise_') for g in gives):
            needs.add('vise')
        elif 'vicehook.dll' in takes or 'ViceHookOnLoad' in gives or b'ViceHook.dll' in data or 'ViceHook.dll'.encode('utf-16le') in data:
            needs.add('vicehook')
        elif said & OTHER_LOADERS or said and any(w in data.lower().replace(b'\0', b'') for w in (b'vise', b'vicehook')):
            raise Unclear('needs ' + ' or '.join(sorted(said)) + ', and its file does not say how')
    if len(needs) > 1:
        raise Unclear('parts for VISE and for ViceHook')
    if not asi and any(n.lower().endswith('.luau') for n in names):
        if 'VISE' not in said:
            raise Unclear('scripts, but not for VISE')
        needs.add('vise')
    elif not asi and said & (OTHER_LOADERS | {'VISE', 'ViceHook'}):
        raise Unclear('needs ' + ' or '.join(sorted(said)) + ', and its file does not say how')
    return needs


def look(mod):
    """The entry for the newest version of a mod, in the format of aVIary's list."""
    home = repo(mod['homepage'])
    start = f'https://github.com/{home}/releases/download/'.lower()
    said = set(mod.get('requires') or [])
    newest = [v for v in mod['versions'] if v['version'] == mod['version']]
    plain = [v for v in newest if v['file_name'].lower().endswith(('.zip', '.asi', '.dll')) and not OTHER_FILES.search(v['file_name'])]
    if not plain:
        raise Unclear('only an installer, or another kind of file')
    if len(plain) > 2:
        raise Unclear('several downloads to choose from')
    found, why, packed = [], None, set()
    for v in sorted(plain, key=lambda v: not v['file_name'].lower().endswith('.zip')):
        try:
            if v['file_name'].lower() in packed:
                continue   # the same program, out of its ZIP
            if not v['download_url'].lower().startswith(start) or not re.fullmatch('[0-9a-f]{64}', v['sha256']) or not 0 < v['size'] < 2 << 30:
                raise Unclear('a download from somewhere else')
            package = Zip(v['download_url'], v['size'])
            packed |= {n.rsplit('/', 1)[-1].lower() for n in package.names()}
            needs = made_for(package, package.names(), said - {'Kerosene'})
            found.append((v, needs, places(package.names(), needs)))
        except Unclear as e:
            why = e
    if not found:
        raise why
    if len(found) > 1:
        raise Unclear('several downloads to choose from')
    v, needs, rules = found[0]
    how = 'Its author mentions Kerosene, another mod. If it does nothing by itself, install that too.' if 'Kerosene' in said else ''
    return {
        'schema': 1, 'id': 'gh-' + re.sub('[^a-z0-9]+', '-', home.lower()).strip('-')[:90], 'name': clean(mod['title'], 80), 'author': clean(mod['author'], 60),
        'homepage': 'https://github.com/' + home, 'license': clean(mod.get('license') or '', 40), 'kind': 'mod', 'category': [CATEGORIES[mod['categories'][0]]],
        'summary': {'en': clean(mod['summary'], 300)}, 'description': {}, 'how_to_use': {'en': how} if how else {}, 'images': pictures(home),
        'claims': {'files': [], 'hotkeys': []}, 'requires': [{'id': n} for n in sorted(needs)], 'conflicts': [],
        'versions': [{'version': clean(v['version'], 40), 'released': v['updated_at'][:10],
                      'asset': {'url': v['download_url'], 'sha256': v['sha256'], 'size': v['size']}, 'builds': {},
                      'install': [{'from': a, 'to': b} for a, b in rules], 'changelog': {'en': clean(v.get('changelog') or '', 2000)}}],
        'downloads': mod.get('downloads', 0)}


def clean(text, most):
    text = ''.join(c for c in str(text) if c == '\n' or c.isprintable()).strip()
    return text if len(text) <= most else text[:most - 1].rstrip() + '…'


def read(path, empty):
    return json.loads(path.read_text('utf-8')) if path.exists() else empty


def main(folder):
    old = {m['id']: m for m in read(folder / 'list.json', {'mods': []})['mods']}
    before = read(folder / 'left-out.json', {})
    left = before.get('files', {}) if before.get('rules') == RULES else {}
    if before.get('rules') != RULES:
        old = {}
    source, aviary, refused = (json.loads(get(u)) for u in (SOURCE, AVIARY, REFUSED))
    if len(aviary['mods']) < 300 or len(source['mods']) < 200 or len(refused) < 5:
        raise SystemExit('One of the lists is much shorter than it was. Nothing is changed.')
    theirs = {repo(u).lower() for m in aviary['mods'] for u in [m.get('homepage')] + [(v.get('asset') or {}).get('url') for v in m['versions']]} | {''}
    denied = {r['repo'].lower() for r in refused if r.get('repo')}
    files = {(v.get('asset') or {}).get('sha256') for m in aviary['mods'] for v in m['versions']}

    out, why, ask = [], {}, []
    for mod in source['mods']:
        home, sha = repo(mod['homepage']).lower(), mod['sha256']
        if home in theirs or sha in files:
            continue
        reason = ('refused by aVIary' if home in denied else 'online co-op' if mod['categories'][0] not in CATEGORIES else
                  'few have tried it yet' if mod.get('downloads', 0) < FEWEST else left.get(sha))
        if reason:
            why[mod['homepage']] = reason
            if sha in left:
                left[sha] = reason if left[sha] == reason else left[sha]
            continue
        have = old.get('gh-' + re.sub('[^a-z0-9]+', '-', home).strip('-')[:90])
        if have and have['versions'][0]['asset']['sha256'] in {v['sha256'] for v in mod['versions'] if v['version'] == mod['version']}:
            out.append(have | {'downloads': mod.get('downloads', 0)})
        else:
            ask.append((mod, have))

    fresh, late = {}, []
    pool = jobs.ThreadPoolExecutor(12)
    asked = {pool.submit(look, mod): (mod, have) for mod, have in ask}
    try:
        for done in jobs.as_completed(asked, timeout=240):
            mod, have = asked.pop(done)
            try:
                entry = done.result()
                if have:
                    entry['versions'] = (entry['versions'] + [v for v in have['versions'] if v['version'] != entry['versions'][0]['version']])[:KEPT]
                out.append(entry)
            except Unclear as e:
                why[mod['homepage']] = fresh[mod['sha256']] = str(e)
            except Exception as e:   # the internet: next time
                late.append((mod, have, repr(e)))
    except jobs.TimeoutError:
        late += [(mod, have, 'too slow') for mod, have in asked.values()]
    for mod, have, problem in late:
        print('not read:', mod['homepage'], problem[:100])
        why[mod['homepage']] = 'could not be read this time'
        if have:
            out.append(have)

    now = {m['sha256'] for m in source['mods']}
    seen, single = set(), []
    for m in sorted(out, key=lambda m: -m['downloads']):   # one file under two names is one mod
        sha = m['versions'][0]['asset']['sha256']
        if sha not in seen and m['id'] not in seen:
            seen |= {sha, m['id']}
            single.append(m)
    single.sort(key=lambda m: m['id'])
    if len(single) * 2 < len(old):
        raise SystemExit(f'Only {len(single)} mods, and there were {len(old)}. Nothing is changed.')
    stamp = datetime.datetime.now(datetime.UTC).strftime('%Y-%m-%dT%H:%M:%SZ')
    changed = single != sorted(old.values(), key=lambda m: m['id'])
    if changed:
        text = json.dumps({'schema': 1, 'generated': stamp, 'mods': single}, ensure_ascii=False, separators=(',', ':'))
        (folder / 'list.json').write_text(text, 'utf-8', newline='\n')
    left = {sha: r for sha, r in (left | fresh).items() if sha in now}
    (folder / 'left-out.json').write_text(json.dumps({'rules': RULES, 'files': left, 'why': dict(sorted(why.items()))}, ensure_ascii=False, indent=1) + '\n', 'utf-8', newline='\n')
    print(f'{len(single)} mods, {len(why)} left out,', 'a new list' if changed else 'the same as before')
    sys.stdout.flush()


if __name__ == '__main__':
    import os
    main(Path(sys.argv[1]))
    os._exit(0)   # does not wait for a download that hangs
