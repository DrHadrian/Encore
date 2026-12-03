# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import model, numpy as np, subprocess, itertools, random
random.seed(1)
cases=[]
for si,sh in enumerate(model.SHAPES):
    for slope in [6,12,18,24,30,36,48,72,96]:
        for _ in range(3):
            cases.append((si,slope,random.choice([40,300,2000,8000,15000,18000]),random.choice([-18,-6,3,12,30]),random.choice([0.3,0.7071,1,4]),random.choice([44100,48000,96000])))
inp="\n".join(" ".join(map(str,c)) for c in cases)+"\n"
out=subprocess.run(["./dump"],input=inp,capture_output=True,text=True).stdout.split("\n")
fr=np.array([30.,100.,1000.,5000.,12000.,18000.,20000.])
worst=0
for c,line in zip(cases,out):
    v=np.array(list(map(float,line.split()))).reshape(-1,2); hc=v[:,0]*np.exp(1j*v[:,1])
    _,Hd,_=model.design(model.SHAPES[c[0]],c[2],c[3],c[4],c[1],c[5])
    e=np.max(np.abs(Hd(fr)-hc)/np.maximum(np.abs(hc),1e-6)); worst=max(worst,e)
    if e>1e-6: print(c,e)
print("worst rel err",worst,len(cases))
