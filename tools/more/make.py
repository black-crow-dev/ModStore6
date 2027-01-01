"""Makes the second list of mods: those on GitHub that aVIary doesn't have. See docs/MORE-MODS.md.

    python tools/more/make.py <folder>      writes list.json and left-out.json there, and starts from those that are there already
"""
import concurrent.futures as jobs
import datetime
import json
import re
import sys
from pathlib import Path

import hub
from places import Unclear, is_car, only_models, places
from remote import Zip, get, pictures, program

SOURCE = 'https://raw.githubusercontent.com/Zcc09/awesome-gta6-mods/main/catalog.json'
AVIARY = 'https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/published/index.json'
REFUSED = 'https://raw.githubusercontent.com/CrumbleCode/aVIary-registry/main/denylist.json'
RULES = 4             # one more when the rules change: everything is looked at again
FEWEST = 25           # downloads, and days since the project was made: what nobody has tried yet can wait
DAYS = 3
FEWEST_MODELS = 5     # downloads, when there is no program or script in it
CLOSED = 50           # downloads, when its project has no source code to look at
KEPT = 5              # versions
CATEGORIES = {'Mod menus and trainers': 'menus', 'Gameplay and scripts': 'gameplay', 'Quality of life': 'gameplay', 'Interface and HUD': 'gameplay',
              'Appearance and characters': 'characters', 'Vehicles and driving': 'vehicles', 'Audio and radio': 'music',
              'Graphics and weather': 'tools', 'Localization and subtitles': 'tools', 'Utilities and fixes': 'tools'}
OTHER_FILES = re.compile(r'(?<!manual.)install|setup|source|linux|ps5|macos|debug|symbols|sdk', re.I)
GAME = re.compile(r'gta.?(6|vi\b)|grand theft auto.?(6|vi\b)|leonida|vicehook|\bvise\b', re.I)
ONLINE = re.compile(r'multi.?player|co-?op\b|\bonline\b|\bserver\b', re.I)
NOT_HERE = (('for another game', re.compile(r'shvdn|viper (framework|loader)|classic gta|san andreas|vice city stories|fivem|redm|\bgta ?(v|5)\b(?!.*\bgta ?(vi|6)\b)', re.I)),
            ('for another system', re.compile(r'apple silicon|\bps5\b(?!.*\b(pc|windows)\b)|recity', re.I)),
            ('for adults only', re.compile(r'\bnud(e|es|ity)\b|naked|nsfw|porn|\bsex(y|ual)?\b|topless|stripper', re.I)))
NOT_A_MOD = re.compile(r'launcher|loader|manager|template|\bsdk\b', re.I)   # in its name
FETCHES = re.compile(rb'Invoke-WebRequest|Start-BitsTransfer|DownloadFile|\bcurl(\.exe)?\s+-', re.I)
BLOCKED = Path(__file__).with_name('blocked.txt')
OURS = 'black-crow-dev/modstore6'
NOISE = re.compile(r'\s*[-·|(]*\s*portwatch-verify[-\w]*\)?', re.I)
OTHER_LOADERS = {'ScriptHookVI', 'Veyra', 'OpenSix'}


class Few(Exception):
    pass


def repo(url):
    m = re.match(r'https://github\.com/([\w.-]+/[\w.-]+?)(\.git)?(/|$)', url or '')
    return m[1] if m else ''


def made_for(package, names, said):
    """VISE or ViceHook: the program itself says it, and the list's word only counts when it doesn't."""
    asi = [n for n in names if n.lower().endswith('.asi')]
    if is_car(names):
        if asi or any(n.lower().endswith('.luau') and 'optional' not in n.lower() for n in names):
            raise Unclear('a car with parts for something else')
        return {'s21carloader'}
    if only_models(names):
        return {'vise'}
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
        scripts = sorted((n for n in names if n.lower().endswith('.luau')), key=lambda n: (n.count('/'), n))[:4]
        if not any(re.search(rb'\bvise\s*\.|@?vise/|VISE::', package.read(n)) for n in scripts):
            raise Unclear('scripts, but not for VISE')
        if any(n.rsplit('/', 1)[-1].lower() == 'example.luau' for n in names):
            raise Unclear('an example for authors')
        needs.add('vise')
    elif not asi and said & (OTHER_LOADERS | {'VISE', 'ViceHook'}):
        raise Unclear('needs ' + ' or '.join(sorted(said)) + ', and its file does not say how')
    return needs


def whole(package):
    """Not when its installer gets the rest from somewhere."""
    for n in package.names():
        if re.search(r'(install|setup)[^/]*\.(ps1|bat|cmd)$', n, re.I) and not re.search('uninstall', n, re.I) and FETCHES.search(package.read(n)):
            raise Unclear('its installer downloads more')


def shelf(names):
    """Clothes and cars are told from what is inside."""
    ends = {n.lower().rpartition('.')[2] for n in names}
    if is_car(names) or only_models(names) and 'zft' in ends:
        return ['cars']
    return ['clothes'] if only_models(names) and 'zdd' in ends else []


def look(mod):
    """The entry for the newest version of a mod, in the format of aVIary's list."""
    home = repo(mod['homepage'])
    start = f'https://github.com/{home}/releases/download/'.lower()
    said = set(mod.get('requires') or [])
    newest = [v for v in mod['versions'] if v['version'] == mod['version']]
    plain = [v for v in newest if v['file_name'].lower().endswith(('.zip', '.asi', '.dll', '.luau')) and not OTHER_FILES.search(v['file_name'])]
    if not plain:
        raise Unclear('only an installer, or another kind of file')
    if len(plain) > 4:
        raise Unclear('several downloads to choose from')
    if mod.get('few') and not any(v['file_name'].lower().endswith('.zip') for v in plain):
        raise Few
    found, why, packed = [], None, set()
    for v in sorted(plain, key=lambda v: not v['file_name'].lower().endswith('.zip')):
        try:
            if v['file_name'].lower() in packed:
                continue   # the same program, out of its ZIP
            if not v['download_url'].lower().startswith(start) or not re.fullmatch('[0-9a-f]{64}', v['sha256']) or not 0 < v['size'] < 2 << 30:
                raise Unclear('a download from somewhere else')
            package = Zip(v['download_url'], v['size'])
            packed |= {n.rsplit('/', 1)[-1].lower() for n in package.names()}
            if mod.get('few') and not only_models(package.names()):
                raise Few
            needs = made_for(package, package.names(), said - {'Kerosene'})
            rules = places(package.names(), needs)
            whole(package)
            found.append((v, needs, rules, shelf(package.names())))
        except Unclear as e:
            why = e
    if not found:
        raise why
    if len(found) == 2 and {tuple(f[1]) for f in found} == {('vise',), ('vicehook',)}:   # one for each: VISE runs more of the other's
        found = [f for f in found if 'vicehook' in f[1]]
    if len(found) > 1:
        raise Unclear('several downloads to choose from')
    v, needs, rules, kinds = found[0]
    if not needs and not GAME.search(mod['text']):
        raise Unclear('nothing says that it is for this game')
    how = ['Its author mentions Kerosene, another mod. If it does nothing by itself, install that too.'] if 'Kerosene' in said else []
    if re.search(r'\badd-?on (do|for|to|pour|para)\b|\baddon\b', mod['summary'], re.I):
        how.append('This is an add-on for another mod, which it needs. Its page says which one.')
    if 's21carloader' in needs:
        how = ['A new car, which replaces none of the game. Get it with a mod menu that can spawn add-on cars. Its page has its name and code.']
    how = ' '.join(how)
    return {
        'schema': 1, 'id': 'gh-' + slug(home), 'name': clean(mod['title'], 80), 'author': clean(mod['author'], 60),
        'homepage': 'https://github.com/' + home, 'license': clean(mod.get('license') or '', 40), 'kind': 'mod', 'category': kinds + [mod['kind']],
        'summary': {'en': clean(NOISE.sub('', mod['summary']), 300)}, 'description': {}, 'how_to_use': {'en': how} if how else {}, 'images': pictures(home),
        'claims': {'files': [], 'hotkeys': []}, 'requires': [{'id': n} for n in sorted(needs)], 'conflicts': [],
        'versions': [{'version': clean(v['version'], 40), 'released': v['updated_at'][:10],
                      'asset': {'url': v['download_url'], 'sha256': v['sha256'], 'size': v['size']}, 'builds': {},
                      'install': [{'from': a, 'to': b} for a, b in rules], 'changelog': {'en': clean(v.get('changelog') or '', 2000)}}],
        'downloads': mod['downloads'], 'repo_created': mod['created']}


def unfit(mod):
    """Why it has no place here, from what its author wrote about it."""
    if mod['online']:
        return 'online co-op'
    if NOT_A_MOD.search(mod['title']) or re.match(r'\W*(a |an |the )?(\w+ )?launcher\b', mod['summary'], re.I):
        return 'not a mod'
    return next((why for why, words in NOT_HERE if words.search(mod['title'] + ' ' + mod['summary'])), None)


def few(mod, young):
    """Why it has to wait, unless there is nothing but models in it."""
    if not mod['source'] and mod['downloads'] < CLOSED:
        return 'no source code in the project, and few have tried it'
    return 'few have tried it yet' if mod['downloads'] < FEWEST or mod['created'] > young else None


def slug(home):
    return re.sub('[^a-z0-9]+', '-', home.lower()).strip('-')[:90]


def plain_name(text):   # 'GTA6 Mod Worldsmith' and 'WorldSmith' are one
    return re.sub(r'[^a-z0-9]', '', re.sub(r'\b(gta|grand theft auto)[ _-]*(6|vi|v1)\b|gta(6|vi)|\b(mod|for|the|vise|vicehook|vodka|port)\b', ' ', text.lower().replace('_', ' ').replace('-', ' ')))


def programs(mod):   # the names of its .asi, .dll and .luau, as far as the list says them
    out = set()
    for v in mod['versions'][:3] if 'schema' in mod else mod['versions']:
        out |= {(rule.get('from') or '').rsplit('/', 1)[-1].lower() for rule in v.get('install') or []}
    out |= {f.rsplit('/', 1)[-1].lower() for f in (mod.get('claims') or {}).get('files') or []}
    return {n for n in out if n.endswith(('.asi', '.dll', '.luau')) and '*' not in n and n not in ('init.luau', 'main.luau', 'vi_radio.asi')}


def clean(text, most):
    text = ''.join(c for c in str(text) if c == '\n' or c.isprintable()).strip()
    return text if len(text) <= most else text[:most - 1].rstrip() + '…'


def read(path, empty):
    return json.loads(path.read_text('utf-8')) if path.exists() else empty


def gather(folder):
    """Every project known so far, with what GitHub says about it now, as entries like those of awesome-gta6-mods."""
    known = set(read(folder / 'found.json', []))
    awesome = {repo(m['homepage']).lower(): m for m in json.loads(get(SOURCE))['mods']}
    if len(awesome) < 200:
        raise SystemExit('One of the lists is much shorter than it was. Nothing is changed.')
    known |= {n.lower() for n in hub.search(everything=not known)} | set(awesome) - {''}
    (folder / 'found.json').write_text(json.dumps(sorted(known), indent=0) + '\n', 'utf-8', newline='\n')
    said = hub.facts(known)
    if len(said) * 2 < len(known):
        raise SystemExit('GitHub said little about the projects. Nothing is changed.')
    old = (datetime.datetime.now(datetime.UTC) - datetime.timedelta(days=30)).strftime('%Y-%m-%dT%H:%M:%SZ')   # and still no release: the search finds it again if that changes
    known = {n for n in known if n not in said or not said[n] or said[n]['releases']['nodes'] or said[n]['createdAt'] > old}
    (folder / 'found.json').write_text(json.dumps(sorted(known), indent=0) + '\n', 'utf-8', newline='\n')
    out, unread = {}, {n for n, facts in said.items() if not facts}
    for name, facts in said.items():
        mod = facts and hub.entry(facts)
        if not mod:
            continue
        mod['downloads'] = sum(a['downloadCount'] for r in facts['releases']['nodes'] for a in r['releaseAssets']['nodes'])
        mod |= {'created': facts['createdAt'], 'parent': ((facts['parent'] or {}).get('nameWithOwner') or '').lower(), 'online': bool(ONLINE.search(mod['text']))}
        if theirs := awesome.get(name):   # people wrote these
            mod |= {'title': theirs['title'], 'requires': sorted(set(mod['requires']) | set(theirs.get('requires') or [])), 'downloads': max(mod['downloads'], theirs.get('downloads') or 0),
                    'online': theirs['categories'][0] not in CATEGORIES, 'text': mod['text'] + ' GTA VI'}
            mod['kind'] = CATEGORIES.get(theirs['categories'][0], mod['kind'])
        out[facts['nameWithOwner'].lower()] = mod
    return out, unread


def main(folder):
    old = {m['id']: m for m in read(folder / 'list.json', {'mods': []})['mods']}
    before = read(folder / 'left-out.json', {})
    left = before.get('files', {}) if before.get('rules') == RULES else {}
    again = before.get('rules') != RULES
    code = set() if again else set(before.get('code', []))   # downloads that hold more than models
    aviary, refused = (json.loads(get(u)) for u in (AVIARY, REFUSED))
    if len(aviary['mods']) < 300 or len(refused) < 5:
        raise SystemExit('One of the lists is much shorter than it was. Nothing is changed.')
    source, unread = gather(folder)
    theirs = {repo(u).lower() for m in aviary['mods'] for u in [m.get('homepage')] + [(v.get('asset') or {}).get('url') for v in m['versions']]} | {''}
    denied = {r['repo'].lower() for r in refused if r.get('repo')}
    ours = {line.split('#')[0].strip().lower() for line in BLOCKED.read_text('utf-8').splitlines()} - {''}
    files = {(v.get('asset') or {}).get('sha256') for m in aviary['mods'] for v in m['versions']}
    titles = {plain_name(m['name']) for m in aviary['mods']} - {''}
    parts = set().union(*map(programs, aviary['mods']))
    young = (datetime.datetime.now(datetime.UTC) - datetime.timedelta(days=DAYS)).strftime('%Y-%m-%dT%H:%M:%SZ')

    had = [m for m in old.values() if not ours & {(h := repo(m['homepage']).lower()), h.split('/')[0]}]
    out, why, ask = [m for m in had if repo(m['homepage']).lower() in unread], {}, []
    for home, mod in source.items():
        shas = {v['sha256'] for v in mod['versions']}
        mod['key'] = min(shas)
        if home in theirs or home == OURS or shas & files:
            continue
        reason = ('refused by us' if ours & {home, home.split('/')[0], mod['parent']} else 'refused by aVIary' if home in denied or mod['parent'] in denied else
                  'a copy of a mod in aVIary' if mod['parent'] in theirs - {''} or plain_name(mod['title']) in titles else
                  unfit(mod) or left.get(mod['key']))
        mod['few'] = few(mod, young)
        if not reason and mod['few'] and (mod['downloads'] < FEWEST_MODELS or mod['created'] > young or mod['key'] in code):
            reason = mod['few']
        if reason:
            why[mod['homepage']] = reason
            continue
        have = old.get('gh-' + slug(home))
        if have and not again and have['versions'][0]['asset']['sha256'] in shas:
            out.append(have | {'downloads': mod['downloads']})
        else:
            ask.append((mod, have))

    fresh, late = {}, []
    pool = jobs.ThreadPoolExecutor(16)
    asked = {pool.submit(look, mod): (mod, have) for mod, have in ask}
    try:
        for done in jobs.as_completed(asked, timeout=420):
            mod, have = asked.pop(done)
            try:
                entry = done.result()
                if have:
                    entry['versions'] = (entry['versions'] + [v for v in have['versions'] if v['version'] != entry['versions'][0]['version']])[:KEPT]
                out.append(entry)
            except Few:
                why[mod['homepage']] = mod['few']
                code.add(mod['key'])
            except Unclear as e:
                why[mod['homepage']] = fresh[mod['key']] = str(e)
            except Exception as e:   # the internet: next time
                late.append((mod, have, repr(e)))
    except jobs.TimeoutError:
        late += [(mod, have, 'too slow') for mod, have in asked.values()]
    for mod, have, problem in late:
        print('not read:', mod['homepage'], problem[:100])
        why[mod['homepage']] = 'could not be read this time'
        if have:
            out.append(have)

    now = {m['key'] for m in source.values()}
    seen, single = set(), []
    for m in sorted(out, key=lambda m: -m['downloads']):   # one mod under two names: the one more people have
        sha = m['versions'][0]['asset']['sha256']
        name = plain_name(m['name']) or m['id']
        if programs(m) & parts:
            why[m['homepage']] = 'a copy of a mod in aVIary'
        elif sha in seen or name in seen:
            why[m['homepage']] = 'a copy of another one here'
        else:
            seen |= {sha, name}
            single.append(m)
    single.sort(key=lambda m: m['id'])
    if len(single) * 2 < len(had):
        raise SystemExit(f'Only {len(single)} mods, and there were {len(had)}. Nothing is changed.')
    stamp = datetime.datetime.now(datetime.UTC).strftime('%Y-%m-%dT%H:%M:%SZ')
    changed = single != sorted(old.values(), key=lambda m: m['id'])
    if changed:
        text = json.dumps({'schema': 1, 'generated': stamp, 'mods': single}, ensure_ascii=False, separators=(',', ':'))
        (folder / 'list.json').write_text(text, 'utf-8', newline='\n')
    left = {sha: r for sha, r in (left | fresh).items() if sha in now}
    (folder / 'left-out.json').write_text(json.dumps({'rules': RULES, 'files': left, 'code': sorted(code & now), 'why': dict(sorted(why.items()))}, ensure_ascii=False, indent=1) + '\n', 'utf-8', newline='\n')
    print(f'{len(single)} mods, {len(why)} left out,', 'a new list' if changed else 'the same as before')
    sys.stdout.flush()


if __name__ == '__main__':
    import os
    main(Path(sys.argv[1]))
    os._exit(0)   # does not wait for a download that hangs
