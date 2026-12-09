"""Compare 1.2.8 boot-room atlas texels to a Vita framebuffer capture."""
import ctypes
import struct
import sys
import numpy as np
from pathlib import Path
from PIL import Image
f=open(sys.argv[1],'rb')
lib=ctypes.CDLL('liblz4.so.1')
def page(i):
 f.seek(8+20*i);w,h,fmt,pos,size=struct.unpack('<5I',f.read(20));assert fmt==2
 f.seek(pos);out=bytearray()
 while len(out)<w*h*2:
  n,=struct.unpack('<I',f.read(4));sz=min(524288,w*h*2-len(out))
  if n:
   b=ctypes.create_string_buffer(sz);assert lib.LZ4_decompress_safe(f.read(n),b,n,sz)==sz;out.extend(b.raw)
  else:out.extend(f.read(sz))
 a=np.frombuffer(out,'<u2').reshape(h,w)
 return np.stack([(a>>n &15)*17 for n in (12,8,4,0)],axis=-1).astype('uint8')
base=page(1)[600:824,810:1210]
front=page(4)[1248:1290,1359:1571]
im=Image.new('RGBA',(400,224),(16,21,26,255))
im.alpha_composite(Image.fromarray(base));im.alpha_composite(Image.fromarray(front),(98,142))
actual=np.fromfile(sys.argv[2],'uint8').reshape(544,960,4)
# Sample at game texel centers, well away from rounding at destination edges.
rows=((np.arange(224)+.5)*2.4+3.2).astype(int);cols=((np.arange(400)+.5)*2.4).astype(int)
samples=actual[rows[:,None],cols]
delta=np.abs(samples[...,:3].astype(int)-np.asarray(im)[...,:3].astype(int)).max(axis=2)
print('per-pixel RGB max errors',np.unique(delta,return_counts=True))
if delta.any():
 raise SystemExit('Boot room pixels differ')
