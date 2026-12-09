import numpy as np
def load_pcm(path):
    d=open(path,'rb').read()
    pos=12; fmt=None
    while pos+8<=len(d):
        cid=d[pos:pos+4]; sz=int.from_bytes(d[pos+4:pos+8],'little')
        if cid==b'fmt ': fmt=d[pos+8:pos+8+sz]
        if cid==b'data':
            ch=int.from_bytes(fmt[2:4],'little'); sr=int.from_bytes(fmt[4:8],'little')
            a=np.frombuffer(d[pos+8:pos+8+sz-(sz%2)],dtype='<i2').astype(np.float64)
            if ch==2: a=a[:len(a)//2*2].reshape(-1,2).mean(1)
            return a,sr
        pos+=8+sz+(sz&1)
    raise ValueError(path)
def yin(x,sr,fmin=25.0,fmax=2200.0,thr=0.15):
    n=len(x); tmax=min(int(sr/fmin),n//2-1); tmin=max(2,int(sr/fmax))
    if tmax<=tmin+2: return None,1.0
    w=n-tmax
    xx=x[:w]
    # difference function via FFT
    nfft=1<<int(np.ceil(np.log2(n+tmax)))
    fx=np.fft.rfft(x,nfft); fw=np.fft.rfft(xx,nfft)
    cross=np.fft.irfft(fx*np.conj(fw),nfft)[:tmax+1]
    cs=np.concatenate([[0],np.cumsum(x**2)])
    e0=cs[w]
    d=np.zeros(tmax+1)
    for tau in range(1,tmax+1):
        d[tau]=e0+(cs[tau+w]-cs[tau])-2*cross[tau]
    dn=np.ones(tmax+1); csum=np.cumsum(d[1:])
    dn[1:]=d[1:]*np.arange(1,tmax+1)/np.maximum(csum,1e-9)
    tau=None
    t=tmin
    while t<tmax:
        if dn[t]<thr:
            while t+1<tmax and dn[t+1]<dn[t]: t+=1
            tau=t;break
        t+=1
    if tau is None:
        tau=int(np.argmin(dn[tmin:tmax]))+tmin
        if dn[tau]>0.5: return None,float(dn[tau])
    y0,y1,y2=dn[tau-1],dn[tau],dn[min(tau+1,tmax)]
    den=(y0-2*y1+y2); off=0.5*(y0-y2)/den if abs(den)>1e-12 else 0
    f=sr/(tau+off)
    return 69+12*np.log2(f/440.0),float(dn[tau])
def detect_midi(a,sr,loop=None):
    """median YIN over several windows in the sustained part; returns (midi,conf,n)"""
    n=len(a); win=min(8192,n)
    if win<1024: return None,1.0
    res=[]
    starts=[]
    lo=int(n*0.15); hi=max(lo+1,n-win-int(n*0.1))
    for fr in (0.0,0.33,0.66,1.0):
        starts.append(int(lo+(hi-lo)*fr))
    for s in starts:
        x=a[s:s+win]
        if len(x)<win or np.abs(x).max()<30: continue
        m,c=yin(x-x.mean(),sr)
        if m is not None and c<0.3: res.append((m,c))
    if not res: return None,1.0
    ms=np.array([r[0] for r in res])
    med=np.median(ms)
    inl=[r for r in res if abs(r[0]-med)<0.5]
    if not inl: return None,1.0
    return float(np.median([r[0] for r in inl])),float(np.mean([r[1] for r in inl]))
