# tools/trapmap.py: build/trap/* and build/blocks/* -> compat/lot_pieces.h: the 64 KB pieces of the start-up's heap that the lot's core needs of its own
import glob
own=set()
for f in glob.glob('build/trap/*'): own.update(k for r,k in (map(int,l.split()) for l in open(f)) if r==2)
L={f:[tuple(map(int,l.split())) for l in open(f)] for f in sorted(glob.glob('build/blocks/*.txt'))}; assert len(L)==3; B=[b for v in L.values() for b in v]; top=max(a+n for a,n in B); print({f:max(a+n for a,n in v)/65536 for f,v in L.items()})
# the three buffers of the ruts: blank in both while the lot is ridden (it digs none), so the event's do; the pieces at their ends as the other blocks there need
ruts=[(a,n) for a,n in next(iter(L.values())) if n==4<<20 and a in (0x2c38970,0x3038a50,0x3438b50)]; assert len(ruts)==3 and all(r in v for v in L.values() for r in ruts)
lo,hi=(ruts[0][0]>>16)+1,(ruts[2][0]+ruts[2][1])>>16
own={k for k in own if not lo<=k<hi}
TOP=top>>16; own={k for k in own if k<TOP}; runs=[]
for k in sorted(own|{TOP}):
    if runs and runs[-1][1]==k: runs[-1][1]=k+1
    else: runs.append([k,k+1])
out=[]
for a,b in runs:
    e=b<<16; need=max([x+n-e for x,n in B if x<e<x+n] or [0]); out.append((a,b,0 if b>TOP else min(65536,(need+255)//256*256)))
    if need>65536: print('a block of',[n for x,n in B if x<e<x+n],'reaches past piece',b)
open('compat/lot_pieces.h','w').write('/* made by tools/trapmap.py: {from, to, bytes copied beyond} */\n#define LOT_TOP %d /* the last piece the start-up reaches */\n#define LOT_RUTS_FROM %d /* the buffers of the ruts: the first core has them, whatever is in here */\n#define LOT_RUTS_TO %d\nstatic const int LOT_OWN[][3] = {%s};\n'%(TOP,lo,hi,', '.join('{%d, %d, %d}'%x for x in out[:-1] if x[1]<=TOP) + (', {%d, %d, 0}'%(out[-1][0],TOP) if out[-1][0]<TOP else '')))
print(len(out),'runs, %.1f MB + %.2f MB tails; top piece %d'%(sum(b-a for a,b,_ in out)/16,sum(t for *_,t in out)/1048576,TOP))
