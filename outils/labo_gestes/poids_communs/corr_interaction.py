import numpy as np, csv
base='../'
vals=[]; ch=[]; fr=[]; lat=[]
for s in range(11,31):
    f=np.load(base+'runs/fr_%02d.npz'%s)
    W,T,init,changes,absol=f['W'],f['T'],f['init'],f['changes'],f['absolute']
    vals.append((W[56,11],W[12,56])); ch.append((W[56,11]-init[56,11],W[12,56]-init[12,56]))
    fr.append((changes[5,56,11],changes[5,12,56])); lat.append((changes[1,56,11],changes[1,12,56]))
vals=np.array(vals); ch=np.array(ch); fr=np.array(fr); lat=np.array(lat)
r=lambda a,b: float(np.corrcoef(a,b)[0,1])
print('W final corr', r(vals[:,0],vals[:,1]))
print('delta total corr', r(ch[:,0],ch[:,1]))
print('delta francais corr', r(fr[:,0],fr[:,1]))
print('delta latent corr', r(lat[:,0],lat[:,1]))
print('moy W[56,11] %.4f W[12,56] %.4f'%(vals[:,0].mean(),vals[:,1].mean()))
# tous les coefficients touches par le francais ?
f=np.load(base+'runs/fr_11.npz'); a=f['absolute']; print('positions touchees par francais (abs>1e-8) : %d / 4096'%int((a[5]>1e-8).sum()))
# partage: nombre de positions avec toutes taches > 1e-8
print('positions touchees par les 6 taches : %d / 4096'%int((a>1e-8).all(0).sum()))

