import sys,struct,pefile,capstone
R=sys.argv[1]; dll=sys.argv[2]
b=open(R+'/tools/FCSE/assets/address_table.bin','rb').read()
magic,fmt,codec,n,plen,miss=struct.unpack_from('<IHHIII',b,0)
p=84
def vi():
    global p
    v=s=0
    while 1:
        c=b[p];p+=1
        v|=(c&127)<<s
        if c<128:return v
        s+=7
uz=lambda v:(v>>1)^-(v&1)
import re as _r
src=open(R+'/tools/FCSE/src/engine/address_library.cpp').read()
ref=0;slide=0;U2R={}
for i in range(n):
    ref+=uz(vi()); r=vi()
    if r==0: U2R[ref]=0; continue
    slide+=uz(r-1); U2R[ref]=ref+slide
pe=pefile.PE(dll,fast_load=True); img=pe.get_memory_mapped_image()
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
print('sanity CXGame::Update ->',hex(U2R[0x65AEA0]),'expect 0x64d180')
for a in sys.argv[3:]:
    name,rva,cnt=a.split(':'); rva=int(rva,16); g=U2R.get(rva)
    print(f'\n== {name} steam {rva:#x} -> gog {g and hex(g)}')
    if not g: continue
    k=0
    for ins in md.disasm(img[g:g+6000],0x10000000+g):
        k+=1
        if k<=int(cnt) or ins.mnemonic.startswith('ret'): print(f'{ins.address:x} {ins.mnemonic} {ins.op_str}')
        if ins.mnemonic.startswith('ret') and k>=int(cnt): break
        if ins.mnemonic=='int3': break
