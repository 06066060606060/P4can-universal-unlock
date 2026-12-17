"""Exercise multilingual packaging with a fake compiler; never compile firmware."""
from pathlib import Path
import tempfile, subprocess, shutil, hashlib
project=Path(__file__).resolve().parents[1]
for script,revisions in [('Compile-P4-All-Variants.ps1',['REV1.X','REV3.X']),('Compile-P4-REV3.ps1',['REV3.X'])]:
 with tempfile.TemporaryDirectory(prefix='p4-build-test-') as tmp:
  root=Path(tmp)/'P4-CAN-Universal-v9.99.0';root.mkdir()
  for name in ['Compile-P4-All-Variants.ps1','Compile-P4-REV3.ps1','tools/prepare_dashboard_build.py','tools/build_dashboard.py']:
   p=root/name;p.parent.mkdir(exist_ok=True);shutil.copy(project/name,p)
  (root/'P4-CAN-Universal-v9.99.0.ino').write_text('// mock')
  (root/'dashboard_source.html').write_text('original English dashboard')
  (root/'index_html.h').write_text('original English header')
  (root/'index_html_zh.h').write_text('original Chinese header')
  (root/'index_html_tw.h').write_text('original Traditional header')
  (root/'zh-CN').mkdir();(root/'zh-CN/dashboard_source.zh-CN.html').write_bytes('<html>中文</html>'.encode())
  (root/'zh-TW').mkdir();(root/'zh-TW/dashboard_source.zh-TW.html').write_bytes('<html>繁體中文</html>'.encode())
  before={p.relative_to(root):hashlib.sha256(p.read_bytes()).digest() for p in root.rglob('*') if p.is_file()}
  (root/'fake.py').write_text('''import sys,gzip,re
from pathlib import Path
p=Path(sys.argv[sys.argv.index('--output-dir')+1]);p.mkdir(parents=True,exist_ok=True)
sketch=Path(sys.argv[-1]);name=next(sketch.glob('*.ino')).name
assert 'multilingual-' in str(sketch)
for header,source in [('index_html.h','dashboard_source.html'),('index_html_zh.h','zh-CN/dashboard_source.zh-CN.html'),('index_html_tw.h','zh-TW/dashboard_source.zh-TW.html')]:
 data=bytes(int(v,16) for v in re.findall(r'0x([0-9A-Fa-f]{2})',(sketch/header).read_text()))
 assert gzip.decompress(data)==(sketch/source).read_bytes()
assert 'original English' in (sketch/'dashboard_source.html').read_text()
assert '#include "index_html_zh.h"' in (sketch/'index_html.h').read_text()
assert '#include "index_html_tw.h"' in (sketch/'index_html.h').read_text()
for suffix in ['bin','merged.bin','bootloader.bin','partitions.bin']:
 (p/(name+'.'+suffix)).write_bytes(b'test-firmware')
''',encoding='utf8')
  cli=root/'fake-cli.cmd';cli.write_text('@echo off\npython "%~dp0fake.py" %*\nexit /b %errorlevel%\n')
  result=subprocess.run(['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',str(root/script),'-ArduinoCli',str(cli),'-DryRun'],capture_output=True,text=True)
  assert result.returncode==0,result.stdout+result.stderr
  assert not (root/'build_variants').exists() and not (root/'Final-Build').exists()
  result=subprocess.run(['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',str(root/script),'-ArduinoCli',str(cli)],capture_output=True,text=True)
  assert result.returncode==0,result.stdout+result.stderr
  expected={f'P4-CAN-Universal-v9.99.0.{kind}.{rev}{suffix}' for kind,suffix in [('OTA','.bin'),('FULLFLASH','.merged.bin')] for rev in revisions}
  assert {p.name for p in (root/'Final-Build').iterdir()}==expected
  assert not (root/'build_variants').exists()
  for name,digest in before.items():assert hashlib.sha256((root/name).read_bytes()).digest()==digest,name
print('PASS: multilingual REV1/REV3 + REV3-only packaging, automatic generation, dry run, four/two outputs, cleanup and untouched originals')
