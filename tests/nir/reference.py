# Независимо собирает систему МКЭ на Python и решает её прямым методом. Сравнивает полученные
# температуры с результатами ядра C++.

"""Независимо собираем матрицы элементов P1 по аналитическим формулам и решаем систему разреженным LU-разложением SciPy без вызова PCG из C++."""
from pathlib import Path
from math import pi,factorial,sqrt
import csv,json,subprocess,time
import numpy as np
try:
    from scipy.sparse import coo_matrix,diags
    from scipy.sparse.linalg import factorized
    backend="SciPy sparse LU"
except ImportError:
    # Для небольшой эталонной сетки достаточно NumPy.
    backend="NumPy dense inverse (reduced grids)"
    def coo_matrix(data,shape):
        values,(rows,cols)=data
        matrix=np.zeros(shape)
        np.add.at(matrix,(rows,cols),values)
        return matrix
    def diags(values):return np.diag(values)
    def factorized(matrix):
        inverse=np.linalg.inv(matrix)
        return lambda rhs: inverse@rhs

def csr(matrix):return matrix.tocsr() if hasattr(matrix,"tocsr") else matrix
def csc(matrix):return matrix.tocsc() if hasattr(matrix,"tocsc") else matrix
root=Path(__file__).resolve().parents[2]
# Считаем температуру насыщения независимо от реализации на C++.
def saturation(p):
    n=[0,1167.0521452767,-724213.16703206,-17.073846940092,12020.82470247,-3232555.0322333,14.91510861353,-4823.2657361591,405113.40542057,-.23855557567849,650.17534844798]
    b=p**.25; E=b*b+n[3]*b+n[6]; F=n[1]*b*b+n[4]*b+n[7]; G=n[2]*b*b+n[5]*b+n[8]; d=2*G/(-F-sqrt(F*F-4*E*G))
    return (n[10]+d-sqrt((n[10]+d)**2-4*(n[9]+n[10]*d)))/2-273.15
def steam(t):
    knots=[0,900,1800,2700,4500,6300,9000]; p=np.interp(t,knots,[.2,1,2,2,4,6,7.3])
    return saturation(p) if t<=1800 else np.interp(t,knots,[saturation(.2),saturation(1),saturation(2),250,350,430,497])
def solve(nr,nz,profile,dt=10,project=True,scenario='B',consistent=False):
    ri,ro,H=.1125,.1598,.1892;rho,cp,k=7700,514,45
    extra=int(np.ceil(nr*.02365/(ro-ri))) if profile=='flange' else 0
    a=max(1,int(np.floor(.35*nz+.5)));b=min(nz-1,max(a+1,int(np.floor(.65*nz+.5))))
    if extra:
        zs=np.r_[np.linspace(0,.35*H,a+1),np.linspace(.35*H,.65*H,b-a+1)[1:],np.linspace(.65*H,H,nz-b+1)[1:]]
    else:zs=np.linspace(0,H,nz+1)
    pts=[]; ids={}; radial=np.r_[np.linspace(ri,ro,nr+1),np.linspace(ro,ro+.02365,extra+1)[1:]]
    for j,z in enumerate(zs):
        for i,r in enumerate(radial[:nr+1+(extra if a<=j<=b else 0)]):ids[j,i]=len(pts);pts.append((r,z))
    pts=np.array(pts);N=len(pts);tri=[]
    for j in range(nz):
        for i in range(nr+(extra if a<=j<b else 0)):
            v,w,x,y=ids[j,i],ids[j,i+1],ids[j+1,i],ids[j+1,i+1];tri.extend([(v,w,y),(v,y,x)])
    ii=[];jj=[];mv=[];kv=[]
    for triangle in tri:
        x=pts[list(triangle)]; A=abs(np.linalg.det(np.c_[np.ones(3),x]))/2;g=np.linalg.inv(np.c_[np.ones(3),x])[1:,:]
        K=2*pi*k*A*x[:,0].mean()*(g.T@g);M=np.zeros((3,3))
        for a in range(3):
            for b in range(3):
                for c in range(3):
                    powers=np.bincount([a,b,c],minlength=3)
                    M[a,b]+=2*pi*rho*cp*x[c,0]*2*A*np.prod([factorial(int(q)) for q in powers])/factorial(5)
                ii.append(triangle[a]);jj.append(triangle[b]);mv.append(M[a,b]);kv.append(K[a,b])
    M=csr(coo_matrix((mv,(ii,jj)),shape=(N,N)));K=csr(coo_matrix((kv,(ii,jj)),shape=(N,N)));mass=np.asarray(M.sum(axis=1)).ravel()
    edge=np.zeros(N);bi=[];bj=[];bv=[]
    for j in range(nz):
        edgeids=[ids[j,0],ids[j+1,0]];area=2*pi*ri*(zs[j+1]-zs[j])
        for k in range(2):
            edge[edgeids[k]]+=area/2
            for l in range(2):bi.append(edgeids[k]);bj.append(edgeids[l]);bv.append(area*(1/3 if k==l else 1/6))
    B=csr(coo_matrix((bv,(bi,bj)),shape=(N,N))) if consistent else diags(edge)
    if not consistent:M=diags(mass)
    # Искусственной диффузии нет. Схемы различаются только сосредоточением матрицы суммированием по строкам.
    mid=(max(1,int(np.floor(.35*nz+.5)))+min(nz-1,max(max(1,int(np.floor(.35*nz+.5)))+1,int(np.floor(.65*nz+.5)))) )//2 if extra else nz//2
    row_ids=[ids[mid,i] for i in range(nr+1+extra)];center_r=(radial[0]+radial[-1])/2
    def probes(u):
        vals=u[row_ids]+90;return [vals[0],np.interp(center_r,radial,vals),vals[-1]]
    u=np.zeros(N);cache={};hist=[[0,90,90,90]];qin=0;prev=0
    times=sorted(set(np.arange(dt,9000,dt).tolist()+[9000,900,1800,2700,4500,6300]))
    for t in times:
        alpha=8000 if t<=1800 else {'A':600,'B':300,'C':150}[scenario];h=t-prev;key=(round(h,10),alpha)
        if key not in cache:cache[key]=factorized(csc(M/h+K+alpha*B))
        u=cache[key](M@u/h+alpha*edge*(steam(t)-90));qin+=h*alpha*(edge.sum()*(steam(t)-90)-edge@u);prev=t;hist.append([t,*probes(u)])
    h=np.asarray(hist);window=h[:,0]>=60;rate=np.max(h[window,1]-np.interp(h[window,0]-60,h[:,0],h[:,1]));energy=mass@u
    return u+90,dict(center_C=float(h[-1,2]),peak_wall_delta_C=float(np.max(abs(h[:,1]-h[:,3]))),max_inner_rate_C_min=float(rate),energy_balance_relative=float(abs(energy-qin)/max(1,abs(qin))))
if __name__=='__main__':
    base=root/'results'/('reference_'+time.strftime('%Y%m%d_%H%M%S'));base.mkdir(parents=True)
    report=[]
    for profile in ['cylinder','flange']:
        for nr,nz in ([(16,24),(32,48)] if backend.startswith("SciPy") else [(4,6),(8,12)]):
            out=base/f'{profile}_{nr}_{nz}';subprocess.run([str(root/'build-qt/heat_serial.exe'),'--profile',profile,'--nr',str(nr),'--nz',str(nz),'--out',str(out)],check=True,capture_output=True)
            u,a=solve(nr,nz,profile);rows=list(csv.DictReader((out/'final.csv').open()));target=np.array([float(x['temperature_C']) for x in rows]);err=float(np.max(abs(u-target)));assert err<1e-7
            plain,b=solve(nr,nz,profile,project=False,consistent=True)
            row=dict(reference_backend=backend,profile=profile,nr=nr,nz=nz,lumped_reference=a,difference_C=err,consistent_unmodified_reference=b,scheme_difference_final_C=float(np.max(abs(u-plain))))
            report.append(row);print(json.dumps(row),flush=True)
    (root/'reference_latest.json').write_text(json.dumps(report,indent=2));print('INDEPENDENT REFERENCE PASSED',flush=True)
