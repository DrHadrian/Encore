# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, mzt, model, corr, grid, warnings, random, sys
warnings.filterwarnings("ignore")
random.seed(7)
def combo(n,fs,hi=18000):
    bands=[]
    for _ in range(n):
        sh=random.choice(model.SHAPES)
        slope=random.choice(grid.SLOPES); f=float(np.exp(random.uniform(np.log(20),np.log(hi))))
        g=random.uniform(-18,18) if grid.uses_gain(sh) else 0.0
        q=float(np.exp(random.uniform(np.log(0.3),np.log(10))))
        bands.append((sh,f,g,q,slope))
    return bands
def total(bands,fs):
    ds=[mzt.design(*b,fs) for b in bands]
    def Hd(fr):
        h=np.ones(len(fr),dtype=complex)
        for _,H,_ in ds: h=h*H(fr)
        return h
    def Ha(fr):
        h=np.ones(len(fr),dtype=complex)
        for _,_,H in ds: h=h*H(fr)
        return h
    def R(fr):
        h=np.ones(len(fr),dtype=complex)
        for _,H,_ in ds: h=h*H.R(fr)
        return h
    Hd.R=R
    return Hd,Ha
for fs in [44100,48000]:
    worst=[0,0]; fails=0; N=300
    for i in range(N):
        bands=combo(8,fs)
        Hd,Ha=total(bands,fs)
        D=int(round(0.003*fs)); fmax=0.5*(20000+fs/2)
        t=corr.design_fir(Hd,Ha,fs,D,M=512,fmax=fmax)
        m,p,*_=corr.eval_err(t,Hd,Ha,fs,D,n=1200)
        worst=[max(worst[0],m),max(worst[1],p)]
        if m>0.1 or p>5: fails+=1; print(fs,round(m,3),round(p,2),[(b[0],round(b[1]),round(b[2],1),round(b[3],2),b[4]) for b in bands if b[1]>12000])
    print(fs,"8 random bands x",N,": worst",worst,"fails",fails)
