# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np, matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt, model, warnings
warnings.filterwarnings("ignore")
exec(open("plots.py").read().split("# 1. Baseline")[0].split("import model")[0])
OUT=__import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)),"../../docs/research/natural-phase/")
C=["#257de0","#f47230","#00b894"]; INK="#1f1f1f"; MUTED="#6b6b6b"
bands=[("Bell +9 dB, 8 kHz, Q 1",("bell",8000,9,1,12)),("High shelf +6 dB, 8 kHz, 12 dB/oct",("highShelf",8000,6,0.7071,12)),("High cut 10 kHz, 24 dB/oct",("highCut",10000,0,0.7071,24))]
fig,axs=plt.subplots(3,2,figsize=(11,9.5))
for r,(title,b) in enumerate(bands):
    for i,fs in enumerate([44100,48000,96000]):
        fr=np.geomspace(20,fs/2*0.999,1500); _,Hd,Ha=model.design(*b,fs); ha=Ha(fr); q=Hd(fr)/ha
        ok=20*np.log10(abs(ha))>-40
        axs[r,0].plot(fr[ok],20*np.log10(abs(q[ok])),color=C[i],label=f"{fs/1000:g} kHz")
        axs[r,1].plot(fr[ok],np.angle(q[ok],deg=True),color=C[i],label=f"{fs/1000:g} kHz")
    for c,u in [(0,"dB"),(1,"degrees")]:
        ax=axs[r,c]; ax.set_xscale("log"); ax.axvline(20000,color=MUTED,lw=0.8,ls=":"); ax.set_ylabel(f"Error, {u}")
        ax.set_title(title+(" — magnitude" if c==0 else " — phase"),color=INK,loc="left",fontsize=10)
        ax.axhspan(-0.1 if c==0 else -5,0.1 if c==0 else 5,color="#c0392b",alpha=0.08,lw=0)
axs[2,0].set_xlabel("Frequency (Hz)"); axs[2,1].set_xlabel("Frequency (Hz)"); axs[0,1].legend(loc="lower left",fontsize=9)
fig.suptitle("Zero latency minus the analog prototype, 20 Hz to Nyquist (shaded: the bar; dotted: 20 kHz)",color=INK,x=0.01,ha="left",fontsize=11)
fig.tight_layout(); fig.savefig(OUT+"baseline-to-nyquist.png",dpi=120)
