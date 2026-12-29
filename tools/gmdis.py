"""GML bytecode 17 disassembler. usage: gmdis.py data.win outfile"""
import sys
from gmdata import Data
OPS={7:'conv',8:'mul',9:'div',10:'rem',11:'mod',12:'add',13:'sub',14:'and',15:'or',16:'xor',17:'neg',18:'not',19:'shl',20:'shr',
21:'cmp',0x45:'pop',0x84:'pushi',0x86:'dup',0x99:'callv',0x9c:'ret',0x9d:'exit',0x9e:'popz',0xb6:'b',0xb7:'bt',0xb8:'bf',0xba:'pushenv',
0xbb:'popenv',0xc0:'push',0xc1:'pushloc',0xc2:'pushglb',0xc3:'pushbltn',0xd9:'call',0xff:'break'}
T={0:'d',1:'f',2:'i',3:'l',4:'b',5:'v',6:'s',15:'e'}
CMP=[None,'<','<=','==','!=','>=','>']
BRK={-1:'chkindex',-2:'pushaf',-3:'popaf',-4:'pushac',-5:'setowner',-6:'isstaticok',-7:'setstatic',-8:'savearef',-9:'restorearef',-10:'chknullish',-11:'pushref'}
def resolve(g):
    """address of instruction -> variable index / function index"""
    vr={};fr={}
    for i,v in enumerate(g.variables()):
        a=v['first']
        for _ in range(v['occ']):
            vr[a]=i
            a+=g.u32(a+4)&0x07ffffff
    for i,f in enumerate(g.functions()):
        a=f['first']-4
        for _ in range(f['occ']):
            fr[a]=i
            a+=g.u32(a+4)&0x07ffffff
    return vr,fr
def decode(g,start,end,vr,fr):
    q=start
    while q<end:
        w=g.u32(q);op=w>>24;t1=(w>>16)&15;t2=(w>>20)&15;lo=w&0xffff
        slo=lo-65536 if lo&0x8000 else lo
        ins=dict(a=q,op=op,t1=t1,t2=t2,lo=slo,n=4)
        if op in(0xc0,0xc1,0xc2,0xc3):
            if t1==15: ins['imm']=slo
            elif t1==5: ins['var']=vr[q];ins['ref']=(g.u32(q+4)>>24)&0xf8;ins['n']=8
            elif t1==0:
                import struct;ins['imm']=struct.unpack_from('<d',g.d,q+4)[0];ins['n']=12
            elif t1==1: ins['imm']=g.f32(q+4);ins['n']=8
            elif t1==3:
                import struct;ins['imm']=struct.unpack_from('<q',g.d,q+4)[0];ins['n']=12
            elif t1==6: ins['str']=g.u32(q+4);ins['n']=8
            else:
                ins['n']=8
                if q in fr: ins['func']=fr[q]
                else: ins['imm']=g.i32(q+4)
        elif op==0x84: ins['imm']=slo
        elif op==0x45:
            if t1!=15: ins['var']=vr[q];ins['ref']=(g.u32(q+4)>>24)&0xf8;ins['n']=8
        elif op==0xd9: ins['func']=fr[q];ins['n']=8
        elif op in(0xb6,0xb7,0xb8,0xba,0xbb):
            if op==0xbb and (w&0xffffff)==0xf00000: ins['drop']=1
            else:
                o=w&0x7fffff
                if o&0x400000:o-=0x800000
                ins['to']=q+4*o
        elif op==0xff and t1==2:
            ins['n']=8;ins['imm']=g.i32(q+4)
            if q in fr: ins['func']=fr[q]
        yield ins
        q+=ins['n']
def fmt(g,i,V,F,ST,base):
    op=i['op'];s=OPS.get(op,hex(op))
    if op==0xff: return 'break.%s %s'%(T[i['t1']],BRK.get(i['lo'],i['lo']))
    s+='.'+T.get(i['t1'],'?')
    if op in(7,8,9,10,11,12,13,14,15,16,19,20,21,0x45): s+='.'+T.get(i['t2'],'?')
    if op==21: s+=' '+CMP[(i['lo']>>8)&0xff]
    if op in(0x86,0x99): s+=' %d (0x%x)'%(i['lo']&0xff,i['lo']&0xffff)
    if op==0x45 and i['t1']==15: s+=' swap %d'%i['lo']
    if 'var' in i:
        r={0:'[array]',0x80:'[stacktop]',0xa0:'',0xe0:'[inst]',0x10:'[pushaf]',0x90:'[popaf]'}.get(i['ref'],hex(i['ref']))
        v=V[i['var']];s+=' %s%d.%s'%(r,i['lo'],v['name'])
        if v['id']==-6:s+='$'
    if 'str' in i:s+=' '+repr(ST[i['str']].decode('utf8','replace'))
    if 'imm' in i:s+=' '+repr(i['imm'])
    if 'func' in i:s+=' %s'%F[i['func']]['name']+('(%d)'%i['lo'] if op==0xd9 else '')
    if 'to' in i:s+=' L%d'%((i['to']-base)//4)
    if 'drop' in i:s+=' <drop>'
    return s
if __name__=='__main__':
    g=Data(sys.argv[1]);V=g.variables();F=g.functions();ST=g.strings();vr,fr=resolve(g)
    with open(sys.argv[2],'w',encoding='utf8') as f:
        for n,c in enumerate(g.code()):
            f.write('\n### %d %s len=%d locals=%d args=%d off=%d\n'%(n,c['name'],c['len'],c['locals'],c['args'],c['off']))
            if c['off']: continue
            for i in decode(g,c['start'],c['start']+c['len'],vr,fr):
                f.write('%5d  %s\n'%((i['a']-c['start'])//4,fmt(g,i,V,F,ST,c['start'])))
