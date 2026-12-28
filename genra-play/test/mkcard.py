# A folder that looks like a Polyend Play card (long names, 24 bit, mono and stereo), with MUSIC and LOOPS: mkcard.py <dir>
import sys, os, wave, numpy as np
D=sys.argv[1]; rng=np.random.default_rng(1); SR=44100
def w(path,x,bits=16,sr=SR):
    p=os.path.join(D,path); os.makedirs(os.path.dirname(p),exist_ok=True)
    x=np.clip(np.atleast_2d(x),-1,1); ch=x.shape[0]; y=x.T.reshape(-1)
    f=wave.open(p,'wb'); f.setnchannels(ch); f.setsampwidth(bits//8); f.setframerate(sr)
    if bits==16: f.writeframes((y*32767).astype('<i2').tobytes())
    else: f.writeframes((y*8388607).astype('<i4').reshape(-1,1).view('u1').reshape(-1,4)[:,:3].tobytes())
    f.close()
def hit(kind,n=12000):
    t=np.arange(n)/SR
    if kind=='kick': return .9*np.sin(2*np.pi*(50*t+30*(1-np.exp(-t*30))/3))*np.exp(-t*12)
    if kind=='snare': return (.5*rng.standard_normal(n)*.5+.3*np.sin(2*np.pi*190*t))*np.exp(-t*20)
    return .3*np.diff(rng.standard_normal(n+1))*.4*np.exp(-t*(90 if kind=='hat' else 25))
def beat(bpm,bars,tone=None):
    s=60/bpm/4*SR; n=int(s*16*bars); x=np.zeros(n+20000)
    for b in range(bars):
        for st,k in [(0,'kick'),(4,'snare'),(7,'kick'),(10,'kick'),(12,'snare')]+[(i,'hat') for i in range(0,16,2)]:
            a=int((b*16+st)*s); h=hit(k); x[a:a+len(h)]+=h
        if tone:
            for q,f in enumerate(tone):
                a=int((b*16+q*16/len(tone))*s); m=int(16/len(tone)*s); t=np.arange(m)/SR; x[a:a+m]+=.12*(np.sin(2*np.pi*f*t)+.4*np.sin(4*np.pi*f*t))*np.exp(-t*2)
    return x[:n]*.8
for g in ['Boom Bap Dreams','Techno Warehouse Kit']:
    for k,nm in [('kick','Kick'),('snare','Snare'),('hat','Closed Hat'),('ohat','Open Hat'),('snare','Clap'),('hat','Perc Shaker')]:
        for i in range(3): w(f'Sample Packs/{g}/{nm} {g[:4]} {i+1:02d}.wav',hit(k),24 if i==1 else 16)
for i in range(5): w(f'Samples/Kicks/BD_{i}.wav',np.stack([hit('kick')]*2)); w(f'Samples/Snares/analog thing number {i}.wav',hit('snare'),16,48000)
w('Samples/Toms/Tom Low.wav',hit('kick')); w('Artist Samples/Somebody/Rim shot.wav',hit('hat'))
w('Samples/Breaks/Funky Break 96 bpm.wav',beat(96,2)); w('Samples/Breaks/break_two.wav',np.stack([beat(170,4)]*2),24)
A=[220,261.6,329.6,220]
w('Loops/soul loop 84.wav',np.stack([beat(84,2,A)]*2)); w('Loops/noise short.wav',beat(120,1,A))
w('Music/Funk/A long song (1974 remaster).wav',np.stack([np.concatenate([np.zeros(30000),beat(97.3,24,A)])]*2))
w('Music/Soul/Another.wav',beat(76,20,[196,233.1,293.7,196]))
open(os.path.join(D,'Loops/broken.wav'),'wb').write(b'RIFFxxxxWAVEjunk'+bytes(3000))
for d in ['Projects/My Song','Firmware','Workspace','Patches']: os.makedirs(os.path.join(D,d),exist_ok=True)
w('Projects/My Song/kick copy.wav',hit('kick'))
