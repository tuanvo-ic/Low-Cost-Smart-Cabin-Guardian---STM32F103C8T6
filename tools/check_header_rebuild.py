#!/usr/bin/env python3
# Run make arm first; GNU Arm tools and make must be on PATH.
from pathlib import Path
import subprocess,hashlib,re,json,os
p=Path(__file__).resolve().parents[1]
logdir=p/'build/header_check';logdir.mkdir(parents=True,exist_ok=True)
env=os.environ.copy()
config=p/'Core/Inc/app_config.h';original=config.read_bytes();firm=p/'build/arm/firmware.bin'
hashfile=lambda f:hashlib.sha256(f.read_bytes()).hexdigest()
initial=hashfile(firm)
results={}
try:
    assert b'#define DRIVER_EMPTY_STABLE_MS 2000U' in original
    config.write_bytes(original.replace(b'#define DRIVER_EMPTY_STABLE_MS 2000U',
                                        b'#define DRIVER_EMPTY_STABLE_MS 2100U'))
    r=subprocess.run(['make','-j4','arm'],cwd=p,env=env,capture_output=True,text=True)
    (logdir/'header_mode0_build.log').write_text(r.stdout+r.stderr)
    assert r.returncode==0,(r.returncode,r.stderr)
    changed=hashfile(firm);count=len(re.findall(r'(?:^|\s)-c\s',r.stdout,re.M))
    assert count>0 and changed!=initial,(count,changed,initial)
    results.update({'header_edit_recompile_commands':count,'original_bin_sha256':initial,
                    'changed_bin_sha256':changed,'changed_firmware':True})
finally:
    config.write_bytes(original)
    r=subprocess.run(['make','-j4','arm'],cwd=p,env=env,capture_output=True,text=True)
    (logdir/'header_restore_build.log').write_text(r.stdout+r.stderr)
    assert r.returncode==0,(r.returncode,r.stderr)
assert hashfile(firm)==initial,'Restoring config must restore the original firmware bytes'
results['restored_identical_firmware']=True
(logdir/'header_rebuild_check.json').write_text(json.dumps(results,indent=2))
print(json.dumps(results))
