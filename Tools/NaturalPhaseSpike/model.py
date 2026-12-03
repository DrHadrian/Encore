# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
"""Python model of Encore's Studio EQ band designs (FilterDesign.cpp, FilterBand.cpp)
and of their analog prototypes, for the Natural phase spike (R1a)."""
import numpy as np
pi = np.pi
def gdb(db): return 10.0**(db/20.0)

class Bq:
    def __init__(s,b0=1.,b1=0.,b2=0.,a1=0.,a2=0.): s.b0,s.b1,s.b2,s.a1,s.a2=b0,b1,b2,a1,a2
    def H(s,w):
        z1=np.exp(-1j*w); z2=z1*z1
        return (s.b0+s.b1*z1+s.b2*z2)/(1+s.a1*z1+s.a2*z2)

def clampF(f,fs): return min(max(f,1.0),0.49*fs)
def clampQ(q): return min(max(q,0.01),100.0)

def iipoles(w,zeta):
    w=min(w,0.9*pi); d=np.exp(-zeta*w)
    a1 = -2*d*np.cos(np.sqrt(1-zeta*zeta)*w) if zeta<=1 else -2*d*np.cosh(np.sqrt(zeta*zeta-1)*w)
    return a1, d*d

def matchNum(a1,a2,P0,Pn,wm,Pm):
    A0=(1+a1+a2)**2; A1=(1-a1+a2)**2; A2=-4*a2
    s=np.sin(wm*.5); phi1=s*s; phi0=1-phi1; phi2=4*phi0*phi1
    B0=P0*A0; B1=Pn*A1; B2=(Pm*(A0*phi0+A1*phi1+A2*phi2)-B0*phi0-B1*phi1)/phi2
    sm=np.sqrt(B0); alt=np.sqrt(B1); w=.5*(sm+alt)
    b0=.5*(w+np.sqrt(max(0.,w*w+B2))); b1=.5*(sm-alt); b2=w-b0
    return Bq(b0,b1,b2,a1,a2)

def recip(h): return Bq(1/h.b0,h.a1/h.b0,h.a2/h.b0,h.b1/h.b0,h.b2/h.b0)

def bellPower(r,q,g):
    A=np.sqrt(g); re=1-r*r
    return (re*re+(r*A/q)**2)/(re*re+(r/(A*q))**2)
def lsPower(r,q,g):
    A=np.sqrt(g); r2=r*r; c=np.sqrt(A)/q*r
    return A*A*((A-r2)**2+c*c)/((1-A*r2)**2+c*c)

def mLSBoost(fs,f,q,g):
    w0=2*pi*f/fs; A=np.sqrt(g); a1,a2=iipoles(w0/np.sqrt(A),.5/q)
    return matchNum(a1,a2,lsPower(1e-9,q,g),lsPower(.5*fs/f,q,g),w0,lsPower(1.,q,g))

def mBell(fs,f,q,db):
    f=clampF(f,fs); q=clampQ(q); g=gdb(abs(db)); w0=2*pi*f/fs
    a1,a2=iipoles(w0,.5/(q*np.sqrt(g)))
    b=matchNum(a1,a2,1.,bellPower(.5*fs/f,q,g),w0,g*g)
    return b if db>=0 else recip(b)
def mLS(fs,f,q,db):
    f=clampF(f,fs); b=mLSBoost(fs,f,clampQ(q),gdb(abs(db)))
    return b if db>=0 else recip(b)
def mHS(fs,f,q,db):
    f=clampF(f,fs); g=gdb(abs(db)); lb=mLSBoost(fs,f,clampQ(q),g)
    if db>=0:
        r=recip(lb); r.b0*=g; r.b1*=g; r.b2*=g; return r
    r=Bq(lb.b0/g,lb.b1/g,lb.b2/g,lb.a1,lb.a2); return r
def mLS1(fs,f,db):
    f=clampF(f,fs); g=gdb(abs(db))
    if g<=1+1e-12: return Bq()
    wc=2*pi*f/fs; wp=wc/np.sqrt(g); p0=g*g; pc=g; pn=(pi*pi+g*g*wp*wp)/(pi*pi+wp*wp)
    s=np.sin(wc*.5); phi1=s*s; phi0=1-phi1
    ratio=np.sqrt(max(1e-30,phi1*(pc-pn)/(phi0*(p0-pc))))
    a1=min(max((ratio-1)/(ratio+1),-.999999),.999999)
    sm=np.sqrt(p0)*(1+a1); alt=np.sqrt(pn)*(1-a1)
    b=Bq(.5*(sm+alt),.5*(sm-alt),0,a1,0)
    return b if db>=0 else recip(b)
def mHS1(fs,f,db):
    g=gdb(db); r=recip(mLS1(fs,f,db)); r.b0*=g; r.b1*=g; r.b2*=g; return r

def bil(fs,f,q,n0,n1,n2):
    g=np.tan(pi*clampF(f,fs)/fs); k=1/q; d=1+k*g+g*g
    return Bq((n0+n1*g+n2*g*g)/d,2*(n2*g*g-n0)/d,(n0-n1*g+n2*g*g)/d,2*(g*g-1)/d,(1-k*g+g*g)/d)
def LP(fs,f,q): return bil(fs,f,clampQ(q),0,0,1)
def HP(fs,f,q): return bil(fs,f,clampQ(q),1,0,0)
def BP(fs,f,q): q=clampQ(q); return bil(fs,f,q,0,1/q,0)
def NO(fs,f,q): return bil(fs,f,clampQ(q),1,0,1)
def AP(fs,f,q): q=clampQ(q); return bil(fs,f,q,1,-1/q,1)
def LP1(fs,f):
    g=np.tan(pi*clampF(f,fs)/fs); b=g/(1+g); return Bq(b,b,0,(g-1)/(1+g),0)
def HP1(fs,f):
    g=np.tan(pi*clampF(f,fs)/fs); b=1/(1+g); return Bq(b,-b,0,(g-1)/(1+g),0)
def AP1(fs,f):
    g=np.tan(pi*clampF(f,fs)/fs); c=(g-1)/(g+1); return Bq(c,1,0,c,0)
def bwQ(n,i): return 1/(2*np.cos((n-1-2*i)*pi/(2*n)))

SHAPES=['bell','lowShelf','highShelf','lowCut','highCut','notch','bandPass','allPass','tiltShelf']

# Analog sections as functions of s (complex, normalised to the band frequency where noted)
def a_bell(s,q,db):
    g=gdb(abs(db)); A=np.sqrt(g); h=(s*s+s*A/q+1)/(s*s+s/(A*q)+1); return h if db>=0 else 1/h
def a_lsb(s,q,g):
    A=np.sqrt(g); return A*(s*s+np.sqrt(A)/q*s+A)/(A*s*s+np.sqrt(A)/q*s+1)
def a_ls(s,q,db):
    h=a_lsb(s,q,gdb(abs(db))); return h if db>=0 else 1/h
def a_hs(s,q,db):
    g=gdb(abs(db)); lb=a_lsb(s,q,g); return g/lb if db>=0 else lb/g
def a_ls1(s,db):
    g=gdb(abs(db)); h=(s+np.sqrt(g))/(s+1/np.sqrt(g)); return h if db>=0 else 1/h
def a_hs1(s,db): return gdb(db)/a_ls1(s,db)

def design(shape,f,db,q,slope,fs):
    """Returns (list of digital Bq, analog function of physical frequency array)."""
    order=min(max((slope+3)//6,1),16)
    secs=[]; ana=[]  # ana: functions of s normalised
    if shape=='bell':
        if abs(db)>=1e-6: secs.append(mBell(fs,f,q,db)); ana.append(lambda s:a_bell(s,clampQ(q),db))
    elif shape in('lowShelf','highShelf','tiltShelf'):
        if abs(db)>=1e-6:
            low=shape=='lowShelf'
            if order==2:
                secs.append((mLS if low else mHS)(fs,f,q,db)); ana.append((lambda s,qq=clampQ(q): a_ls(s,qq,db)) if low else (lambda s,qq=clampQ(q): a_hs(s,qq,db)))
            else:
                for p in range(order//2):
                    qq=bwQ(order,p); sd=db*2/order
                    secs.append((mLS if low else mHS)(fs,f,qq,sd)); ana.append((lambda s,qq=qq,sd=sd:a_ls(s,qq,sd)) if low else (lambda s,qq=qq,sd=sd:a_hs(s,qq,sd)))
                if order%2:
                    sd=db/order
                    secs.append((mLS1 if low else mHS1)(fs,f,sd)); ana.append((lambda s,sd=sd:a_ls1(s,sd)) if low else (lambda s,sd=sd:a_hs1(s,sd)))
            if shape=='tiltShelf':
                half=10**(-db/40); secs[0].b0*=half; secs[0].b1*=half; secs[0].b2*=half
                ana.append(lambda s,h=half: h+0*s)
    elif shape in('lowCut','highCut'):
        lc=shape=='lowCut'
        for p in range(order//2):
            qq=bwQ(order,p); secs.append((HP if lc else LP)(fs,f,qq))
            ana.append((lambda s,qq=qq: s*s/(s*s+s/qq+1)) if lc else (lambda s,qq=qq: 1/(s*s+s/qq+1)))
        if order%2:
            secs.append((HP1 if lc else LP1)(fs,f)); ana.append((lambda s: s/(s+1)) if lc else (lambda s: 1/(s+1)))
    elif shape=='notch':
        n=max(1,(order+1)//2)
        for i in range(n): secs.append(NO(fs,f,q)); ana.append(lambda s,qq=clampQ(q):(s*s+1)/(s*s+s/qq+1))
    elif shape=='bandPass':
        n=max(1,(order+1)//2); sq=q*np.sqrt(2**(1/n)-1)
        for i in range(n):
            qq=clampQ(q if n==1 else sq); secs.append(BP(fs,f,qq)); ana.append(lambda s,qq=qq:(s/qq)/(s*s+s/qq+1))
    elif shape=='allPass':
        for p in range(order//2): secs.append(AP(fs,f,q)); ana.append(lambda s,qq=clampQ(q):(s*s-s/qq+1)/(s*s+s/qq+1))
        if order%2: secs.append(AP1(fs,f)); ana.append(lambda s:(1-s)/(1+s))
    fc=clampF(f,fs)
    def Hd(freq):
        w=2*pi*np.asarray(freq)/fs; h=np.ones_like(w,dtype=complex)
        for b in secs: h=h*b.H(w)
        return h
    def Ha(freq):
        s=1j*np.asarray(freq)/fc; h=np.ones_like(s,dtype=complex)
        for a in ana: h=h*a(s)
        return h
    return secs,Hd,Ha
