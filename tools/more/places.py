"""Where the files of a mod go, told from the names inside its ZIP. In doubt there is no answer, and the mod is left out."""
import re

CODE = ('.asi', '.dll', '.luau')
PROGRAMS = ('.exe', '.bat', '.cmd', '.ps1', '.vbs', '.js', '.scr', '.msi', '.lnk', '.com', '.hta', '.reg', '.py', '.sh')
FOLDERS = ('mods', 'plugins', 'asi', 'scripts', 'packages')
DATA = ('.ini', '.toml', '.cfg', '.ttf', '.otf', '.bin', '.dat', '.ogg', '.mp3', '.wav')   # beside those folders, a mod may need them
# Files that belong to a loader, to the game or to a program that runs it. A mod that brings one of these is not only a mod.
LOADERS = re.compile(r'^(vise_core|vicehook|viceluau|xinput1_4)\.(dll|asi)$', re.I)   # the store has these itself
NOT_A_MOD = re.compile(r'^(xinput1_3|xinput9_1_0|version|dinput8|dxgi|d3d12|winmm|winhttp|dbghelp|nvngx.*|sl\..*|dstorage|'
                       r'viper_.*|scripthookvi|tequila.*|larp.*|vodka.*|modstore)\.(dll|exe)$|\.(rpf|xex|xvc)$', re.I)
PAPERS = re.compile(r'^(read.?me|leia.?me|lisez.?moi|liesmich|license|licence|copying|notice|change.?log|credits|install|instructions?|how.?to|third.?party|sha256|checksums?)', re.I)
PAPER_FOLDERS = re.compile(r'^(docs?|documentation|licen[sc]es?|src|source|sdk|include|screenshots?|previews?|tools?|tests?|verification|setup|installer|optionals?([-_ ].*)?|examples?|linux|macos|sdl3|\.git.*|__macosx)$', re.I)
SETUP = re.compile(r'install|setup|update|deploy|build|launch', re.I)
CHOICES = re.compile(r'optional|variants?|alternativ|choose|pick.?one|(^|[^a-z])(vise|vicehook|kerosene|lite|full)([^a-z]|$)', re.I)


# What may stay behind when a mod is put in place: papers, pictures, and what is for its author or for another case.
SPARE = re.compile(r'\.(txt|rtf|json|png|jpe?g|webp|gif|svg|ico|patch|zip)$|^\.|example', re.I)
SPARE_FOLDERS = re.compile(r'^(compat(ibility)?|patches|addons?)$', re.I)


# Models and textures that VISE gives to the game from its mods folder, and what may lie beside them.
MODELS = re.compile(r'(^|/)mods/(stream|textures|common|platform)/', re.I)
PLAIN = ('.zft', '.zdr', '.zdd', '.ztd', '.ztyp', '.zcd', '.zmap', '.dgtex', '.meta', '.xml', '.json', '.txt', '.md', '.png', '.jpg', '.jpeg', '.webp', '.sha256')


class Unclear(Exception):
    pass


def low(s):
    return s.lower()


def is_paper(name):   # name: without folders
    return bool(PAPERS.match(name)) or '.' not in name or low(name).endswith(
        ('.md', '.pdf', '.html', '.url', '.sha256', '.pdb', '.lib', '.exp', '.map', '.c', '.cpp', '.h', '.hpp', '.cs', '.rs', '.sln', '.vcxproj'))


def only_models(names):
    """No program or script in it, not even an installer: it can only change how things look."""
    files = [n for n in names if not n.endswith('/')]
    return any(MODELS.search(n) for n in files) and all(low(n).endswith(PLAIN) or is_paper(n.rsplit('/', 1)[-1]) and '.' not in n.rsplit('/', 1)[-1] for n in files)


def is_car(names):   # for s21carloader, which adds it to the game
    return any(low(n).endswith(('.s21reg', '.s21models', '/s21car.json')) for n in names)


def places(names, needs):
    """names: every file in the ZIP; needs: {'vise', 'vicehook', ...}. Gives the rules, in the words of aVIary's list."""
    rules = put(names, needs)
    nothing_missing(names, rules)
    return rules


def nothing_missing(names, rules):
    left = [n for n in names if not n.endswith('/') and not any(n == a or a.endswith('/**') and n.startswith(a[:-2]) for a, _ in rules)]
    paths = [n.split('/')[:-1] for n in names if not n.endswith('/')]
    top = next((i for i, level in enumerate(zip(*paths)) if len(set(level)) > 1), min(map(len, paths), default=0))   # the folders all share
    by_loader = {n.rpartition('/')[0] + '/' for n in left if LOADERS.match(n.rsplit('/', 1)[-1])}
    by_loader = {d for d in by_loader if not any(a.startswith(d) for a, _ in rules)} - {'/'}
    for n in left:
        *folders, name = n.split('/')
        inside = [f for f in folders if not re.fullmatch('setup|installer', f, re.I)]   # what is in those does get installed, by its own installer
        if any(PAPER_FOLDERS.match(f) or SPARE_FOLDERS.match(f) or f.startswith('.') for f in inside):
            continue
        if low(name) == 'mod.json':
            raise Unclear('a part of another mod')
        if not SETUP.search(name) and (low(name).endswith('.exe') or low(name).endswith('.py') and len(folders) == top):
            raise Unclear('works with a program')
        if is_paper(name) or SPARE.search(name) or low(name).endswith(PROGRAMS) or LOADERS.match(name):
            continue
        if any(n.startswith(d) for d in by_loader):   # a loader's own files
            continue
        raise Unclear('its installer does more than putting files in place')


def put(names, needs):
    files = [n for n in names if not n.endswith('/') and not any(PAPER_FOLDERS.match(p) for p in n.split('/')[:-1])]
    if any('..' in n.split('/') or n.startswith('/') or ':' in n for n in files):
        raise Unclear('a file with a strange name')
    for n in files:
        if NOT_A_MOD.search(n.rsplit('/', 1)[-1]):
            raise Unclear('brings ' + n.rsplit('/', 1)[-1])
    apps = [n for n in files if low(n).endswith(('.exe', '.py')) and not SETUP.search(n.rsplit('/', 1)[-1])]
    loaders = [n for n in files if LOADERS.match(n.rsplit('/', 1)[-1])]
    if loaders and not needs:
        raise Unclear('brings ' + loaders[0].rsplit('/', 1)[-1])
    files = [n for n in files if not low(n).endswith(PROGRAMS) and n not in loaders]
    vise = 'vise' in needs and 'vicehook' not in needs
    plugins, scripts = ('{exe}/plugins/', '{exe}/scripts/') if vise else ('{mods}/', '{mods}/scripts/')

    # The way most are packed: folders named after where they go.
    roots = {}
    for n in files:
        parts = n.split('/')
        for i, part in enumerate(parts[:-1]):
            if low(part) in FOLDERS:
                roots.setdefault('/'.join(parts[:i]), {}).setdefault(part, []).append(n)
                break
    if len(roots) > 1:
        raise Unclear('several sets of folders')
    rules = []
    if roots:
        root, folders = next(iter(roots.items()))
        start = root + '/' if root else ''
        for folder, inside in sorted(folders.items()):
            kind = low(folder)
            if kind in ('plugins', 'packages') and not vise and 'vise' not in needs:
                raise Unclear(f'{folder}, but not for VISE')
            to = {'mods': '{mods}/', 'plugins': '{exe}/plugins/', 'packages': '{exe}/packages/',
                  'asi': plugins, 'scripts': '{exe}/scripts/' if 'vise' in needs else '{mods}/scripts/'}[kind]
            if kind == 'mods' and vise and any(MODELS.search(n) for n in inside):   # nothing but VISE reads those, from beside the game
                to = '{exe}/mods/'
            if any(a.startswith(f'{start}{folder}/') for a in apps):   # the store never places programs, so it would be half there
                raise Unclear('works with a program')
            if any(a.startswith(f'{start}{folder}/') for a in loaders):   # all but those, one by one
                for first in sorted({n[len(f'{start}{folder}/'):].split('/')[0] for n in inside}):
                    whole = f'{start}{folder}/{first}'
                    if whole in inside:
                        rules.append((whole, to))
                    elif any(a.startswith(whole + '/') for a in loaders):
                        raise Unclear('brings ' + loaders[0].rsplit('/', 1)[-1])
                    else:
                        rules.append((whole + '/**', f'{to}{first}/'))
                continue
            rules.append((f'{start}{folder}/**', to))
        loose = [n for n in files if low(n).endswith(CODE) and not any(n in f for f in folders.values())]
        placed = {n for f in folders.values() for n in f}
        loose += [n for n in files if n.startswith(start) and n not in placed and low(n).endswith(DATA) and 'example' not in low(n)]
        if loose:
            raise Unclear('files beside the folders: ' + loose[0])
        if not any(low(n).endswith(CODE) for f in folders.values() for n in f) and 'mods' not in map(low, folders):
            raise Unclear('nothing the game would load')
        return rules

    code = [n for n in files if low(n).endswith(CODE)]
    if not code:
        raise Unclear('nothing the game would load')
    programs = [n for n in code if not low(n).endswith('.luau')]
    at = {n.rpartition('/')[0] for n in (programs or code)}
    home = min(at, key=len)
    if any(a != home and not (a + '/').startswith(home + '/' if home else '') for a in at):
        raise Unclear('programs in several folders')
    start = home + '/' if home else ''
    here = [n for n in files if n.startswith(start) and '/' not in n[len(start):]]
    if any(low(a).endswith('.exe') and '/' not in a[len(start):] for a in apps if a.startswith(start)):
        raise Unclear('works with a program')
    asi = [n for n in here if low(n).endswith('.asi')]
    if len(asi) > 1 or (not asi and sum(low(n).endswith('.dll') for n in here) > 1):
        raise Unclear('several programs side by side')
    if any(low(n).endswith(CODE) and not n.startswith(start) for n in files):
        raise Unclear('scripts somewhere else')
    if programs:
        to = plugins if asi else '{mods}/'
        if vise and not asi:
            raise Unclear('a .dll for VISE')
    else:
        if 'vise' not in needs:
            raise Unclear('scripts, but not for VISE')
        to = scripts
        if home and any(low(n).endswith(('/init.luau', '/main.luau', '/manifest.json')) for n in here):
            to += home.rsplit('/', 1)[-1] + '/'   # the folder is the mod
    stem = low((asi or code)[0].rsplit('/', 1)[-1].rpartition('.')[0])
    for n in here:
        name = n.rsplit('/', 1)[-1]
        if low(name).endswith('.txt') and not low(name).startswith(stem):
            continue
        if not is_paper(name):
            rules.append((n, to))
    apps = [a for a in apps if low(a).endswith('.exe')]
    for sub in sorted({n[len(start):].split('/')[0] for n in files if n.startswith(start) and '/' in n[len(start):]}):
        if CHOICES.search(sub) or any(low(n).endswith('.asi') and n.startswith(start + sub + '/') for n in files):
            raise Unclear('a choice to make: ' + sub)
        if any(a.startswith(f'{start}{sub}/') for a in apps):
            raise Unclear('works with a program')
        rules.append((f'{start}{sub}/**', f'{to}{sub}/'))
    return rules
