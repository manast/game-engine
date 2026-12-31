import numpy as np
rng=np.random.default_rng(5)
def noise3(n):
    g=rng.random((n,n,n))
    def f(p):
        i=np.floor(p).astype(int); u=p-i; u=u*u*(3-2*u); r=0
        for a in(0,1):
            for b in(0,1):
                for c in(0,1):
                    r=r+g[(i[...,0]+a)%n,(i[...,1]+b)%n,(i[...,2]+c)%n]*np.where(a,u[...,0],1-u[...,0])*np.where(b,u[...,1],1-u[...,1])*np.where(c,u[...,2],1-u[...,2])
        return r
    return f
N3=noise3(16)
def fbm(p): return (N3(p)+.5*N3(p*2.1+3)+.25*N3(p*4.3+7)+.12*N3(p*8.7+1))/1.87
