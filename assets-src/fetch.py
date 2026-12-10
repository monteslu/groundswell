# Poly Haven (CC0) textures and models by id, into tex/ and mdl/: fetch.py tex 2k id... | mdl 1k id...
import json,sys,os,urllib.request
kind,res=sys.argv[1:3]
def get(u):
    r=urllib.request.Request(u,headers={'User-Agent':'asset-fetch/1.0'})
    return urllib.request.urlopen(r,timeout=120).read()
for id in sys.argv[3:]:
    f=json.loads(get('https://api.polyhaven.com/files/'+id))
    if kind=='tex':
        os.makedirs('tex',exist_ok=True)
        for k,n in (('Diffuse','d'),('nor_gl','n'),('arm','arm'),('Rough','r'),('AO','ao'),('Displacement','h')):
            if k not in f or (k in('Rough','AO') and 'arm' in f): continue
            p=f'tex/{id}_{n}.jpg'
            if not os.path.exists(p): open(p,'wb').write(get(f[k][res]['jpg']['url']))
        print(id,[n for n in os.listdir('tex') if n.startswith(id+'_')])
    else:
        g=f['gltf'][res]['gltf']; d=f'mdl/{id}'
        os.makedirs(d+'/textures',exist_ok=True)
        open(f'{d}/{id}.gltf','wb').write(get(g['url']))
        for rel,x in g['include'].items():
            p=f'{d}/{rel}'; os.makedirs(os.path.dirname(p),exist_ok=True)
            if not os.path.exists(p): open(p,'wb').write(get(x['url']))
        print(id,sum(os.path.getsize(os.path.join(a,b)) for a,_,c in os.walk(d) for b in c)>>20,'MB')
