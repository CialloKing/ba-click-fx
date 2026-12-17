# Snapshot unmodified upstream WebGL2 on a deterministic manual input clock.
import argparse, functools, http.server, json, struct, threading
from playwright.sync_api import sync_playwright
from pathlib import Path
import numpy as np

def scenario(name, size, events, end, **kw):
    times=set(range(0,end+1,16))|{end}|{e[0] for e in events}
    return dict(name=name, width=size[0],height=size[1],dpr=1,seed=42609,theme=0x4ca7ff,
                scale=1,opacity=1,clickTimeScale=1,trailTimeScale=1,trailAlways=False,
                events=events,times=sorted(times))|kw

cases=[
 scenario('click',(640,360),[[0,'d',320,180,1],[1,'u',0,0,1]],720),
 scenario('drag',(513,431),[[0,'d',75,145,1],[16,'m',150,177,1],[24,'m',170,270,1],
    [48,'m',300,180,1],[72,'m',300,52,1],[100,'m',390,220,1],[115,'u',0,0,1]],848),
 scenario('repeat',(480,320),[[0,'d',8,8,1],[1,'d',220,200,2],[12,'u',0,0,1],
    [45,'d',190,170,2],[70,'m',290,170,2],[90,'c',0,0,2],[100,'d',206,184,3],
    [110,'u',0,0,3],[114,'d',206,184,4],[120,'u',0,0,4]],848,dpr=1.5),
 scenario('theme',(431,323),[[0,'d',212,166,1],[40,'m',340,168,1],[80,'u',0,0,1]],
           640,dpr=1.25,theme=0xff9911,scale=1.3,opacity=.75,clickTimeScale=1.5,trailTimeScale=1.4),
 scenario('hover',(320,220),[[0,'m',20,190,1],[14,'m',70,180,1],[30,'d',150,40,1],[60,'m',200,90,1],
    [384,'m',340,320,1],[400,'u',0,0,1]],1152,dpr=2,trailAlways=True),
 scenario('hd',(1920,1080),[[0,'d',960,540,1],[1,'u',0,0,1]],704),
 scenario('boundary',(375,507),[[0,'d',120,165,1],[1,'m',122,165,1],[9,'m',245,180,1],
    [50,'m',140,270,1],[51,'u',0,0,1]],701,seed=392702,dpr=1.75,
    times=[0,1,9,50,51,79,80,81,149,150,151,166,167,168,199,200,201,299,300,301,309,310,349,350,351,599,600,601,699,700,701]),
 scenario('stress',(550,206),[[0,'d',4,12,1]]+
    [[7*i,'m',535 if i%2 else 5,10+(i*17)%180,1] for i in range(1,20)]+
    [[140,'u',0,0,1],[142,'d',87,104,2],[167,'m',480,125,2],[198,'u',0,0,2]],960,seed=915609)
]
class Handler(http.server.SimpleHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        if self.path == '/':
            self.send_response(200); self.send_header('Content-Type','text/html'); self.end_headers()
            self.wfile.write(b'<!doctype html><link rel="icon" href="data:,"><body style="margin:0"><div style="width:100vw;height:100vh"></div>'); return
        super().do_GET()

def capture(browser,port,case,out):
    out.mkdir(exist_ok=True,parents=True)
    p=browser.new_page(viewport=dict(width=case['width'],height=case['height']),device_scale_factor=case['dpr'])
    p.on('console',lambda m: print(m.text) if m.type=='error' else None)
    p.goto(f'http://127.0.0.1:{port}/')
    info=p.evaluate("""async opts=>{
      const {BAClickFX}=await import('/fx.js');
      let now=1000, seed=opts.seed;
      window.requestAnimationFrame=()=>1;
      performance.now=()=>now;
      const fx=new BAClickFX({target:document.querySelector('div'),inputSource:'manual',outputCompositing:'browser-overlay',
        hostCompositing:'screen',hostCompositingSurface:'dom-backdrop',effectBackend:'webgl2',maxDpr:opts.dpr,
        themeColor:'#'+opts.theme.toString(16).padStart(6,'0'),scale:opts.scale,opacity:opts.opacity,
        clickTimeScale:opts.clickTimeScale,trailTimeScale:opts.trailTimeScale,trailAlways:opts.trailAlways});
      Math.random=()=>((seed=(Math.imul(1664525,seed)+1013904223)>>>0)/4294967296);
      fx._prepareEffectBackend(); const r=fx.webglEffectRenderer, gl=r?.gl;
      if(!gl||!r.available)throw Error('Missing WebGL2 float FBO');
      const dbg=gl.getExtension('WEBGL_debug_renderer_info');
      let geom;
      const render=r.renderScene.bind(r);
      r.renderScene=settings=>{
        const ok=render(settings);
        if(!ok)throw Error('renderScene failed');
        geom=[r.sceneDiskVertexData.slice(0,r.sceneDiskVertexCount*8),r.ringVertexData.slice(0,r.ringVertexCount*9),
          r.triangleVertexData.slice(0,r.triangleVertexCount*9),r.trailVertexData.slice(0,r.trailVertexCount*9),
          r.vertexData.slice(0,r.vertexCount*6),r.ringIndexData.slice(0,r.ringIndexCount)];
        return ok;
      };
      window.snap=t=>{
        now=1000+t;
        for(let [at,k,x,y,pointerId] of opts.events)if(at===t){
          if(k==='d')fx.pointerDown({x,y,pointerId});else if(k==='m')fx.pointerMove({x,y,pointerId});
          else if(k==='u')fx.pointerUp(pointerId);else fx.pointerCancel(pointerId);
        }
        geom=null;
        fx._renderFrame(now);
        if(!r.available||(!geom&&fx._hasVisibleEffects())) throw Error('unexpected render fallback');
        const w=gl.drawingBufferWidth,h=gl.drawingBufferHeight;
        const pixels=new Uint8Array(w*h*4);
        gl.bindFramebuffer(gl.FRAMEBUFFER,null); gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
        if(gl.getError()!==0)throw Error('WebGL readback failed');
        const encode=a=>{
          const b=new Uint8Array(a.buffer);let s='';
          for(let i=0;i<b.length;i+=32768)s+=String.fromCharCode(...b.subarray(i,i+32768));
          return btoa(s);
        };
        return [w,h,encode(pixels),...(geom||[]).map(encode)];
      };
      return {gpu:dbg&&gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL),host:fx.getEffectiveHostCompositing(),
          scale:fx._getScale(),dpr:fx.dpr,theme:fx.config.themeColor,ua:navigator.userAgent};
    }""",case)
    print(case['name'], info,flush=True)
    (out/'source.json').write_text(json.dumps(dict(case=case,info=info),indent=2))
    import base64
    with (out/'sequence.txt').open('w') as f:
        print(*(case[k] for k in 'width height dpr seed theme scale opacity clickTimeScale trailTimeScale'.split()),int(case['trailAlways']),file=f)
        for t in case['times']:
            for e in case['events']:
                if e[0]==t:print(*e,file=f)
            print(t,'f',0,0,0,file=f)
    for t in case['times']:
        w,h,rgba,*geom=p.evaluate('t=>snap(t)',t)
        assert (w,h)==tuple(int(case[k]*case['dpr']+.5) for k in ('width','height'))
        pix=np.frombuffer(base64.b64decode(rgba),np.uint8).reshape(h,w,4)[::-1]
        pix.tofile(out/f'{t}.rgba')
        with (out/f'{t}.geom').open('wb') as f:
            for a in geom or ['']*6:
                b=base64.b64decode(a)
                f.write(struct.pack('<I',len(b)//4)); f.write(b)
        if t==16 and not np.any(pix):raise RuntimeError('empty reference')
    p.close()

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('vendor',type=Path); parser.add_argument('out',type=Path)
    parser.add_argument('--cases',nargs='+'); parser.add_argument('--software',action='store_true')
    parser.add_argument('--channel', choices=['msedge','chrome','chromium'], default='msedge')
    args=parser.parse_args()
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),functools.partial(Handler,directory=str(args.vendor))) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        browser=pw.chromium.launch(channel=args.channel,timeout=18000,headless=True,args=['--enable-webgl','--ignore-gpu-blocklist']+
                    (['--use-angle=swiftshader','--enable-unsafe-swiftshader'] if args.software else []))
        for case in cases:
            if not args.cases or case['name'] in args.cases:capture(browser,server.server_port,case,args.out/case['name'])
        browser.close();server.shutdown()
