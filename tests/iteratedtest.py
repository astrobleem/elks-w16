import struct,tempfile,pathlib,subprocess,sys,os
from manysegtest import fixture
w=lambda b,p,*v:struct.pack_into('<'+'H'*len(v),b,p,*v)
rec=lambda n,x:struct.pack('<HH',n,len(x))+x
rawdata=b'ALPHA'*3+b'BETA'*4+b'end';packed=rec(3,b'ALPHA')+rec(4,b'BETA')+rec(1,b'end')
code=bytes.fromhex('b8 2a 4c cd 21')
def new(compressed):
 b=fixture(3)
 def put(p,raw,enc,flags,minsize):
  while len(b)%16:b.append(0)
  w(b,p,len(b)//16,len(enc if compressed else raw),flags+(8 if compressed else 0),minsize)
  b.extend(enc if compressed else raw)
 put(128,rawdata,packed,1,48);put(144,code,rec(1,code),0,16)
 return b
with tempfile.TemporaryDirectory() as temp:
 p=pathlib.Path(temp)
 for name,compressed in [('plain',False),('iter',True)]:
  d=p/name;d.mkdir();exe=d/'run.exe';exe.write_bytes(new(compressed))
  out=subprocess.run(['src/w16host','-o',str(d),str(exe)],capture_output=True,text=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
  assert out.returncode==0 and 'live allocations after free 0' in out.stdout,out
 for n in range(1,4):assert (p/'plain'/f'seg{n}.bin').read_bytes()==(p/'iter'/f'seg{n}.bin').read_bytes()
 assert (p/'iter'/'seg1.bin').read_bytes()[:len(rawdata)]==rawdata
 print('Packed and plain initialized bytes, zero padding, code and all ownership cleanup match.')
