from Crypto.Cipher import Blowfish
import os,struct
KEY=bytes.fromhex('baecb78aea25cae4')
IVX=bytes.fromhex('75fa2995054d415f')
def decrypt(d):
    iv=bytes(a^b for a,b in zip(d[:8],IVX))
    p=Blowfish.new(KEY,Blowfish.MODE_CBC,iv).decrypt(d[8:])
    n=struct.unpack('<I',p[-4:])[0]
    assert len(p)-12< n <=len(p), 'bad length'
    return p[:n]
def encrypt(p):
    raw=os.urandom(8); iv=bytes(a^b for a,b in zip(raw,IVX))
    L=len(p); tot=-(-(L+4)//8)*8
    body=p+os.urandom(tot-L-4)+struct.pack('<I',L)
    return raw+Blowfish.new(KEY,Blowfish.MODE_CBC,iv).encrypt(body)
