import sys,os; sys.path.insert(0,os.path.join(os.path.dirname(__file__),'../../tools'))
from pe import PE; import mkfwddll
ns=PE('../../work/ref/xp/netshell.dll')
named=[n for d,n,h,dl in ns.imports() if d.lower()=='shell32.dll' and n]
ords=sorted(set(h for d,n,h,dl in ns.imports() if d.lower()=='shell32.dll' and not n))
e=[{"ordinal":o,"forward":"shell32.#%d"%o} for o in ords if o not in (744,745)]
e+=[{"ordinal":o,"stub_cleanup":0} for o in (744,745) if o in ords]
e+=[{"name":n,"forward":"shell32.%s"%n} for n in named]
mkfwddll.build('shc.dll','shc.dll',e)
mkfwddll.build('crx.dll','crx.dll',[{"name":"CredUIPromptForCredentialsW","stub_cleanup":40}])
mkfwddll.build('d3x.dll','d3x.dll',[{"name":"Dot3OpenHandle","stub_cleanup":16},{"name":"Dot3GetInterfaceState","stub_cleanup":16},{"name":"Dot3CloseHandle","stub_cleanup":8}])
mkfwddll.build('d3dx.dll','d3dx.dll',[{"name":"Dot3ACCanShowBalloon","stub_cleanup":24},{"name":"Dot3ACOnBalloonClick","stub_cleanup":12}])
mkfwddll.build('iphx.dll','iphx.dll',[{"name":"GetAdaptersInfo","forward":"iphlpapi.GetAdaptersInfo"},{"name":"FlushIpNetTable","forward":"iphlpapi.FlushIpNetTable"},{"name":"NotifyAddrChange","forward":"iphlpapi.NotifyAddrChange"},{"name":"GetAdaptersAddresses","stub_cleanup":20}])
print("netshell shims built")
