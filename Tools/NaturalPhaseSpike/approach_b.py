# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, model, grid, warnings, json
warnings.filterwarnings("ignore")
out={}
for fs in [44100,48000]:
  fr=grid.evalgrid(fs)
  for k in [2,4]:
    for shape in model.SHAPES:
      for slope in (grid.SLOPES if grid.uses_slope(shape) else [12]):
        wm=wp=0
        for f in grid.FREQS:
          for _,g,q in grid.cases(shape,slope,freqs=[f]):
            _,Hd,Ha=model.design(shape,f,g,q,slope,fs*k); m,p=grid.errors(Hd,Ha,fr); wm=max(wm,m.max()); wp=max(wp,p.max())
        out[f"{fs}/{k}/{shape}/{slope}"]=[wm,wp]
json.dump(out,open("approachB.json","w"))
