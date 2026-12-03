# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
"""Approach C: matched-Z (pole-zero exact) sections for Natural phase."""
import numpy as np, model
pi=np.pi; gdb=model.gdb
def sections(shape,f,db,q,slope):
    """Analog sections as (num, den) polynomials in s normalised to the band frequency (highest power first)."""
    order=min(max((slope+3)//6,1),16); q=model.clampQ(q); S=[]
    def bell(qq,d):
        g=gdb(abs(d)); A=np.sqrt(g); n=[1,A/qq,1]; dd=[1,1/(A*qq),1]
        return (n,dd) if d>=0 else (dd,n)
    def lsb(qq,g):
        A=np.sqrt(g); return [A,A*np.sqrt(A)/qq,A*A],[A,np.sqrt(A)/qq,1]
    def ls(qq,d):
        n,dd=lsb(qq,gdb(abs(d))); return (n,dd) if d>=0 else (dd,n)
    def hs(qq,d):
        g=gdb(abs(d)); n,dd=lsb(qq,g)
        return ([g*x for x in dd],n) if d>=0 else (n,[g*x for x in dd])
    def ls1(d):
        g=gdb(abs(d)); n=[1,np.sqrt(g)]; dd=[1,1/np.sqrt(g)]; return (n,dd) if d>=0 else (dd,n)
    def hs1(d):
        n,dd=ls1(d); g=gdb(d); return ([g*x for x in dd],n)
    if shape=='bell':
        if abs(db)>=1e-6: S.append(bell(q,db))
    elif shape in('lowShelf','highShelf','tiltShelf'):
        if abs(db)>=1e-6:
            low=shape=='lowShelf'
            if order==2: S.append(ls(q,db) if low else hs(q,db))
            else:
                for p in range(order//2):
                    qq=model.bwQ(order,p); S.append(ls(qq,db*2/order) if low else hs(qq,db*2/order))
                if order%2: S.append(ls1(db/order) if low else hs1(db/order))
            if shape=='tiltShelf':
                h=10**(-db/40); n,d=S[0]; S[0]=([h*x for x in n],d)
    elif shape in('lowCut','highCut'):
        lc=shape=='lowCut'
        for p in range(order//2):
            qq=model.bwQ(order,p); S.append(([1,0,0] if lc else [1],[1,1/qq,1]))
        if order%2: S.append(([1,0] if lc else [1],[1,1]))
    elif shape=='notch':
        for i in range(max(1,(order+1)//2)): S.append(([1,0,1],[1,1/q,1]))
    elif shape=='bandPass':
        n=max(1,(order+1)//2); sq=model.clampQ(q if n==1 else q*np.sqrt(2**(1/n)-1))
        for i in range(n): S.append(([1/sq,0],[1,1/sq,1]))
    elif shape=='allPass':
        for p in range(order//2): S.append(([1,-1/q,1],[1,1/q,1]))
        if order%2: S.append(([-1,1],[1,1]))
    return S
def analogH(S,fc):
    def H(fr):
        s=1j*np.asarray(fr)/fc; h=np.ones_like(s,dtype=complex)
        for n,d in S: h=h*np.polyval(n,s)/np.polyval(d,s)
        return h
    return H
def mzt_section(n,d,wc,clamp=0.9*pi):
    """Roots mapped by z = exp(s T) (s scaled by wc in radians/sample); the image of a root above
    Nyquist is kept at clamp (its damping kept). Gain set so |H| matches the analog at a reference.
    Returns (b, a, info) where info lets the analog/digital ratio be computed root by root."""
    def mapped(r):
        r=r*wc
        return complex(r.real,np.clip(r.imag,-clamp,clamp))
    nn=np.trim_zeros(np.asarray(n,float),'f')
    pr=np.roots(d); zr=np.roots(nn) if len(nn)>1 else np.array([])
    pm=[mapped(r) for r in pr]; zm=[mapped(r) for r in zr]
    a=np.real(np.poly(np.exp(pm))); b=np.real(np.poly(np.exp(zm))) if len(zm) else np.array([1.0])
    best=None
    for wr in [1e-4, min(wc,0.5*pi), 0.95*pi]:
        ha=np.polyval(n,1j*wr/wc)/np.polyval(d,1j*wr/wc)
        if best is None or abs(ha)>abs(best[1]): best=(wr,ha)
    wr,ha=best; z=np.exp(-1j*wr)
    hd=np.sum(b*z**np.arange(len(b)))/np.sum(a*z**np.arange(len(a)))
    k=abs(ha)/abs(hd)
    if np.real(ha/(k*hd))<0: k=-k
    b=b*k
    info=dict(pa=pr*wc,pm=np.array(pm),za=zr*wc,zm=np.array(zm),wr=wr,ratio_ref=ha/(k*hd))
    return b,a,info
def g(w,ra,rm):
    """(j w - ra) / (1 - exp(rm - j w)), w in radians/sample; smooth, its limit where they meet."""
    x=1j*w-ra; den=1-np.exp(rm-1j*w)
    small=np.abs(x)<1e-6
    return np.where(small,1.0+0j,x/np.where(small,1,den)) if np.isscalar(ra) else None
def ratio_section(info,w):
    r=np.ones_like(w,dtype=complex)
    for ra,rm in zip(info['za'],info['zm']): r=r*g(w,ra,rm)
    for ra,rm in zip(info['pa'],info['pm']): r=r/g(w,ra,rm)
    return r
def design(shape,f,db,q,slope,fs):
    fc=model.clampF(f,fs); wc=2*pi*fc/fs; S=sections(shape,fc,db,q,slope)
    dig3=[mzt_section(n,d,wc) for n,d in S]
    dig=[(b,a) for b,a,_ in dig3]
    def Hd(fr):
        z=np.exp(-2j*pi*np.asarray(fr)/fs); h=np.ones_like(z,dtype=complex)
        for b,a in dig:
            h=h*np.polyval(b[::-1],z)/np.polyval(a[::-1],z)
        return h
    def R(fr):
        """Analog / digital, root by root: smooth and well conditioned everywhere (zeros that meet cancel)."""
        w=2*pi*np.asarray(fr,float)/fs; r=np.ones_like(w,dtype=complex)
        for b,a,info in dig3:
            c=info['ratio_ref']/ratio_section(info,np.array([info['wr']]))[0]
            r=r*c*ratio_section(info,w)
        return r
    Hd.R=R
    return dig,Hd,analogH(S,fc)
