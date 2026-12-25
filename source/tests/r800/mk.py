# mk.py <batch.json> : the batch as memory (.bin, .args) for the harness, and a Tcl script for openMSX.
import json,sys
d=json.load(open(sys.argv[1])); base=sys.argv[1][:-5]
m=bytearray(65536)
for k,v in d['mem'].items(): m[int(k)]=v
open(base+'.bin','wb').write(m)
open(base+'.args','w').write(' '.join('%x:%x'%(t['start'],t['end']) for t in d['tests']))
L=['set throttle off','set ::times {}','after time 20 {']
for k,v in sorted(d['mem'].items(),key=lambda x:int(x[0])): L.append('  poke %d %d'%(int(k),v))
for t in d['tests']:
    L.append('  debug set_bp %d {} {lappend ::times [list %d [machine_info time]]}'%(t['start'],t['start']))
    L.append('  debug set_bp %d {} {lappend ::times [list %d [machine_info time]]}'%(t['end'],t['end']))
L.append('  type "DEFUSR=&H9E00:A=USR(0)\\r"')
L.append('}')
L.append('after time 28 { foreach x $::times { puts stderr "T [lindex $x 0] [lindex $x 1]" } ; exit }')
open(base+'.tcl','w').write('\n'.join(L)+'\n')
