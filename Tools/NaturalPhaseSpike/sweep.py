# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, model, grid, corr, warnings, sys, json, os, mzt
DES=mzt.design if os.environ.get("BASE")=="mzt" else model.design
from multiprocessing import Pool
warnings.filterwarnings("ignore")
Ds=[float(x) for x in sys.argv[1].split(",")]; rates=[int(x) for x in sys.argv[2].split(",")]
gains=grid.GAINS18 if (len(sys.argv)<4 or sys.argv[3]=='18') else grid.GAINS30
if os.environ.get("FLOOR"): grid.FLOOR_DB=float(os.environ["FLOOR"])
M=int(sys.argv[4]) if len(sys.argv)>4 else 1024
def job(args):
    fs,shape,slope=args
    res={D:[0,0,None,0,0] for D in Ds}
    for f in grid.FREQS:
        for _,g,q in grid.cases(shape,slope,gains=gains,freqs=[f]):
            _,Hd,Ha=DES(shape,f,g,q,slope,fs)
            for Dms in Ds:
                D=int(round(Dms*fs/1000)); Mx=M*max(1,fs//48000)
                fmax=0.5*(20000+fs/2) if fs<60000 else 0.9*fs/2
                t=corr.design_wls(Hd,Ha,fs,D,after=(int(float(os.environ['AFTER'])*D) if os.environ.get('AFTER') else None),K=(min(D-64,144) if os.environ.get('KMODE')=='block' else None),M=Mx,floor_db=float(os.environ.get('DFLOOR','-52')),wmin=float(os.environ.get('WMIN','1e-5'))) if os.environ.get('WLS') else corr.design_fir(Hd,Ha,fs,D,M=Mx,fmax=fmax)
                m,p,*_=corr.eval_err(t,Hd,Ha,fs,D,n=700,floor_db=grid.FLOOR_DB)
                r=res[Dms]
                if m>r[0] or p>r[1]: r[2]=(round(f),g,q)
                r[0]=max(r[0],m); r[1]=max(r[1],p)
    return fs,shape,slope,res
if __name__=='__main__':
    jobs=[(fs,sh,sl) for fs in rates for sh in model.SHAPES for sl in (grid.SLOPES if grid.uses_slope(sh) else [12])]
    out=[]
    with Pool(8) as p:
        for fs,sh,sl,res in p.imap(job,jobs):
            line=f"{fs} {sh} {sl} "+" ".join(f"D{D}:{r[0]:.2f}/{r[1]:.1f}{'' if r[0]<=0.1 and r[1]<=5 else '*'+str(r[2])}" for D,r in res.items())
            print(line,flush=True); out.append((fs,sh,sl,{D:r[:2] for D,r in res.items()}))
    json.dump(out,open(f"sweep{os.environ.get('BASE','A')}_{sys.argv[1]}_{sys.argv[2]}_{gains[0]}_{M}.json","w"))
