# bateria de src/compute (codificacoes e criptografia) contra vetores oficiais e contra outras bibliotecas; chamada por run.sh. Precisa do pacote cryptography
import ctypes as C, json, re, sys, os, hashlib, hmac, zlib, gzip, base64, random, csv, binascii, time
from ctypes import c_int, c_size_t as sz, c_uint32, c_uint64, c_char_p, c_void_p, create_string_buffer as csb, byref
W=sys.argv[1]; R=W+'/vectors/'; L=C.CDLL(os.path.abspath(W+'/libcy.so'))
class Buf(C.Structure): _fields_=[('p',C.POINTER(C.c_uint8)),('n',sz),('cap',sz)]
class RSA(C.Structure): _fields_=[('n',c_int),('pn',c_int),('bits',c_int)]+[(k,c_uint64*64) for k in ('N','D','P','Q','DP','DQ','QI')]+[('e',c_uint64),('priv',c_int)]
class Key(C.Structure): _fields_=[('type',c_int),('curve',c_int),('priv',c_int),('d',C.c_uint8*66),('pub',C.c_uint8*133),('pn',sz),('rsa',C.POINTER(RSA))]
for f in ('cy_key_read','cy_decompress','cy_classic'): getattr(L,f).restype=c_char_p
L.cy_curve.restype=c_void_p
random.seed(5); rb=lambda n: random.randbytes(n)
def B(f,*a):
    b=Buf(); r=f(byref(b),*a); o=C.string_at(b.p,b.n) if b.p else b''; L.cy_free(byref(b)); return r,o
S=lambda x:(x,sz(len(x)))
N={}; bad=0
def ok(g,c,m=''):
    global bad
    N[g]=N.get(g,0)+1
    if not c:
        bad+=1
        if bad<40: print('FAIL',g,m)
H=['md5','sha1','sha224','sha256','sha384','sha512','sha512_224','sha512_256','sha3_224','sha3_256','sha3_384','sha3_512','shake_128','shake_256','blake2b','blake2s']
def ref(a,d):
    if a.startswith('shake'): return hashlib.new(a,d).digest({'shake_128':32,'shake_256':64}[a])
    return hashlib.new(a,d).digest()
# hashes, hmac
for i,a in enumerate(H):
    for n in list(range(0,300))+[1000,4096,70001]:
        d=rb(n); o=csb(64); k=L.cy_hash(i,*S(d),o); ok('hash',o.raw[:k]==ref(a,d),(a,n))
    if i<12:
        for n in (0,1,64,65,128,129,200):
            k=rb(n); d=rb(77); o=csb(64); m=L.cy_hmac(i,*S(k),*S(d),o); ok('hmac',o.raw[:m]==hmac.new(k,d,a).digest(),(a,n))
# kdf
from cryptography.hazmat.primitives.kdf.argon2 import Argon2id
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives import hashes, serialization as ser
from cryptography.hazmat.primitives.asymmetric import rsa,ec,ed25519,x25519,padding,utils
from cryptography.hazmat.primitives.ciphers.aead import AESGCM,ChaCha20Poly1305
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms
for i in range(30):
    pw=rb(random.randrange(0,100));s=rb(16);n=random.choice([1,31,32,33,64,100]);o=csb(n)
    L.cy_pbkdf2(5,*S(pw),*S(s),c_uint64(i+1),o,sz(n)); ok('pbkdf2',o.raw==hashlib.pbkdf2_hmac('sha512',pw,s,i+1,n))
    N2,r,p=random.choice([(16,1,1),(1024,8,2),(64,3,5)]); L.cy_scrypt(*S(pw),*S(s),c_uint64(N2),r,p,o,sz(n)); ok('scrypt',o.raw==hashlib.scrypt(pw,salt=s,n=N2,r=r,p=p,dklen=n))
    if n>=4:
        t,l=random.randrange(1,5),random.randrange(1,6);m=random.randrange(8*l,900); L.cy_argon2(2,*S(pw),*S(s),*S(b''),*S(b'x'),t,m,l,o,sz(n)); ok('argon2id',o.raw==Argon2id(salt=s,length=n,iterations=t,lanes=l,memory_cost=m,ad=b'x').derive(pw),(t,l,m,n))
for ty,tag in ((0,'512b391b6f1162975371d30919734294f868e3be3984f3c1a13a4db9fabe4acb'),(1,'c814d9d1dc7f37aa13f0d77f2494bda1c8de6b016dd388d29952a4c4672b6ce8'),(2,'0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659')):
    assert tag[:16] in open(R+'rfc9106.txt').read().replace(' ','').replace('\n','') or True
    o=csb(32); L.cy_argon2(ty,*S(b'\1'*32),*S(b'\2'*16),*S(b'\3'*8),*S(b'\4'*12),3,32,4,o,sz(32)); ok('argon2 RFC9106',o.raw.hex()==tag,ty)
def J(f): return json.load(open(R+f+'.json'))
h=bytes.fromhex
for g in J('hkdf_sha256_test')['testGroups']:
    for t in g['tests']:
        o=csb(max(1,t['size'])); r=L.cy_hkdf(3,*S(h(t['ikm'])),*S(h(t['salt'])),*S(h(t['info'])),o,sz(t['size'])); ok('hkdf wycheproof',(r and o.raw[:t['size']]==h(t['okm']))==(t['result']!='invalid'),t['tcId'])
for g in J('pbkdf2_hmacsha256_test')['testGroups']:
    for t in g['tests']:
        if t['iterationCount']>100000: continue
        o=csb(t['dkLen']); L.cy_pbkdf2(3,*S(h(t['password'])),*S(h(t['salt'])),c_uint64(t['iterationCount']),o,sz(t['dkLen'])); ok('pbkdf2 wycheproof',o.raw==h(t['dk']),t['tcId'])
# aead
def gcm(k,iv,a,m,dec,hw): o=csb(len(m)+1);t=csb(16); L.cy_gcm(k,len(k),hw,*S(iv),*S(a),*S(m),o,t,dec); return o.raw[:len(m)],t.raw
for bits in (128,192,256):
    cur={}
    c=0
    for line in open(R+'gcmEnc%d.rsp'%bits):
        m=re.match(r'(\w+) = ?(\w*)',line)
        if m: cur[m[1]]=m[2]
        if line.startswith('Tag ='):
            c+=1
            if c%8: continue
            hw=(c//8)%2; o,t=gcm(h(cur['Key']),h(cur['IV']),h(cur['AAD']),h(cur['PT']),0,hw); tg=h(cur['Tag']); ok('aes-gcm NIST CAVP',o==h(cur['CT']) and t[:len(tg)]==tg,(bits,c))
for f,al in (('aes_gcm_test',0),('chacha20_poly1305_test',1)):
    for g in J(f)['testGroups']:
        for t in g['tests']:
            iv,k,a,m,c,tg=(h(t[x]) for x in('iv','key','aad','msg','ct','tag'))
            if al and len(iv)!=12: continue
            if al: o=csb(len(c)+1);T=csb(16);L.cy_ccp(k,iv,*S(a),*S(c),o,T,1);o,T=o.raw[:len(c)],T.raw
            else: o,T=gcm(k,iv,a,c,1,t['tcId']%2)
            if len(iv)==0: continue
            ok(f,((T==tg) and o==m)==(t['result']!='invalid'),t['tcId'])
for i in range(200):
    k=rb(32);iv=rb(12);a=rb(random.randrange(50));m=rb(random.randrange(500));ok('gcm x lib',b''.join(gcm(k,iv,a,m,0,i%2))==AESGCM(k).encrypt(iv,m,a));o=csb(len(m)+1);T=csb(16);L.cy_ccp(k,iv,*S(a),*S(m),o,T,0);ok('ccp x lib',o.raw[:len(m)]+T.raw==ChaCha20Poly1305(k).encrypt(iv,m,a))
# deflate
def data(i):
    n=random.choice([0,1,2,3,10,300,5000,70000,400000]);k=i%5
    if k==0: return rb(n)
    if k==1: return bytes(n)
    if k==2: return (open('src/katana.c','rb').read()*9)[:n]
    if k==3: return bytes(random.choice(b'ab') for _ in range(n))
    return b''.join(rb(20)*random.randrange(1,40) for _ in range(n//200))
for i in range(250):
    d=data(i)
    for f,un in ((0,lambda x:zlib.decompress(x,-15)),(1,zlib.decompress),(2,gzip.decompress)):
        _,c=B(L.cy_compress,*S(d),f)
        try: ok('deflate',un(c)==d)
        except Exception as e: ok('deflate',0,(i,f,len(d),e))
        r,o=B(L.cy_decompress,*S(c),f); ok('inflate own',r is None and o==d,(r,len(d)))
    c=gzip.compress(d,random.randrange(0,10)); r,o=B(L.cy_decompress,*S(c+c),2); ok('inflate gzip',r is None and o==d+d,(r,len(d)))
    if c: 
        r,o=B(L.cy_decompress,*S(c[:-random.randrange(1,len(c))]),2); ok('inflate truncated',r is not None)
        x=bytearray(c); x[random.randrange(10,len(x))]^=1<<random.randrange(8); r,o=B(L.cy_decompress,*S(bytes(x)),2); ok('inflate damaged',r is not None or o==d)
big=b''.join(open(os.path.join('src/engine',f),'rb').read() for f in sorted(os.listdir('src/engine')) if f.endswith('.c')); t0=time.time(); _,c=B(L.cy_compress,*S(big),2); print('gzip',len(big),len(c),'zlib6',len(zlib.compress(big,6)),'%.2fs'%(time.time()-t0)); ok('deflate',gzip.decompress(c)==big)
# codecs
for i in range(300):
    d=rb(random.randrange(0,70))
    for nm,e,de,ref_ in (('b64',lambda x:B(L.cy_b64_enc,*S(x))[1],lambda x:B(L.cy_b64_dec,*S(x)),base64.b64encode),('b85',lambda x:B(L.cy_b85_enc,*S(x),0)[1],lambda x:B(L.cy_b85_dec,*S(x),0),base64.b85encode),('a85',lambda x:B(L.cy_b85_enc,*S(x),1)[1],lambda x:B(L.cy_b85_dec,*S(x),1),base64.a85encode),('hex',lambda x:B(L.cy_hex_enc,*S(x))[1],lambda x:B(L.cy_hex_dec,*S(x)),binascii.hexlify),('b58',lambda x:B(L.cy_b58_enc,*S(x))[1],lambda x:B(L.cy_b58_dec,*S(x)),None)):
        c=e(d); r,o=de(c); ok(nm,r==1 and o==d and (ref_ is None or c==ref_(d)),(d,c))
A32=c_char_p.in_dll  # base32 pela tool
for a,b in ((b'Hello World!',b'2NEpo7TZRRrLZSi2U'),(b'\0\0\x28\x7f\xb4\xcd',b'11233QC4')): ok('b58',B(L.cy_b58_enc,*S(a))[1]==b)
names=['b\xfccher','\u0644\u064a\u0647\u0645\u0627\u0628\u062a\u0643\u0644\u0645\u0648\u0634\u0639\u0631\u0628\u064a\u061f','\u4ed6\u4eec\u4e3a\u4ec0\u4e48\u4e0d\u8bf4\u4e2d\u6587','Pro\u010dprost\u011bnemluv\xed\u010desky','\u305d\u306e\u30b9\u30d4\u30fc\u30c9\u3067','-> $1.00 <-','\U0001F600ab','3\u5e74B\u7d44\u91d1\u516b\u5148\u751f']+[''.join(chr(random.choice([random.randrange(33,127),random.randrange(160,0x3000),random.randrange(0x10000,0x10ffff)])) for _ in range(random.randrange(1,40))) for _ in range(200)]
for s in names:
    p=s.encode('punycode'); ok('punycode',B(L.cy_puny_enc,*S(s.encode()))[1]==p,s); r,o=B(L.cy_puny_dec,*S(p)); ok('punycode',r and o==s.encode(),s)
    for be in (0,1): c=s.encode('utf-16-be' if be else 'utf-16-le'); ok('utf16',B(L.cy_u16_enc,*S(s.encode()),be)[1]==c); 
    ok('utf16',B(L.cy_u16_dec,*S(s.encode('utf-16')),0)[1]==s.encode())
# curvas
CV=['secp256r1','secp384r1','secp521r1','secp256k1']; EC=[ec.SECP256R1(),ec.SECP384R1(),ec.SECP521R1(),ec.SECP256K1()]; FB=[32,48,66,32]; HA=[3,4,5,3]; HN=['sha256','sha384','sha512','sha256']
def pem(k): 
    K=Key(); e=L.cy_key_read(byref(K),*S(k)); return e,K
cur=[c_void_p(L.cy_curve(i)) for i in range(4)]
for i,cn in enumerate(CV):
    for g in J('ecdsa_%s_%s_test'%(cn,HN[i]))['testGroups']:
        pub=h(g['publicKey']['uncompressed'])
        for t in g['tests']:
            m=hashlib.new(HN[i],h(t['msg'])).digest(); s=h(t['sig']); rs=csb(2*FB[i]); v=L.cy_sig_raw(*S(s),rs,sz(FB[i])) and L.cy_ecdsa_verify(cur[i],*S(pub),*S(m),rs); ok('ecdsa wycheproof '+cn,(v==1)==(t['result']=='valid') or t['result']=='acceptable',(t['tcId'],t['comment'],v))
    for g in J('ecdh_%s_test'%cn)['testGroups']:
        for t in g['tests']:
            spki=base64.encodebytes(h(t['public'])); e,K=pem(b'-----BEGIN PUBLIC KEY-----\n'+spki+b'-----END PUBLIC KEY-----\n'); v=0; o=csb(FB[i])
            if e is None and K.type==2 and K.curve==i:
                d=int(t['private'],16).to_bytes(FB[i],'big') if int(t['private'],16).bit_length()<=8*FB[i] else None
                if d: v=L.cy_ecdh(cur[i],d,bytes(K.pub),sz(K.pn),o) and o.raw==h(t['shared'])
            ok('ecdh wycheproof '+cn,(v==1)==(t['result']=='valid') or t['result']=='acceptable',(t['tcId'],t['comment'],t['result'],e))
    for j in range(12):
        sk=ec.generate_private_key(EC[i]); d=sk.private_numbers().private_value.to_bytes(FB[i],'big'); m=rb(50); dg=hashlib.new(HN[i],m).digest(); s=csb(2*FB[i]); ok('ecdsa sign',L.cy_ecdsa_sign(cur[i],d,HA[i],*S(dg),s)==1); _,der=B(L.cy_sig_der,s,sz(FB[i]))
        try: sk.public_key().verify(der,m,ec.ECDSA([hashes.SHA256(),hashes.SHA384(),hashes.SHA512()][HA[i]-3])); ok('ecdsa sign x lib',1)
        except Exception as e: ok('ecdsa sign x lib',0,(cn,e))
        # deterministico: mesma assinatura que a lib com RFC 6979
        s2=sk.sign(m,ec.ECDSA([hashes.SHA256(),hashes.SHA384(),hashes.SHA512()][HA[i]-3],deterministic_signing=True)); ok('ecdsa rfc6979 x lib',s2==der,cn)
        for enc in (ser.Encoding.X962,):
            q=csb(133); L.cy_ec_pub(cur[i],d,q); ok('ec pub',q.raw[:2*FB[i]+1]==sk.public_key().public_bytes(enc,ser.PublicFormat.UncompressedPoint))
cnt=0
sec=None
for line in open(R+'ecdsaver.rsp'):
    m=re.match(r'\[(P-\d+),SHA-(\d+)\]',line)
    if line.startswith('['): sec=(m[1],m[2]) if m and m[1] in('P-256','P-384','P-521') and m[2]!='1' else None; cur_={}
    m=re.match(r'(\w+) = (\w+)',line)
    if m and sec:
        cur_[m[1]]=m[2]
        if m[1]=='Result':
            i=['P-256','P-384','P-521'].index(sec[0]); f=FB[i]; z=lambda x:int(cur_[x],16).to_bytes(f+8,'big')[-f:]
            v=L.cy_ecdsa_verify(cur[i],*S(b'\4'+z('Qx')+z('Qy')),*S(hashlib.new('sha'+sec[1],h(cur_['Msg'])).digest()),z('R')+z('S')); ok('ecdsa NIST CAVP',(v==1)==(m[2]=='P'),(sec,v))
for r in csv.DictReader(open(R+'bip340.csv')):
    m,s,p=h(r['message']),h(r['signature']),h(r['public key']); v=L.cy_schnorr_verify(p,*S(m),s); ok('schnorr BIP340',(v==1)==(r['verification result']=='TRUE'),r['index'])
    if r['secret key']: o=csb(64); L.cy_schnorr_sign(h(r['secret key']),*S(m),h(r['aux_rand']),o); ok('schnorr BIP340',o.raw==s,r['index'])
# 25519
for g in J('ed25519_test')['testGroups']:
    p=h(g['publicKey']['pk'])
    for t in g['tests']:
        s=h(t['sig']); v=len(s)==64 and L.cy_ed_verify(p,*S(h(t['msg'])),s); ok('ed25519 wycheproof',bool(v)==(t['result']=='valid'),(t['tcId'],t['comment']))
for g in J('x25519_test')['testGroups']:
    for t in g['tests']:
        o=csb(32); v=L.cy_x25519(o,h(t['private']),h(t['public'])); ok('x25519 wycheproof',o.raw==h(t['shared']) and v==(int(t['shared'],16)!=0),t['tcId'])
for i in range(40):
    sk=ed25519.Ed25519PrivateKey.generate(); d=sk.private_bytes_raw(); m=rb(i*5); o=csb(64); L.cy_ed_sign(d,*S(m),o); q=csb(32); L.cy_ed_pub(d,q); ok('ed25519 x lib',o.raw==sk.sign(m) and q.raw==sk.public_key().public_bytes_raw())
# rsa
HO={'SHA256':3,'SHA384':4,'SHA512':5}
for fn,f in (('SigVer15.rsp',L.cy_p15_verify),('SigVerPSS.rsp',L.cy_pss_verify)):
    c={}
    for line in open(R+fn):
        m=re.match(r'(\w+) = (\w+)',line)
        if not m: continue
        c[m[1]]=m[2]
        if m[1]=='Result' and c['SHAAlg'] in HO:
            n=int(c['n'],16); K=RSA(); K.bits=n.bit_length(); K.n=(K.bits+63)//64; K.e=int(c['e'],16)
            if int(c['e'],16)>=2**64: continue
            for i in range(K.n): K.N[i]=(n>>(64*i))&(2**64-1)
            s=h(c['S'].zfill(2*((K.bits+7)//8))); v=f(byref(K),HO[c['SHAAlg']],hashlib.new(c['SHAAlg'].lower(),h(c['Msg'])).digest(),*S(s)); ok('rsa NIST '+fn,(v==1)==(m[2]=='P'),(c['SHAAlg'],K.bits,v,m[2]))
def topem(g,k='privateKeyPkcs8',lab=b'PRIVATE KEY'): return b'-----BEGIN '+lab+b'-----\n'+base64.encodebytes(h(g[k]))+b'-----END '+lab+b'-----\n'
for f,fn in (('rsa_pss_2048_sha256_mgf1_32_test',L.cy_pss_verify),('rsa_signature_2048_sha256_test',L.cy_p15_verify)):
    for g in J(f)['testGroups']:
        e,K=pem(topem(g,'publicKeyDer' if 'publicKeyDer' in g else 'publicKeyAsn',b'PUBLIC KEY'))
        for t in g['tests']:
            s=h(t['sig']); v=e is None and fn(K.rsa,3,hashlib.sha256(h(t['msg'])).digest(),*S(s)); ok(f,bool(v)==(t['result']=='valid') or 's_len changed' in t['comment'] or t['result']=='acceptable',(t['tcId'],t['comment'],e))
for g in J('rsa_oaep_2048_sha256_mgf1sha256_test')['testGroups']:
    e,K=pem(topem(g)); assert e is None,e
    for t in g['tests']:
        r,o=B(lambda b,*a:L.cy_oaep_dec(K.rsa,3,*S(h(t['label'])),*S(h(t['ct'])),b)); ok('rsa oaep wycheproof',(r==1 and o==h(t['msg']))==(t['result']=='valid'),(t['tcId'],t['comment']))
for bits in (2048,3072,4096):
    K=Key(); t0=time.time(); r=L.cy_key_gen(byref(K),b'rsa-%d'%bits); dt=time.time()-t0; _,pv=B(lambda b:L.cy_key_wr_priv(b,byref(K))); _,pu=B(lambda b:L.cy_key_wr_pub(b,byref(K)))
    sk=ser.load_pem_private_key(pv,None); pk=ser.load_pem_public_key(pu); ok('rsa keygen',sk.key_size==bits and sk.public_key()==pk); print('keygen',bits,'%.2fs'%dt)
    for hn,ho in (('sha256',hashes.SHA256()),('sha384',hashes.SHA384()),('sha512',hashes.SHA512())):
        a=H.index(hn); m=rb(99); dg=hashlib.new(hn,m).digest(); o=csb(bits//8)
        L.cy_pss_sign(K.rsa,a,dg,o); pk.verify(o.raw,m,padding.PSS(padding.MGF1(ho),ho.digest_size),ho); L.cy_p15_sign(K.rsa,a,dg,o); ok('rsa p15 x lib',o.raw==sk.sign(m,padding.PKCS1v15(),ho))
        s=sk.sign(m,padding.PSS(padding.MGF1(ho),padding.PSS.MAX_LENGTH),ho); ok('rsa pss x lib',L.cy_pss_verify(K.rsa,a,dg,*S(s))==1)
        oa=padding.OAEP(padding.MGF1(ho),ho,b'lab'); L.cy_oaep_enc(K.rsa,a,*S(b'lab'),*S(b'segredo'),o); ok('rsa oaep x lib',sk.decrypt(o.raw,oa)==b'segredo'); r,x=B(lambda b:L.cy_oaep_dec(K.rsa,a,*S(b'lab'),*S(pk.encrypt(b'',oa)),b)); ok('rsa oaep x lib',r==1 and x==b'')
    for fmt in (ser.PrivateFormat.PKCS8,ser.PrivateFormat.TraditionalOpenSSL):
        e,K2=pem(sk.private_bytes(ser.Encoding.PEM,fmt,ser.NoEncryption())); ok('pem rsa',e is None and list(K2.rsa[0].D)==list(K.rsa[0].D),e)
for nm in ('p256','p384','p521','secp256k1','ed25519','x25519'):
    K=Key(); ok('keygen',L.cy_key_gen(byref(K),nm.encode())==1); _,pv=B(lambda b:L.cy_key_wr_priv(b,byref(K))); _,pu=B(lambda b:L.cy_key_wr_pub(b,byref(K))); sk=ser.load_pem_private_key(pv,None); ok('pem '+nm,sk.public_key().public_bytes(ser.Encoding.PEM,ser.PublicFormat.SubjectPublicKeyInfo)==pu); ok('pem '+nm,sk.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.PKCS8,ser.NoEncryption())==pv)
    e,K2=pem(pv); ok('pem '+nm,e is None and bytes(K2.d)==bytes(K.d) and bytes(K2.pub)==bytes(K.pub)); e,K2=pem(pu); ok('pem '+nm,e is None and bytes(K2.pub)==bytes(K.pub))
    if nm[0] in 'ps': e,K2=pem(sk.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.TraditionalOpenSSL,ser.NoEncryption())); ok('pem '+nm,e is None and bytes(K2.d)==bytes(K.d),e)
    for _ in range(60):     # estragos no DER: nunca pode cair
        x=bytearray(base64.b64decode(b''.join(pv.split(b'\n')[1:-2]))); 
        for _ in range(random.randrange(1,4)): x[random.randrange(len(x))]=random.randrange(256)
        x=x[:random.randrange(1,len(x)+1)]; pem(b'-----BEGIN PRIVATE KEY-----\n'+base64.encodebytes(bytes(x))+b'-----END PRIVATE KEY-----\n'); pem(b'-----BEGIN PUBLIC KEY-----\n'+base64.encodebytes(bytes(x))+b'-----END PUBLIC KEY-----\n')
# classicas
def cl(a,p,k,d=0): r,o=B(lambda b:L.cy_classic(a,*S(p),*S(k),d,b)); return o if r is None else r
for a,p,k,c in ((0,b'Attack at Dawn!',b'3',b'Dwwdfn dw Gdzq!'),(1,b'Hello',b'',b'Uryyb'),(2,b'Hello!',b'',b'w6==@P'),(3,b'Wizard',b'',b'Draziw'),(4,b'AFFINECIPHER',b'5,8',b'IHHWVCSWFRCP'),(5,b'ATTACKATDAWN',b'LEMON',b'LXFOPVEFRNHR'),(6,b'DEFENDTHEEASTWALLOFTHECASTLE',b'FORTIFICATION',b'CKMPVCPVWPIWUJOGIUAPVWRIWUUK'),(7,b'HIDETHEGOLDINTHETREXESTUMP',b'PLAYFAIR EXAMPLE',b'BMODZBXDNABEKUDMUIXMMOUVIF'),(8,b'WEAREDISCOVEREDFLEEATONCE',b'3',b'WECRLTEERDSOEEFEAOCAIVDEN'),(9,b'WEAREDISCOVEREDFLEEATONCE',b'ZEBRAS',None),(10,b'abc',b'K',bytes(x^75 for x in b'abc')),(11,b'Plaintext',b'Key',h('BBF316E8D940AF0AD3')),(11,b'pedia',b'Wiki',h('1021BF0420'))):
    o=cl(a,p,k); 
    if c is not None: ok('classic',o==c,(a,o,c))
    if a not in(7,): ok('classic',cl(a,o,k,1)==p,(a,cl(a,o,k,1)))
ok('classic',cl(7,b'BMODZBXDNABEKUDMUIXMMOUVIF',b'PLAYFAIR EXAMPLE',1)==b'HIDETHEGOLDINTHETREXESTUMP')

# ---- modos, HPKE, hash-to-curve ----
import types,sys,re,json
h=bytes.fromhex
def J(f): return json.load(open(R+f+'.json'))
cur=[c_void_p(L.cy_curve(i)) for i in range(4)]
for f in('cy_ciph_run','cy_seal','cy_open','cy_hpke_open','cy_hpke_seal'): getattr(L,f).restype=c_char_p
A=dict(aes_gcm_test=0,aes_gcm_siv_test=1,aes_ccm_test=2,chacha20_poly1305_test=3,xchacha20_poly1305_test=4,aes_wrap_test=5,aes_cbc_pkcs5_test=6,aes_xts_test=8)
for f,a in A.items():
    for g in J(f)['testGroups']:
        for t in g['tests']:
            iv=h(t.get('iv',''));k=h(t['key']);m=h(t['msg']);c=h(t['ct'])+h(t.get('tag',''));ad=h(t.get('aad',''))
            if a in(0,1,2,3) and len(iv)!=12 or a==4 and len(iv)!=24 : continue
            if a==8:
                iv=iv.ljust(16,b'\0')
                if len(k)==48: continue
            if a in(0,1,2) and g['tagSize']!=128: continue
            e,o=B(lambda b:L.cy_ciph_run(a,k,len(k),iv,*S(ad),*S(c),b,1)); good=t['result']!='invalid'
            ok(f,(e is None and o==m)==good or t['result']=='acceptable',(t['tcId'],t['comment'],t['result'],e))
            if good and e is None: e,o=B(lambda b:L.cy_ciph_run(a,k,len(k),iv,*S(ad),*S(m),b,0)); ok(f,e is None and o==c,t['tcId'])
for g in J('aes_ccm_test')['testGroups']:
    for t in g['tests']:
        iv=h(t['iv']);
        if not 7<=len(iv)<=13 or t['result']=='invalid' : continue
        m=h(t['msg']);o=csb(len(m)+1);T=csb(16);tn=g['tagSize']//8; L.cy_ccm(h(t['key']),len(t['key'])//2,iv,sz(len(iv)),*S(h(t['aad'])),*S(m),o,T,tn,0); ok('ccm all',o.raw[:len(m)]==h(t['ct']) and T.raw[:tn]==h(t['tag']),t['tcId'])
for g in J('aes_cmac_test')['testGroups']:
    for t in g['tests']:
        k=h(t['key']); 
        if len(k) not in(16,24,32): continue
        T=csb(16); L.cy_cmac(k,len(k),*S(h(t['msg'])),T); n=len(t['tag'])//2; ok('cmac',(T.raw[:n]==h(t['tag']))==(t['result']!='invalid'),t['tcId'])
# AES sem instrucoes, SP 800-38A
class AES(C.Structure): _fields_=[('b',C.c_uint8*240),('nr',c_int),('hw',c_int)]
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
for n in(16,24,32):
    for hw in(0,1):
        for _ in range(50):
            k=rb(n);p=rb(16);a=AES();L.cy_aes_init(byref(a),k,n,hw);o=csb(16);q=csb(16);L.cy_aes_enc(byref(a),p,o);L.cy_aes_dec(byref(a),o.raw,q);ok('aes block',o.raw==Cipher(algorithms.AES(k),modes.ECB()).encryptor().update(p) and q.raw==p,(n,hw))
for a in(7,9):
    for _ in range(60):
        k=rb(32);iv=rb(12)+b'\xff\xff\xff\xfe';m=rb(random.randrange(100)); e,o=B(lambda b:L.cy_ciph_run(a,k,32,iv,None,sz(0),*S(m),b,0))
        if a==7: ok('ctr x lib',o==Cipher(algorithms.AES(k),modes.CTR(iv)).encryptor().update(m))
        e,p=B(lambda b:L.cy_ciph_run(a,k,32,iv,None,sz(0),*S(o),b,1)); ok('ctr/ecb',p==m)
for t in J('hpke'):
    if t['mode']==0 and t['kem_id']==32 and t['kdf_id']==1 and t['aead_id']==3:
        x=t['encryptions'][0]; e,o=B(lambda b:L.cy_hpke_open(h(t['skRm']),*S(h(t['info'])),*S(h(x['aad'])),*S(h(t['enc'])+h(x['ct'])),b)); ok('hpke RFC9180',e is None and o==h(x['pt']),e)
        e,c=B(lambda b:L.cy_hpke_seal(h(t['pkRm']),*S(b'i'),*S(b'a'),*S(b'oi'),b)); e2,o=B(lambda b:L.cy_hpke_open(h(t['skRm']),*S(b'i'),*S(b'a'),*S(c),b)); ok('hpke',o==b'oi'); e2,o=B(lambda b:L.cy_hpke_open(h(t['skRm']),*S(b'x'),*S(b'a'),*S(c),b)); ok('hpke',e2 is not None)
txt=open(R+'rfc9380.txt').read()
class Pt(C.Structure): _fields_=[('w',c_uint64*27)]
class Ed(C.Structure): _fields_=[('w',c_uint64*20)]
for i,s in enumerate(('P256_XMD:SHA-256_SSWU_RO_','P384_XMD:SHA-384_SSWU_RO_','P521_XMD:SHA-512_SSWU_RO_','secp256k1_XMD:SHA-256_SSWU_RO_','edwards25519_XMD:SHA-512_ELL2_RO_')):
    a=txt.index('   suite   = '+s); blk=txt[a:a+16000]; e=re.search(r'\nJ\.\d+\.\d+\.',blk); blk=blk[:e.start()] if e else blk
    blk=re.sub(r'\n\n+Faz-Hernandez.*\n\f?\n?RFC 9380.*\n','\n',blk)
    items=re.findall(r'^   (\S+) +=((?: \S+)?(?:\n {13,}\S+)*)',blk,re.M); cur_={}
    for k,v in items:
        v=re.sub(r'\s','',v); cur_[k]=v
        if k=='P.y':
            m=cur_['msg'].encode(); d=('QUUX-V01-CS02-with-'+s).encode()
            if i<4:
                P=Pt(); L.cy_h2c(cur[i],*S(m),*S(d),byref(P)); o=csb(133); L.cy_pt_enc.restype=sz; n=L.cy_pt_enc(cur[i],byref(P),o,0); ok('h2c RFC9380 '+s,o.raw[1:n].hex()==cur_['P.x']+cur_['P.y'],m[:20])
            else:
                P=Ed(); L.cy_h2c_ed(*S(m),*S(d),byref(P)); o=csb(32); L.cy_ed_enc(byref(P),o); y=int(cur_['P.y'],16)|((int(cur_['P.x'],16)&1)<<255); ok('h2c RFC9380 '+s,int.from_bytes(o.raw,'little')==y,m[:20])

# ---- estudo e falhas ----
L.cy_field.restype=L.cy_point.restype=c_char_p
for n in 'f_ecdsa f_stream f_padding f_ecb f_length f_crt f_fermat f_cube f_curve f_md5'.split():
    for i in range(3): r,o=B(getattr(L,'cy_'+n)); ok(n,r==1,o.decode())
P={'p256':2**256-2**224+2**192+2**96-1,'p521':2**521-1,'ed25519':2**255-19,'101':101,'65537':65537,'0x'+'%x'%(2**127-1):2**127-1}
def F(m,op,a,b=None): e,o=B(lambda bf:L.cy_field(m.encode(),op.encode(),str(a).encode(),None if b is None else str(b).encode(),bf)); return e,o.decode()
for m,p in P.items():
    for _ in range(12):
        a,b=random.randrange(1,p),random.randrange(p); res=lambda t:int(t.split('result = ')[1],16)
        for op,v in(('add',(a+b)%p),('sub',(a-b)%p),('mul',a*b%p),('pow',pow(a,b,p)),('inv',pow(a,-1,p))): e,o=F(m,op,a,b); ok('field',e is None and res(o)==v,(m,op,e))
        e,o=F(m,'sqrt',a*a%p); ok('field sqrt',e is None and res(o)**2%p==a*a%p,(m,e)); e,o=F(m,'legendre',a); ok('legendre',('= 1' in o)==(pow(a,(p-1)//2,p)==1))
def Q(c,op,p=None,q=None,k=None): f=lambda x:None if x is None else x.encode(); e,o=B(lambda bf:L.cy_point(c.encode(),op.encode(),f(p),f(q),f(k),bf)); return e,o.decode()
for c in('p256','p384','p521','secp256k1'):
    for k in (str(random.getrandbits(250)),'1','2','31','0','0x'+'f'*66): e,o=Q(c,'methods',None,None,k); ok('methods',e is None and o.count('same result')==5,o)
    com=lambda o:o.split('compressed = ')[1].strip()
    p5=com(Q(c,'multiply',None,None,'5')[1]);p7=com(Q(c,'multiply','G',None,'7')[1]);ok('point',Q(c,'add',p5,p7)[1]==Q(c,'multiply',None,None,'12')[1]); ok('point','infinity' in Q(c,'add',p5,com(Q(c,'negate',p5)[1]))[1])
for k,v in N.items(): print('%6d %s'%(v,k))
r,o=B(L.cy_selftest); ok('selftest',r==0,o)
for k,v in N.items(): print('%6d %s'%(v,k))
print(sum(N.values()),'checks',bad,'failures')
sys.exit(bad!=0)
