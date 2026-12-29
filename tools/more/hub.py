"""Finds mods on GitHub itself: what its search gives, and what each project has released."""
import concurrent.futures as jobs
import json
import os
import re
import subprocess
import time
import urllib.error
import urllib.parse
import urllib.request

BEGAN = '2026-11-01'   # nobody made mods for the game before
QUERIES = ('topic:gta6-mod', 'topic:gta6-mods', 'topic:gtavi-mods', 'topic:gta-vi-mod', 'topic:vicehook', 'topic:vise topic:gta6', 'topic:gtavi',
           f'topic:gta-vi created:>{BEGAN}', f'topic:gta6 created:>{BEGAN}', f'vicehook in:name,description,readme created:>{BEGAN}',
           f'vise gta in:name,description,readme created:>{BEGAN}', f'gta6 mod in:name,description,readme created:>{BEGAN}',
           f'"gta vi" mod in:name,description,readme created:>{BEGAN}', f'"gta 6" mod in:name,description,readme created:>{BEGAN}')
FACTS = '''nameWithOwner isFork isArchived description createdAt licenseInfo { spdxId } languages(first: 8) { nodes { name } } parent { nameWithOwner } repositoryTopics(first: 15) { nodes { topic { name } } }
  releases(first: 5, orderBy: {field: CREATED_AT, direction: DESC}) { nodes { tagName isDraft isPrerelease publishedAt description
    releaseAssets(first: 20) { nodes { name size downloadCount digest downloadUrl } } } }'''


def token():
    if 'GH_TOKEN' not in os.environ:   # by hand: the one of the gh program
        os.environ['GH_TOKEN'] = subprocess.run(['gh', 'auth', 'token'], capture_output=True, text=True, check=True).stdout.strip()
    return os.environ['GH_TOKEN']


def call(path, body=None):
    asks = {'User-Agent': 'modstore-list', 'Authorization': 'Bearer ' + token(), 'Accept': 'application/vnd.github+json'}
    with urllib.request.urlopen(urllib.request.Request('https://api.github.com/' + path, body and json.dumps(body).encode(), asks), timeout=30) as reply:
        return json.load(reply)


def search(everything, seconds=420):
    """Names of projects. Everything: all pages, a few minutes. Else only what changed lately."""
    names, end = set(), time.monotonic() + seconds
    todo = [(q, 1) for q in QUERIES]
    while todo and time.monotonic() < end:
        q, page = todo.pop(0)
        try:
            got = call('search/repositories?' + urllib.parse.urlencode({'q': q, 'per_page': 100, 'page': page, 'sort': 'updated'}))
        except urllib.error.HTTPError as e:
            if e.code not in (403, 429):
                raise
            todo.insert(0, (q, page))   # 30 searches a minute
            time.sleep(15)
            continue
        names |= {r['full_name'] for r in got['items']}
        if everything and page < 10 and got['total_count'] > 100 * page:
            todo.append((q, page + 1))
    if todo:
        print('search: not finished,', len(todo), 'left')
    return names


def facts(names):
    """What GitHub says about each project, by the name asked for, in lowercase. None: could not be read now."""
    def some(part):
        ask = ' '.join('r%d: repository(owner: %s, name: %s) { %s }' % (i, *map(json.dumps, n.split('/')), FACTS) for i, n in enumerate(part))
        for attempt in range(4):
            try:
                got = call('graphql', {'query': '{ ' + ask + ' }'}).get('data')
                if got:
                    return {n.lower(): got[f'r{i}'] for i, n in enumerate(part) if got.get(f'r{i}')}
            except urllib.error.HTTPError as e:
                if e.code in (403, 429):   # too fast: the same again, later
                    time.sleep(min(60, int(e.headers.get('Retry-After') or 20)))
                    continue
            except (OSError, ValueError):
                pass
            if len(part) > 1:   # too much to ask for at once
                return some(part[:len(part) // 2]) | some(part[len(part) // 2:])
            time.sleep(2 + 8 * attempt)
        print('project: could not be read:', part[0])
        return {part[0].lower(): None}
    names, out = sorted(names), {}
    with jobs.ThreadPoolExecutor(4) as pool:
        for got in pool.map(some, [names[i:i + 25] for i in range(0, len(names), 25)]):
            out |= got
    return out


def newest(repo):
    """Its newest finished release that has files."""
    all_ = [r for r in repo['releases']['nodes'] if not r['isDraft'] and r['releaseAssets']['nodes']]
    return next((r for r in all_ if not r['isPrerelease']), all_[0] if all_ else None)


KINDS = (('music', r'radio|spotify|music|soundtrack'), ('camera', r'camera|first.?person|photo'), ('menus', r'trainer|mod.?menu'),
         ('vehicles', r'\bcars?\b|vehicle|driv(e|ing)|gearbox|traffic|garage|bikes?\b|plane|helicopter|wheel'), ('weapons', r'weapon|guns?\b|recoil'),
         ('characters', r'outfit|cloth|\bpeds?\b|skins?\b|tattoo|hair|model.?(swap|replace)|npc'), ('tools', r'\bfps\b|performance|subtitle|translat|language|resolution|framework|loader'))


def entry(repo):
    """The same as an entry of awesome-gta6-mods has."""
    r = newest(repo)
    if not r:
        return None
    text = ' '.join([repo['nameWithOwner'].split('/')[1], repo['description'] or ''] + [t['topic']['name'] for t in repo['repositoryTopics']['nodes']])
    files = [{'version': re.sub(r'^v(?=\d)', '', r['tagName']), 'download_url': a['downloadUrl'], 'file_name': a['name'], 'size': a['size'],
              'sha256': (a['digest'] or '').removeprefix('sha256:'), 'updated_at': r['publishedAt'], 'changelog': r['description'] or ''} for a in r['releaseAssets']['nodes']]
    owner, name = repo['nameWithOwner'].split('/')
    said = [n for n, w in (('VISE', r'\bvise\b'), ('ViceHook', 'vicehook'), ('Kerosene', 'kerosene'), ('ScriptHookVI', 'scripthookvi'), ('OpenSix', 'opensix')) if re.search(w, text, re.I)]
    return {'homepage': 'https://github.com/' + repo['nameWithOwner'], 'title': re.sub(r'(?<=[a-z\d])[-_]+(?=\w)', ' ', name), 'author': owner, 'version': files[0]['version'],
            'summary': repo['description'] or '', 'kind': next((k for k, w in KINDS if re.search(w, text, re.I)), 'gameplay'), 'requires': said,
            'license': (repo['licenseInfo'] or {}).get('spdxId', '').replace('NOASSERTION', ''), 'versions': files, 'text': text,
            'source': any(n['name'] not in ('HTML', 'CSS', 'Batchfile', 'PowerShell', 'Shell', 'Dockerfile') for n in repo['languages']['nodes'])}
