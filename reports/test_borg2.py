import random, math, json

def det_dual(x, th=5.0, alpha=0.01, rebase=1.0, k=4.0, thmin=5.0):
    b=x[0]; var=1.0; w=[]
    for i in range(1,len(x)):
        d=x[i]-b
        sig=math.sqrt(max(var,1e-6))
        if abs(d) >= max(thmin, k*sig):
            w.append(i); b += rebase*d
        else:
            b += alpha*d
        # robust variance: clamp contribution
        dd=min(d*d, (k*sig)**2)
        var += 0.01*(dd-var)
    return w

def det_ewma_med(x, th=5.0, alpha=0.05, rebase=0.5, k=3.5):
    b=x[0]; var=1.0; w=[]
    for i in range(1,len(x)):
        d=x[i]-b
        if abs(d) >= max(th, k*math.sqrt(var)):
            w.append(i); b += rebase*d
        b += alpha*(x[i]-b)
        var += 0.01*((x[i]-b)**2 - var)
    return w

ramp=[min(10,t) for t in range(21)]
drift=[min(10, t*0.2) for t in range(60)]
slowdrift=[min(10, t*0.1) for t in range(101)]
step=[0]*10+[10]*10
spike=[0]*20+[8]+[0]*20
spike_neg=[0]*20+[-8]+[0]*20
def rate(fn,sig,n=5000,seeds=20,**kw):
    tot=0
    for s in range(seeds):
        r=random.Random(1000+s); x=[r.gauss(0,sig) for _ in range(n)]; tot+=len(fn(x,**kw))
    return round(tot/(seeds*n)*1000,1)

dets={
 'G_dual(a=.01,reb=1,k=4)': (det_dual, dict(alpha=.01,rebase=1.0,k=4.0,thmin=5.0)),
 'H_dual(a=.01,reb=.5,k=4)': (det_dual, dict(alpha=.01,rebase=.5,k=4.0,thmin=5.0)),
 'I_dual(a=.02,reb=1,k=4)': (det_dual, dict(alpha=.02,rebase=1.0,k=4.0,thmin=5.0)),
 'J_ewma(a=.05,reb=.5,k=3.5)': (det_ewma_med, dict(alpha=.05,rebase=.5,k=3.5)),
}
out={}
for name,(fn,kw) in dets.items():
    row={}
    for tname,tr in [('ramp',ramp),('drift',drift),('slowdrift',slowdrift),('step',step),('spike',spike),('spike_neg',spike_neg)]:
        w=fn(tr,**kw); row[tname]={'wakes':len(w),'first':w[0] if w else None,'idx':w[:6]}
    for sig in (1.0,2.0,3.0):
        row[f'noise_sig{sig}_per1000']=rate(fn,sig,**kw)
    out[name]=row
print(json.dumps(out,indent=1))
