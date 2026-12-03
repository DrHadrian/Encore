# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import json, numpy as np, matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import model, mzt, corr, grid, warnings
warnings.filterwarnings("ignore")
OUT=__import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)),"../../docs/research/natural-phase/")
C=["#257de0","#f47230","#00b894","#f2a600","#ee7fac","#008a17"]
INK="#1f1f1f"; MUTED="#6b6b6b"; GRID="#e6e6e6"; BAR="#c0392b"
plt.rcParams.update({"font.family":"DejaVu Sans","font.size":10,"axes.edgecolor":MUTED,"axes.labelcolor":INK,"xtick.color":MUTED,"ytick.color":MUTED,
 "axes.spines.top":False,"axes.spines.right":False,"axes.grid":True,"grid.color":GRID,"grid.linewidth":0.8,"lines.linewidth":2,"legend.frameon":False})
FAM={"Bell":["bell"],"Shelves\nand tilt":["lowShelf","highShelf","tiltShelf"],"Cuts":["lowCut","highCut"],"Notch and\nband pass":["notch","bandPass"],"All pass":["allPass"]}
def barline(ax,v,label):
    ax.axhline(v,color=BAR,lw=1.2,ls="--"); ax.text(1.0,v,f" {label}",color=BAR,va="center",ha="left",fontsize=9,transform=ax.get_yaxis_transform())

# 1. Baseline: Zero latency against the prototype, by the band's frequency (48 kHz)
b=json.load(open("baseline.json")); F=np.array(b["freqs"]); d=b["data"]
fig,axs=plt.subplots(1,2,figsize=(11,4.2))
for i,(name,shapes) in enumerate(FAM.items()):
    m=np.zeros(len(F)); p=np.zeros(len(F))
    for k,v in d.items():
        fs,sh,sl=k.split("/")
        if fs=="48000" and sh in shapes: m=np.maximum(m,v["mag"]); p=np.maximum(p,v["ph"])
    axs[0].plot(F,np.maximum(m,1e-3),color=C[i],label=name); axs[1].plot(F,np.maximum(p,1e-2),color=C[i],label=name)
for ax,unit,bar in [(axs[0],"dB",0.1),(axs[1],"degrees",5)]:
    ax.set_xscale("log"); ax.set_yscale("log"); ax.set_xlabel("Band frequency (Hz)"); ax.set_ylabel(f"Worst error, {unit}"); barline(ax,bar,f"bar {bar}")
axs[0].set_title("Magnitude",color=INK,loc="left"); axs[1].set_title("Phase",color=INK,loc="left")
axs[1].legend(loc="upper left",fontsize=9)
fig.suptitle("Zero latency against the analog prototype, 48 kHz (worst of every slope, gain to ±18 dB, Q, 20 Hz–20 kHz)",color=INK,x=0.01,ha="left",fontsize=11)
fig.tight_layout(); fig.savefig(OUT+"baseline-48k.png",dpi=130); plt.close(fig)

# 2. Approaches by shape family, 48 kHz
A=json.load(open("sweepA_3_48000_-18_1024.json"))
Bj=json.load(open("approachB.json"))
Cj=json.load(open("sweepmzt_0.5,1,2,3_44100,48000,96000_-18_1024.json"))
def fam_worst(get):
    return {n:max(get(s) for s in sh for _ in [0]) for n,sh in FAM.items()}
def base(sh):
    vals=[(max(v["mag"]),max(v["ph"])) for k,v in d.items() if k.startswith("48000/"+sh+"/")]; return (max(x[0] for x in vals),max(x[1] for x in vals))
def aW(sh): vals=[r[3]["3.0"] for r in A if r[1]==sh]; return (max(x[0] for x in vals),max(x[1] for x in vals))
def bW(sh): vals=[v for k,v in Bj.items() if k.startswith("48000/4/"+sh+"/")]; return (max(x[0] for x in vals),max(x[1] for x in vals))
def cW(sh,D): vals=[r[3][D] for r in Cj if r[0]==48000 and r[1]==sh]; return (max(x[0] for x in vals),max(x[1] for x in vals))
series=[("Zero latency (today)",base),("A: today's bands + FIR, 3 ms",aW),("B: bands at 4×, ideal resampling",bW),("C: matched-Z + FIR, 1 ms",lambda s:cW(s,"1.0")),("C: matched-Z + FIR, 3 ms",lambda s:cW(s,"3.0"))]
fams=list(FAM.keys()); x=np.arange(len(fams)); w=0.16
fig,axs=plt.subplots(1,2,figsize=(12,4.6))
for j,(label,fn) in enumerate(series):
    mags=[max(fn(s)[0] for s in FAM[f]) for f in fams]; phs=[max(fn(s)[1] for s in FAM[f]) for f in fams]
    for ax,vals in [(axs[0],mags),(axs[1],phs)]:
        ax.bar(x+(j-2)*w,np.maximum(vals,1e-3),w*0.88,color=C[j],label=label,edgecolor="white",linewidth=1)
for ax,unit,bar in [(axs[0],"dB",0.1),(axs[1],"degrees",5)]:
    ax.set_yscale("log"); ax.set_xticks(x); ax.set_xticklabels(fams,fontsize=9); ax.set_ylabel(f"Worst error, {unit}"); barline(ax,bar,f"bar {bar}"); ax.grid(axis="x",visible=False)
axs[0].set_title("Magnitude",color=INK,loc="left"); axs[1].set_title("Phase",color=INK,loc="left")
h,l=axs[0].get_legend_handles_labels(); fig.legend(h,l,loc="lower center",ncol=5,fontsize=9)
fig.suptitle("Each approach against the analog prototype, 48 kHz (every slope, gain to ±18 dB, band up to 18 kHz, 20 Hz–20 kHz)",color=INK,x=0.01,ha="left",fontsize=11)
fig.tight_layout(rect=(0,0.07,1,1)); fig.savefig(OUT+"approaches-48k.png",dpi=130); plt.close(fig)

# 3. C: worst error against the latency
fig,axs=plt.subplots(1,2,figsize=(11,4.2))
Ds=["0.5","1.0","2.0","3.0"]
for i,fs in enumerate([44100,48000,96000]):
    rows=[r for r in Cj if r[0]==fs]
    mg=[max(r[3][D][0] for r in rows) for D in Ds]; ph=[max(r[3][D][1] for r in rows) for D in Ds]
    mgx=[max(r[3][D][0] for r in rows if not (r[1]=="bandPass" and r[2]==96)) for D in Ds]
    axs[0].plot([float(D) for D in Ds],mg,color=C[i],marker="o",ms=7,label=f"{fs/1000:g} kHz")
    axs[0].plot([float(D) for D in Ds],mgx,color=C[i],ls=":",lw=1.6)
    axs[1].plot([float(D) for D in Ds],ph,color=C[i],marker="o",ms=7,label=f"{fs/1000:g} kHz")
for ax,unit,bar in [(axs[0],"dB",0.1),(axs[1],"degrees",5)]:
    ax.set_yscale("log"); ax.set_xlabel("Fixed latency (ms)"); ax.set_ylabel(f"Worst error, {unit}"); barline(ax,bar,f"bar {bar}"); ax.set_xticks([0.5,1,2,3])
axs[0].set_title("Magnitude (dotted: without 96 dB/oct band passes)",color=INK,loc="left",fontsize=10); axs[1].set_title("Phase",color=INK,loc="left")
axs[1].legend(loc="lower left",fontsize=9)
fig.suptitle("Approach C: worst error over every shape and slope against the latency",color=INK,x=0.01,ha="left",fontsize=11)
fig.tight_layout(); fig.savefig(OUT+"c-latency.png",dpi=130); plt.close(fig)

# 4. Example: a high shelf +12 dB at 8 kHz (24 dB/oct) and a bell +9 dB at 12 kHz, Q 1, 48 kHz
fs=48000; bands=[("highShelf",8000,12,0.7071,24),("bell",12000,9,1.0,12)]
fr=np.geomspace(20,24000,1500)
ha=np.ones(len(fr),complex); hz=np.ones(len(fr),complex); hd=np.ones(len(fr),complex); Rs=[]
for bnd in bands:
    _,H,Ha=model.design(*bnd,fs); _,Hm,_=mzt.design(*bnd,fs); ha*=Ha(fr); hz*=H(fr); hd*=Hm(fr); Rs.append(Hm)
class T: pass
def Hd_(f):
    h=np.ones(len(f),complex)
    for b in bands: h=h*mzt.design(*b,fs)[1](f)
    return h
def Ha_(f):
    h=np.ones(len(f),complex)
    for b in bands: h=h*mzt.design(*b,fs)[2](f)
    return h
def R_(f):
    h=np.ones(len(f),complex)
    for b in bands: h=h*mzt.design(*b,fs)[1].R(f)
    return h
Hd_.R=R_
D=48; t=corr.design_wls(Hd_,Ha_,fs,D,M=512)
from scipy.signal import freqz
_,c=freqz(t,worN=2*np.pi*fr/fs); hn=hd*c*np.exp(2j*np.pi*fr*D/fs)
fig,axs=plt.subplots(1,2,figsize=(11,4.2))
for h,lab,col,ls in [(ha,"Analog prototype",INK,"-"),(hz,"Zero latency",C[1],"-"),(hn,"Natural (C, 1 ms; latency taken off)",C[0],"--")]:
    axs[0].plot(fr,20*np.log10(abs(h)),color=col,ls=ls,label=lab); axs[1].plot(fr,np.angle(h,deg=True),color=col,ls=ls,label=lab)
for ax,u in [(axs[0],"dB"),(axs[1],"degrees")]:
    ax.set_xscale("log"); ax.set_xlabel("Frequency (Hz)"); ax.set_ylabel(u); ax.set_xlim(1000,24000); ax.axvline(20000,color=MUTED,lw=0.8,ls=":")
axs[0].set_title("Magnitude",color=INK,loc="left"); axs[1].set_title("Phase",color=INK,loc="left"); axs[1].legend(loc="lower left",fontsize=9)
fig.suptitle("High shelf +12 dB at 8 kHz (24 dB/oct) and bell +9 dB at 12 kHz, 48 kHz",color=INK,x=0.01,ha="left",fontsize=11)
fig.tight_layout(); fig.savefig(OUT+"example-shelf-bell.png",dpi=130); plt.close(fig)
print("max err natural:",np.max(abs(20*np.log10(abs(hn[fr<=20000]/ha[fr<=20000])))),np.max(abs(np.angle(hn[fr<=20000]/ha[fr<=20000],deg=True))))
print("zero latency at 20k:",20*np.log10(abs(hz[fr<=20000][-1]/ha[fr<=20000][-1])),np.angle(hz[fr<=20000][-1]/ha[fr<=20000][-1],deg=True))
