import struct,sys
b=open(sys.argv[1],'rb').read(); i=0; t0=None; mx=int(sys.argv[2]) if len(sys.argv)>2 else 9999; n=0
while i<len(b):
    t,e,ip,p,l,k=struct.unpack_from('<IBIHHH',b,i); d=b[i+15:i+15+k]; i+=15+k
    if p==3659:
        t0=t0 or t; n+=1
        if n<=mx: print(f"{(t-t0)/1000:7.3f} {'PC->PS4' if e else 'PS4->PC'} {k:4d} {d.hex(' ',4) if k<200 else d.hex(' ',4)[:400]}")
