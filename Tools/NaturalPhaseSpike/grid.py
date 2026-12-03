# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, model
SLOPES=[6,12,18,24,30,36,48,72,96]
GAINS18=[-18,-12,-6,-3,3,6,12,18]
GAINS30=[-30,-24,24,30]
QS=[0.3,0.7071,1.0,2.0,4.0,10.0]
FREQS=np.geomspace(20,18000,36)
FLOOR_DB=-40.0
def evalgrid(fs,top=20000.0,n=900):
    return np.geomspace(20, min(top, fs/2*0.9999), n)
def uses_q(shape,slope):
    if shape in('bell','notch','bandPass','allPass'): return True
    if shape in('lowShelf','highShelf','tiltShelf') and slope==12: return True
    return False
def uses_gain(shape): return shape in('bell','lowShelf','highShelf','tiltShelf')
def uses_slope(shape): return shape!='bell'
def cases(shape,slope,gains=GAINS18,freqs=FREQS,qs=QS):
    gs=gains if uses_gain(shape) else [0.0]
    qq=qs if uses_q(shape,slope) else [0.7071]
    for f in freqs:
        for g in gs:
            for q in qq:
                yield f,g,q
def errors(Hd,Ha,fr):
    hd=Hd(fr); ha=Ha(fr)
    mask=20*np.log10(np.abs(ha)+1e-300)>FLOOR_DB
    r=hd/ha
    m=np.where(mask,np.abs(20*np.log10(np.abs(r))),0)
    p=np.where(mask,np.abs(np.angle(r,deg=True)),0)
    return m,p
