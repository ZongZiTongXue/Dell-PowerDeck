"""Validate and package the local PowerDeck build. No device access."""
from hashlib import sha256
from pathlib import Path
import os, re, json, subprocess
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
os.chdir(root)
build = Path('build')
desc = json.loads((build / 'project_description.json').read_text(encoding='utf-8'))
version = desc['project_version']
assert re.fullmatch(r'\d+\.\d+\.\d+', version)
assert desc['target'] == 'esp32c3' and desc['project_name'] == 'dell_powerdeck'
app = build / desc['app_bin']
binary = app.read_bytes()
assert 65536 < len(binary) <= 0x1e0000 and binary[0] == 0xe9 and binary[12:14] == b'\x05\x00'
assert binary[48:80].split(b'\0')[0].decode() == version
assert binary[80:112].split(b'\0')[0] == b'dell_powerdeck'
assert binary[23] == 1 and sha256(binary[:-32]).digest() == binary[-32:]
www = Path('main/www')
for name in ['app.js','style.css','samples.js','saver.js','index.html','login.html']:
    assert (www/name).read_bytes() in binary, 'Rebuild to include '+name
out = Path('release') / ('v'+version)
out.mkdir(parents=True, exist_ok=True)
# Keep ESP-IDF's internal app name stable. Version the downloadable file only.
firmware = out / f'Dell-PowerDeck-v{version}.bin'
firmware.write_bytes(binary)
html = (www/'index.html').read_text(encoding='utf-8')
html = html.replace('<link rel="stylesheet" href="style.css" />', '<style>\n'+(www/'style.css').read_text(encoding='utf-8')+'\n</style>')
for name in ['samples.js', 'app.js']:
    html = html.replace(f'<script src="{name}"></script>', '<script>\n'+(www/name).read_text(encoding='utf-8')+'\n</script>')
# The device fetches this file on demand. A standalone demo has no adjacent assets.
html = html.replace('</body>', '<script>\n'+(www/'saver.js').read_text(encoding='utf-8')+'\n</script>\n</body>')
assert 'window.saverFrames=' in html
assert '<script src=' not in html and 'href="style.css"' not in html
preview = out / 'PowerDeck-demo.html'
preview.write_text(html,encoding='utf-8')
source = out / f'Dell-PowerDeck-v{version}-source.zip'
include=['README.md','CHANGELOG.md','LICENSE','CMakeLists.txt','sdkconfig.defaults','partitions.csv','.clang-format','.gitignore']
files = [Path(f) for f in include]
private_docs = {Path('docs/交接文档.md'), Path('HARDWARE-NOTES.md')}
for folder in ['main','components','docs','tests','tools']:
    files += [p for p in Path(folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts and p not in private_docs and 'legacy' not in p.parts]
if Path('.git').exists():
    tracked = subprocess.check_output(['git', 'ls-files', '-z']).decode('utf-8').split('\0')
    allowed = {Path(p) for p in tracked if p}
    files = [p for p in files if p in allowed]
    assert set(files) == allowed, 'Review source archive selection against Git index'
assert Path('main/www/saver.js') in files and Path('main/salary_cat.LICENSE') in files
with ZipFile(source,'w',compression=ZIP_DEFLATED,compresslevel=9) as z:
    for path in sorted(files): z.write(path,'Dell-PowerDeck/'+path.as_posix())
with ZipFile(source) as z:
    assert z.testzip() is None and len(z.namelist())==len(files)
manifest = out / 'SHA256SUMS.txt'
manifest.write_text(''.join(f'{sha256(p.read_bytes()).hexdigest()}  {p.name}\n' for p in (firmware,preview,source)),encoding='ascii')
print('Release',version,len(files),'source files,',len(binary),'firmware bytes')
print(manifest.read_text())
