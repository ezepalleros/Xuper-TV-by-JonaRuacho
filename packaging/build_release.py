import re
from hashlib import sha256
from shutil import copyfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

root = Path(__file__).resolve().parents[1]
dist = root / 'dist'
dist.mkdir(exist_ok=True)
version = re.search(r'^#define XUPER_VERSION "([0-9.]+)"$', (root / 'include/version.hpp').read_text(), re.M)[1]
install_path = Path('switch/xuperswitch')
runtime = root / 'packaging/runtime' / install_path
assets = ('cacert.pem', 'catalog.m3u', 'font.ttf', 'test.mp4', 'tmdb-logo.png')
protected_names = {
    'proton.conf', 'tmdb.token', 'service.json', 'service.template.json',
    'device_state.json', 'playback_state.json', 'library_state.json',
    'subtitle_cache.srt', 'profiles.json',
}
excluded_suffixes = {'.apk', '.dex', '.conf', '.token', '.log', '.tmp', '.bak', '.pyc'}
third_party_licenses = {
    'lwip.txt': 'lwip/COPYING',
    'wireguard-lwip.txt': 'wireguard-lwip/LICENSE',
    'wireguard-x25519.txt': 'wireguard-lwip/src/crypto/refc/x25519-license.txt',
}
root_files = (
    '.gitignore', 'Makefile', 'Makefile.host', 'LICENSE', 'LICENSE.nlohmann-json',
    'COPYRIGHT.mpv', 'README.md', 'BUILD.md', 'DEPENDENCIAS.md', 'INSTALAR.md',
    'CONTRIBUTING.md', 'CONTROLES.md', 'RANGER.md', 'ROADMAP.md', 'SECURITY.md',
    'VALIDACION.md', 'NOTAS_0.14.2.md', 'NOTAS_0.15.0.md', 'service.example.json', 'icon.jpg',
)
source_dirs = ('.github', 'source', 'include', 'tests', 'licenses', 'third_party', 'img')

nro = root / 'xuperswitch.nro'
if nro.read_bytes()[16:20] != b'NRO0' or (root / 'xuperswitch.nacp').read_bytes()[0x3060:0x3070].split(b'\0', 1)[0] != version.encode():
    raise SystemExit('Compila xuperswitch.nro y xuperswitch.nacp para esta versión.')

switch_zip = dist / f'XuperTV_NX_{version}_Switch.zip'
source_zip = dist / f'XuperTV_NX_{version}_Fuentes.zip'

def public_file(path):
    return (
        path.is_file()
        and not path.is_symlink()
        and '__pycache__' not in path.parts
        and path.name.lower() not in protected_names
        and path.suffix.lower() not in excluded_suffixes
        and not path.name.lower().startswith('.env')
        and not (path.name.lower().startswith('profile-') and path.name.lower().endswith(('-playback_state.json', '-library_state.json')))
    )

def write_public(archive, path):
    if public_file(path):
        archive.write(path, path.relative_to(root).as_posix())

with ZipFile(switch_zip, 'w', ZIP_DEFLATED, compresslevel=9) as archive:
    for name in assets:
        archive.write(runtime / name, (install_path / name).as_posix())
    archive.write(nro, (install_path / nro.name).as_posix())
    archive.write(root / 'packaging/LEEME_PRIMERO.txt', 'LEEME_PRIMERO.txt')
    for path in sorted((root / 'licenses').iterdir()):
        if public_file(path) and path.name != '.gitkeep':
            archive.write(path, 'licencias/' + path.name)
    for name, path in third_party_licenses.items():
        archive.write(root / 'third_party' / path, 'licencias/' + name)
    for name in ('LICENSE', 'LICENSE.nlohmann-json', 'COPYRIGHT.mpv', 'DEPENDENCIAS.md', 'BUILD.md'):
        archive.write(root / name, 'licencias/' + name)

with ZipFile(source_zip, 'w', ZIP_DEFLATED, compresslevel=9) as archive:
    for name in root_files:
        write_public(archive, root / name)
    for folder in source_dirs:
        for path in sorted((root / folder).rglob('*')):
            write_public(archive, path)
    for name in ('build_release.py', 'LEEME_PRIMERO.txt'):
        write_public(archive, root / 'packaging' / name)
    for name in assets:
        write_public(archive, runtime / name)

for path in (switch_zip, source_zip):
    with ZipFile(path) as archive:
        if archive.testzip() is not None or any(
            Path(name).name.lower() in protected_names for name in archive.namelist()
        ):
            raise SystemExit(f'El ZIP {path.name} no pasó la verificación.')

standalone = dist / nro.name
copyfile(nro, standalone)

(dist / 'SHA256SUMS.txt').write_text(
    ''.join(f'{sha256(path.read_bytes()).hexdigest()}  {path.name}\n' for path in (switch_zip, source_zip, standalone)),
    encoding='ascii',
)
print('ZIP de Switch y fuentes verificados. Las configuraciones privadas se instalan por separado.')
