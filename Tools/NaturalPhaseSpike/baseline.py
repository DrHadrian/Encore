# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, model, grid, json, warnings
warnings.filterwarnings("ignore")
out={}
for fs in [44100,48000,96000]:
    fr=grid.evalgrid(fs)
    for shape in model.SHAPES:
        for slope in (grid.SLOPES if grid.uses_slope(shape) else [12]):
            wm=np.zeros(len(grid.FREQS)); wp=np.zeros(len(grid.FREQS))
            em=np.zeros(len(fr)); ep=np.zeros(len(fr))     # worst at each listening frequency, over all settings
            for i,f in enumerate(grid.FREQS):
                for _,g,q in grid.cases(shape,slope,freqs=[f]):
                    _,Hd,Ha=model.design(shape,f,g,q,slope,fs)
                    m,p=grid.errors(Hd,Ha,fr)
                    wm[i]=max(wm[i],m.max()); wp[i]=max(wp[i],p.max()); em=np.maximum(em,m); ep=np.maximum(ep,p)
            ok=(wm<=0.1)&(wp<=5.0)
            meets=0.0 if not ok[0] else (grid.FREQS[-1] if ok.all() else grid.FREQS[np.argmin(ok)-1])
            okf=(em<=0.1)&(ep<=5.0)
            below=0.0 if not okf[0] else (fr[-1] if okf.all() else fr[np.argmin(okf)-1])
            out[f"{fs}/{shape}/{slope}"]=dict(mag=wm.tolist(),ph=wp.tolist(),meetsUpTo=float(meets),em=em.tolist(),ep=ep.tolist(),below=float(below))
            print(fs,shape,slope,f"worst {wm.max():.2f} dB {wp.max():.1f} deg | every band up to {meets:.0f} Hz meets | every setting meets below {below:.0f} Hz",flush=True)
json.dump(dict(freqs=grid.FREQS.tolist(),data=out),open("baseline.json","w"))
