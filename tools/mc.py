import sys,re,pefile,capstone
pe=pefile.PE(sys.argv[1],fast_load=True); img=pe.get_memory_mapped_image(); B=0x10000000
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
def start(x):
    while not (img[x-1]==0xCC and img[x-2]==0xCC): x-=1
    return x
def dump(s,n,title):
    print('\n==',title,hex(B+s),img[s:s+40].hex(' '))
    for i,ins in enumerate(md.disasm(img[s:s+9000],B+s)):
        if i<n or ins.mnemonic.startswith('ret'): print(f'{ins.address:x} {ins.mnemonic} {ins.op_str}')
        if ins.mnemonic=='int3' : break
text=img[0x1000:0xD7A000]
def callers(t): return [0x1000+m.start() for m in re.finditer(b'\xe8',text) if 0x1000+m.start()+5+int.from_bytes(img[0x1001+m.start():0x1005+m.start()],'little',signed=True)==t]
if __name__=='__main__':
    for a in sys.argv[2:]:
        n,t=a.split(':'); dump(int(n,16)-B if int(n,16)>=B else int(n,16),int(t),n)
