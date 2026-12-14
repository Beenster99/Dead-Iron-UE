# niagara_stack.py System Module out.txt name:kind=value ...   value: User.X (linked) or numbers a,b
import sys,struct
from niagara_graph import T
def func(sysn,mod,inputs,c='NiagaraClipboardContent_0',f='NiagaraClipboardFunction_0'):
    e=lambda cl,p:'ExportPath="/Script/NiagaraEditor.%s\'/Engine/Transient.%s:%s\'"'%(cl,c,p)
    A=['   Begin Object Class=/Script/NiagaraEditor.NiagaraClipboardFunction Name="%s" %s'%(f,e('NiagaraClipboardFunction',f))];B=['   Begin Object Name="%s" %s'%(f,e('NiagaraClipboardFunction',f))];R=[]
    for i,(n,k,v) in enumerate(inputs):
        o='NiagaraClipboardFunctionInput_%d'%i; x=e('NiagaraClipboardFunctionInput',f+'.'+o)
        A+=['      Begin Object Class=/Script/NiagaraEditor.NiagaraClipboardFunctionInput Name="%s" %s'%(o,x),'      End Object']
        B+=['      Begin Object Name="%s" %s'%(o,x),'         InputName="%s"'%n,'         InputType=(ClassStructOrEnum="/Script/CoreUObject.ScriptStruct\'%s\'",UnderlyingType=2)'%T[k][1]]
        if v[0].isalpha(): B+=['         ValueMode=Linked','         Linked=(Name="%s"%s)'%(v,'' if k=='float4' else ',TypeDefHandle=(RegisteredTypeIndex=%d)'%T[k][0])]
        else:
            nums=v.split(','); b=b''.join(struct.pack('<i' if k=='int' else '<f',(int if k=='int' else float)(q)) for q in nums)
            assert len(b)==T[k][2],(n,v)
            B+=['         Local(%d)=%d'%(j,q) for j,q in enumerate(b)]
        B.append('      End Object'); R.append('      Inputs(%d)="/Script/NiagaraEditor.NiagaraClipboardFunctionInput\'%s\'"'%(i,o))
    A.append('   End Object'); B+=['      FunctionName="%s"'%mod,'      Script="/Game/Authored/Niagara/Workshop/%s.%s:%s"'%(sysn,sysn,mod)]+R+['   End Object']
    return '\r\n'.join(['Begin Object Class=/Script/NiagaraEditor.NiagaraClipboardContent Name="%s" ExportPath="/Script/NiagaraEditor.NiagaraClipboardContent\'/Engine/Transient.%s\'"'%(c,c)]+A+B+['   Functions(0)="/Script/NiagaraEditor.NiagaraClipboardFunction\'%s\'"'%f,'End Object',''])
if __name__=='__main__':
    I=[]
    for a in sys.argv[4:]:
        l,v=a.split('=',1); n,k=l.split(':'); I.append((n,k,v))
    open(sys.argv[3],'w',encoding='utf-8',newline='').write(func(sys.argv[1],sys.argv[2],I)); print(sys.argv[2],I)
