import random, math, json

def det_consec(x, th=5.0):
    w=[]; prev=x[0]
    for i in range(1,len(x)):
        if abs(x[i]-prev)>=th: w.append(i)
        prev=x[i]
    return w

def det_lastwake(x, th=5.0):
    w=[]; ref=x[0]
    for i in range(1,len(x)):
        if abs(x[i]-ref)>=th:
            w.append(i); ref=x[i]
    return w

def det_ewma(x, th=5.0, alpha=0.05, rebase=1.0, debounce=1):
    b=x[0]; w=[]; over=0
    for i in range(1,len(x)):
        d=x[i]-b
        if abs(d)>=th:
            over+=1
            if over>=debounce:
                w.append(i); b += rebase*(x[i]-b); over=0
        else:
            over=0
            b += alpha*(x[i]-b)
    return w

def det_ewma_med(x, th=5.0, alpha=0.05, rebase=0.5):
    # EWMA + gate: rebase softly on wake, threshold relative to tracked noise scale (sigma estimate)
    b=x[0]; var=1.0; w=[]
    for i in range(1,len(x)):
        d=x[i]-b
        # wake if |d| >= max(5, 3.5*sigma) to suppress noisy wakeups
        if abs(d) >= max(th, 3.5*math.sqrt(var)):
            w.append(i); b += rebase*d
        b += alpha*(x[i]-b)
        var += 0.01*((x[i]-b)**2 - var)
    return w

def rate(fn, sig=2.0, n=5000, seeds=20, **kw):
    tot=0
    for s in range(seeds):
        r=random.Random(1000+s)
        x=[r.gauss(0,sig) for _ in range(n)]
        tot+=len(fn(x,**kw))
    return tot/(seeds*n)*1000  # wakeups per 1000 samples

ramp=[min(10,t) for t in range(21)]
drift=[min(10, t*0.2) for t in range(60)]
step=[0]*10+[10]*10
spike=[0]*20+[8]+[0]*20
spike_neg=[0]*20+[-8]+[0]*20

dets={
 'A_consec(5)': (det_consec, {}),
 'B_lastwake(5)': (det_lastwake, {}),
 'C_ewma(a=.05,reb=1,th=5)': (det_ewma, dict(alpha=.05,rebase=1.0,th=5)),
 'D_ewma(a=.05,reb=.5,th=5)': (det_ewma, dict(alpha=.05,rebase=.5,th=5)),
 'E_ewma(a=.02,reb=.5,th=5,deb=2)': (det_ewma, dict(alpha=.02,rebase=.5,th=5,debounce=2)),
 'F_ewma_adaptive(th=5,alpha=.05)': (det_ewma_med, dict(alpha=.05,rebase=.5,th=5)),
}
out={}
for name,(fn,kw) in dets.items():
    row={}
    for tname,tr in [('ramp',ramp),('drift',drift),('step',step),('spike',spike),('spike_neg',spike_neg)]:
        w=fn(tr,**kw)
        row[tname]={'wakes':len(w),'first':w[0] if w else None,'idx':w[:6]}
    row['noise_sig1_per1000']=round(rate(fn,sig=1.0,**kw),1)
    row['noise_sig2_per1000']=round(rate(fn,sig=2.0,**kw),1)
    row['noise_sig3_per1000']=round(rate(fn,sig=3.0,**kw),1)
    out[name]=row
print(json.dumps(out,indent=1))
