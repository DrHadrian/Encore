# Encore — live guitar rig host
# Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
# Stage R1a, the Natural phase spike: research script (not part of the app).
import numpy as np
from scipy.signal import freqz
from scipy.signal.windows import kaiser
def total(bands, which):
    def H(fr):
        h=np.ones(len(fr),dtype=complex)
        for b in bands: h=h*b[which](fr)
        return h
    return H
def design_fir(Hd,Ha,fs,D,M=1024,fmax=20000.0,floor_db=-80.0,beta=6.0,L=None,ext='hold'):
    """Correction FIR: Ha/Hd delayed by D, by frequency sampling on M bins and a Kaiser window
    of 2D+1 taps centred on D (or L taps)."""
    k=np.arange(M//2+1); fr=k*fs/M; fr[0]=1e-3
    if hasattr(Hd,'R'):
        R=Hd.R(fr)
    else:
        hd=Hd(fr); ha=Ha(fr)
        eps=10**(floor_db/10)
        R=(ha*np.conj(hd)+eps)/(np.abs(hd)**2+eps)
    top=min(fmax,0.5*fs)
    if top<0.5*fs:
        i0=np.searchsorted(fr,top)
        if ext=='hold':
            # fade magnitude (in dB) and phase of R to 0 between fmax and Nyquist
            t=(fr[i0:]-fr[i0])/(0.5*fs-fr[i0]); w=0.5*(1+np.cos(np.pi*t))
            r0=R[i0-1]
            R[i0:]=np.exp(w*np.log(r0))  # |r0|^w e^{j w arg}
    T=R*np.exp(-2j*np.pi*fr*D/fs); T[0]=R[0].real if abs(R[0].imag)<1 else abs(R[0]); T[-1]=T[-1].real
    c=np.fft.irfft(T,M)
    n=2*D+1 if L is None else L
    taps=c[:n]*kaiser(n,beta) if L is None else c[:n]*np.r_[kaiser(2*D+1,beta)[:D+1],kaiser(2*(n-D)-1,beta)[n-D:]] 
    return taps
def eval_err(taps,Hd,Ha,fs,D,top=20000.0,floor_db=-40.0,n=1500):
    fr=np.geomspace(20,min(top,fs/2*0.9999),n)
    _,c=freqz(taps,worN=2*np.pi*fr/fs)
    hd=Hd(fr)*c*np.exp(2j*np.pi*fr*D/fs); ha=Ha(fr)
    mask=20*np.log10(np.abs(ha)+1e-300)>floor_db
    r=hd/ha
    m=np.where(mask,np.abs(20*np.log10(np.abs(r))),0); p=np.where(mask,np.abs(np.angle(r,deg=True)),0)
    return m.max(),p.max(),fr,m,p

SMOOTH=False
import os as _os
CAP=float(_os.environ.get("CAP","8"))
def design_wls(Hd,Ha,fs,D,M=1024,ftop=20000.0,floor_db=-46.0,wmin=1e-3,L=None,K=None,after=None):
    """Correction FIR by weighted least squares: weight 1 where the analog curve is above floor_db
    (up to ftop), wmin elsewhere. Normal equations are Toeplitz (Levinson)."""
    from scipy.linalg import solve_toeplitz
    if K is None: K=D
    if after is None: after=K
    n=K+after+1; s0=D-K
    k=np.arange(M); fr=np.minimum(k,M-k)*fs/M; fr[0]=1e-3
    half=np.arange(M//2+1)*fs/M; half[0]=1e-3
    R=Hd.R(half) if hasattr(Hd,'R') else Ha(half)/Hd(half)
    R=np.where(np.isfinite(R),R,1.0)
    ha=np.abs(Ha(half))*np.abs(1.0)  # weight from the analog curve
    care=(20*np.log10(ha+1e-300)>floor_db)&(half<=ftop)
    F=10**(floor_db/10)
    W=np.clip(ha**2/F,wmin,1.0)*(half<=ftop)+wmin*(half>ftop) if SMOOTH else np.where(care,1.0,wmin)
    # where it doesn't matter, aim at R with its size capped at 0 dB: keeps the FIR's gain sane there
    Rt=np.where(care,R,R*np.minimum(1.0,CAP/np.maximum(np.abs(R),1e-30)))
    T=Rt*np.exp(-2j*np.pi*half*D/fs)
    Wf=np.r_[W,W[-2:0:-1]]
    Tf=np.r_[T,np.conj(T[-2:0:-1])]
    col=np.real(np.fft.ifft(Wf))[:n]*M
    rhs=np.real(np.fft.ifft(Wf*Tf))[s0:s0+n]*M
    c=solve_toeplitz(col,rhs)
    return np.r_[np.zeros(s0),c]

def design_win2(Hd,Ha,fs,D,M=512,ftop=20000.0,floor_db=-46.0,beta=6.0):
    """Frequency sampling + Kaiser window; where the curve doesn't matter (below floor_db, or above
    ftop) the target is R with its size capped at 0 dB."""
    half=np.arange(M//2+1)*fs/M; half[0]=1e-3
    R=Hd.R(half); ha=np.abs(Ha(half))
    care=(20*np.log10(ha+1e-300)>floor_db)&(half<=ftop)
    Rt=np.where(care,R,R/np.maximum(1.0,np.abs(R)))
    T=Rt*np.exp(-2j*np.pi*half*D/fs); T[0]=T[0].real; T[-1]=T[-1].real
    c=np.fft.irfft(T,M); n=2*D+1
    return c[:n]*kaiser(n,beta)
