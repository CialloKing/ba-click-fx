"""Run standalone C++ event replays. No reference pixels or vertices are passed to the engine."""
import argparse,hashlib,json,subprocess
from pathlib import Path
import numpy as np

def compare(exe,root,out,modes):
    report={'engine':'ba-click-fx WebGL2',
            'format':'RGBA8 top-down, independent screen payload, pre-host composition',
            'reference':{},'runs':{}}
    cases=sorted(root.glob('*/source.json'))
    if not cases: raise ValueError('reference cases missing')
    for source in cases:
        directory=source.parent
        meta=json.loads(source.read_text())
        c=meta['case']
        assert meta['info']['host']=='screen'
        meta['sequence_sha256']=hashlib.sha256((directory/'sequence.txt').read_bytes()).hexdigest()
        report['reference'][c['name']]=meta
        size=int(c['width']*c['dpr']+.5)*int(c['height']*c['dpr']+.5)*4
        for mode in modes:
            dest=out/mode/c['name']
            proc=subprocess.run([str(exe.resolve()),mode,str(directory/'sequence.txt'),str(dest)],check=True,capture_output=True)
            backend=proc.stdout.decode(errors='replace').strip()
            run=report['runs'].setdefault(mode,dict(device=backend,frames=0,bytes=0,exactRGBA=0,exactGeometry=0,
                                                  differentChannels=0,maxError=0,cases={}))
            rows=[]
            for t in c['times']:
                a,b=[(p/f'{t}.rgba').read_bytes() for p in (directory,dest)]
                g,h=[(p/f'{t}.geom').read_bytes() for p in (directory,dest)]
                if len(a)!=size or len(b)!=size:raise ValueError('wrong viewport')
                run['frames']+=1; run['bytes']+=size
                run['exactGeometry']+=int(g==h); run['exactRGBA']+=int(a==b)
                row={'ms':t,'rgba':hashlib.sha256(a).hexdigest(),'geom':hashlib.sha256(g).hexdigest()}
                if a!=b:
                    diff=np.abs(np.frombuffer(a,np.uint8).astype(np.int16)-np.frombuffer(b,np.uint8))
                    row.update(nativeRGBA=hashlib.sha256(b).hexdigest(),changed=int(np.count_nonzero(diff)),maxError=int(diff.max()))
                    run['differentChannels']+=row['changed']
                    run['maxError']=max(row['maxError'],run['maxError'])
                if g!=h:row.update(nativeGeometry=hashlib.sha256(h).hexdigest())
                rows.append(row)
            run['cases'][c['name']]=rows
    passed=True
    for mode,run in report['runs'].items():
        run['exact']=run['frames']==run['exactGeometry']==run['exactRGBA']
        print(mode,{k:v for k,v in run.items() if k!='cases'})
        passed &= run['exact']
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return passed

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('exe',type=Path); p.add_argument('reference',type=Path); p.add_argument('out',type=Path)
    p.add_argument('--backends',nargs='+',choices=['d3d','gl','warp','cpu','egl','gles'],default=['d3d','gl'])
    args=p.parse_args()
    raise SystemExit(0 if compare(args.exe,args.reference,args.out,args.backends) else 1)
