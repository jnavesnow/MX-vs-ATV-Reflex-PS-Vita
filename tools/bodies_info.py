import struct,sys,collections
d=open(sys.argv[1],'rb').read(); m,nt,np,ns,nl,nodes,rest,names=struct.unpack_from('<8I',d)
o=32
T=[struct.unpack_from('<HHBBI I',d,o+i*0) for i in range(0)]
print('tex',nt,'pieces',np,'sets',ns,'list',nl,'nodes',nodes, 'bytes',len(d))
