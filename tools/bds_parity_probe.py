#!/usr/bin/env python3
"""Capture 6,144 primary block identifiers from a local BDS Script API world.

Use a dedicated, stopped reference server extraction, never a running server. A
unique temporary world and behavior pack are created and removed; server.properties
is restored in finally. No client, authentication bypass, or executable patching.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import uuid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bds_dir', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--seed', type=int, default=42)
    parser.add_argument('--chunk-x', type=int, default=0)
    parser.add_argument('--chunk-z', type=int, default=0)
    parser.add_argument('--server-version', default='1.26.65.1')
    args = parser.parse_args()
    base = args.bds_dir.resolve()
    exe = base / ('bedrock_server.exe' if os.name == 'nt' else 'bedrock_server')
    properties = base / 'server.properties'
    if not exe.is_file() or not properties.is_file():
        parser.error('supply an unpacked BDS directory')
    if abs(args.chunk_x) > 1874990 or abs(args.chunk_z) > 1874990:
        parser.error('chunk outside supported world coordinates')
    original = properties.read_bytes()
    uid = uuid.uuid4()
    name = 'perlite-reference-' + uid.hex
    pack = base / 'development_behavior_packs' / name
    world = base / 'worlds' / name
    lock = base / '.perlite-reference-probe.lock'
    try:
        fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        os.close(fd)
    except FileExistsError:
        parser.error('another probe may be using this directory')
    x0, z0 = args.chunk_x * 16, args.chunk_z * 16
    process = None
    log_path = args.output.with_suffix('.log').resolve()
    try:
        (pack / 'scripts').mkdir(parents=True)
        world.mkdir(parents=True)
        (pack / 'manifest.json').write_text(json.dumps({
            'format_version': 2,
            'header': {'name': name, 'description': 'Local reference probe', 'uuid': str(uid), 'version': [1, 0, 0], 'min_engine_version': [1, 21, 0]},
            'modules': [{'type': 'script', 'language': 'javascript', 'uuid': str(uuid.uuid4()), 'version': [1, 0, 0], 'entry': 'scripts/main.js'}],
            'dependencies': [{'module_name': '@minecraft/server', 'version': '2.0.0'}]
        }), encoding='utf-8')
        (pack / 'scripts' / 'main.js').write_text(f'const x0={x0},z0={z0};\n' + r'''
import {world,system} from '@minecraft/server';
let tries=0;
const job=system.runInterval(()=>{
 if(++tries>100){system.clearRun(job);console.warn('PARITY_TIMEOUT');return;}
 try {
 const dim=world.getDimension('overworld');const rows=[];
 for(let x=x0;x<x0+16;x+=4)for(let z=z0;z<z0+16;z+=4){
   const run=[];let prev='',start=-64;
   for(let y=-64;y<320;y++){
    const b=dim.getBlock({x,y,z});if(!b)return;
    const n=b.typeId;if(n!==prev){if(prev)run.push([start,y-1,prev]);prev=n;start=y;}
   }
   run.push([start,319,prev]);rows.push([x,z,run]);
 }
 for(const row of rows)console.warn('PARITY_COLUMN '+JSON.stringify(row));
 console.warn('PARITY_DONE');system.clearRun(job);
 }catch(e){if(tries%20===1)console.warn('PARITY_RETRY '+String(e));}
},20);''', encoding='utf-8')
        (world / 'world_behavior_packs.json').write_text(json.dumps([{'pack_id': str(uid), 'version': [1, 0, 0]}]), encoding='utf-8')
        text = original.decode('utf-8')
        for key, val in {'level-name': name, 'level-seed': str(args.seed), 'level-type': 'DEFAULT', 'content-log-console-output-enabled': 'true', 'content-log-file-enabled': 'true'}.items():
            text, count = re.subn(r'(?m)^' + re.escape(key) + r'=.*$', lambda _: key + '=' + val, text)
            if not count:
                text += '\n' + key + '=' + val + '\n'
        properties.write_text(text, encoding='utf-8')
        log_path.parent.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ)
        if os.name != 'nt':
            env['LD_LIBRARY_PATH'] = str(base) + (':' + env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH') else '')
        with log_path.open('w', encoding='utf-8') as log:
            process = subprocess.Popen([str(exe)], cwd=base, env=env, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)
            for _ in range(600):
                text = log_path.read_text(encoding='utf-8', errors='replace')
                if 'Server started.' in text:
                    break
                if process.poll() is not None:
                    raise RuntimeError('BDS exited before startup')
                time.sleep(.1)
            else:
                raise RuntimeError('BDS startup timed out')
            process.stdin.write(f'tickingarea add circle {x0+8} 70 {z0+8} 2 parity-sample\n')
            process.stdin.flush()
            for _ in range(600):
                text = log_path.read_text(encoding='utf-8', errors='replace')
                if 'PARITY_DONE' in text:
                    break
                if 'PARITY_TIMEOUT' in text or process.poll() is not None:
                    raise RuntimeError('BDS reference sample failed; see log')
                time.sleep(.2)
            else:
                raise RuntimeError('BDS sample timed out; see log')
            columns = [json.loads(line.split('PARITY_COLUMN ', 1)[1]) for line in text.splitlines() if 'PARITY_COLUMN ' in line]
            if len(columns) != 16 or sum(hi-lo+1 for _,_,runs in columns for lo,hi,_ in runs) != 6144:
                raise RuntimeError('incomplete reference sample')
            actual_version = re.search(r'Version: ([\d.]+)', text)
            if actual_version and actual_version.group(1) != args.server_version:
                raise RuntimeError('BDS version differs from --server-version: ' + actual_version.group(1))
            args.output.write_text(json.dumps({'server_version': args.server_version, 'seed': args.seed, 'chunk': [args.chunk_x,args.chunk_z], 'measurement': 'primary block identifiers via Script API', 'columns': columns}, separators=(',', ':'))+'\n', encoding='utf-8')
            process.stdin.write('stop\n'); process.stdin.flush(); process.wait(timeout=25)
            print('Captured 6144 block identifiers in', args.output)
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill(); process.wait()
        properties.write_bytes(original)
        shutil.rmtree(pack, ignore_errors=True)
        shutil.rmtree(world, ignore_errors=True)
        lock.unlink(missing_ok=True)


if __name__ == '__main__':
    main()
