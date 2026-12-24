from continu import *
import subprocess,ctypes,tempfile
def verifier():
    with tempfile.TemporaryDirectory() as temp:
        path=temp+'/choix.so'
        subprocess.run(['gcc','-Wall','-Werror','-std=c99','-shared','-fPIC','-O2','choix.c','-o',path,'-lm'],check=True)
        f=ctypes.CDLL(path).choisir
        f.argtypes=[np.ctypeslib.ndpointer(np.float32,flags='C_CONTIGUOUS')]*6+[ctypes.c_float]
        f.restype=ctypes.c_int
        rows=[]
        for s in range(11,31):
            w=get('fr',s);W,T=w[:2];Q=projection(T,'fr')
            rng=np.random.default_rng(998311+s)
            y=monde(rng.uniform(-1,1,(1024,2)))
            c=candidates(w,y,rng.normal(0,.15,(1024,32,2)))
            y0=monde(c[:,0])
            pred=go(w,1,c.reshape(-1,2)).reshape(1024,32,64)[:,:,33:]
            dm=c-c[:,:1];dt=dm.transpose(0,2,1)
            J=np.linalg.solve(dt@dm+.001*np.eye(2),dt@((pred-pred[:,:1])@Q.T))
            noise=rng.normal(size=y.shape)
            for sigma in [0,.01,.03,.06]:
                obs=y0+sigma*noise
                j=(sq(dm@J+(obs-y)[:,None])+.5*sq(dm)+4*sigma*np.sqrt(sq(dm@J))).argmin(1)
                A,B,D,F,G,H=[np.ascontiguousarray(v,np.float32) for v in (W,C,Q,c,y,obs)]
                k=np.array([f(A,B,D,F[i],G[i],H[i],sigma) for i in range(len(y))])
                assert (k>=0).all() and (k<32).all()
                err=sq(monde(c[np.arange(len(y)),k])-y)
                rows.append(dict(seed=s,sigma=sigma,n=len(y),accord=int((k==j).sum()),sse=err.sum()))
        write('verification_c',rows)
        for sig in [0,.01,.03,.06]:
            sub=[r for r in rows if r['sigma']==sig]
            print(sig,sum(r['accord'] for r in sub),np.sqrt(sum(r['sse'] for r in sub)/20480))
if __name__=='__main__':verifier()
