#!/usr/bin/env python3
# Minimal ISO9660 (8.3 names) builder using fixed-size buffers only (no slice
# assignment that could resize). Sector size 2048. Root-dir only.
import struct, time
SS=2048
def ble32(v): return struct.pack('<I',v)+struct.pack('>I',v)   # 8 bytes
def ble16(v): return struct.pack('<H',v)+struct.pack('>H',v)   # 4 bytes
def dt7():
    t=time.gmtime(); return struct.pack('<BBBBBBb',t.tm_year-1900,t.tm_mon,t.tm_mday,t.tm_hour,t.tm_min,t.tm_sec,0)
def dt17():
    t=time.gmtime(); return ('%04d%02d%02d%02d%02d%02d00'%(t.tm_year,t.tm_mon,t.tm_mday,t.tm_hour,t.tm_min,t.tm_sec)).encode()+b'\x00'
def dirrec(name, extent, length, is_dir):
    flags = 0x02 if is_dir else 0x00
    nlen=len(name); rec_len=33+nlen
    if rec_len%2: rec_len+=1
    r=bytearray(rec_len)
    r[0]=rec_len; r[1]=0
    r[2:10]=ble32(extent); r[10:18]=ble32(length)
    r[18:25]=dt7(); r[25]=flags; r[26]=0; r[27]=0
    r[28:32]=ble16(1); r[32]=nlen; r[33:33+nlen]=name
    return bytes(r)

def build(files, out):
    root_extent=20; data_start=21
    entries=[]; ext=data_start
    for nm,pth in files:
        data=open(pth,'rb').read(); ns=(len(data)+SS-1)//SS
        entries.append((nm.encode(), ext, len(data), data, ns)); ext+=ns
    total=ext
    img=bytearray(SS*total)
    def putsec(sec, data):               # write <=SS bytes into a sector, no resize
        assert len(data)<=SS
        img[sec*SS:sec*SS+len(data)]=data
    # root directory
    rd=bytearray()
    rd+=dirrec(b'\x00',root_extent,SS,True)
    rd+=dirrec(b'\x01',root_extent,SS,True)
    for nm,e,ln,data,ns in entries:
        rd+=dirrec(nm+b';1',e,ln,False)
    assert len(rd)<=SS, "root dir too big for one sector"
    putsec(root_extent, rd)
    # path tables (root only)
    lpt=bytearray(); lpt+=bytes([1,0]); lpt+=struct.pack('<I',root_extent); lpt+=struct.pack('<H',1); lpt+=b'\x00\x00'
    mpt=bytearray(); mpt+=bytes([1,0]); mpt+=struct.pack('>I',root_extent); mpt+=struct.pack('>H',1); mpt+=b'\x00\x00'
    putsec(18, lpt); putsec(19, mpt)
    # PVD (fixed 2048)
    pvd=bytearray(SS)
    pvd[0]=1; pvd[1:6]=b'CD001'; pvd[6]=1
    pvd[8:40]=b' '*32
    pvd[40:72]=b'VWIFI'.ljust(32)
    pvd[80:88]=ble32(total)
    pvd[120:124]=ble16(1)                # vol set size
    pvd[124:128]=ble16(1)                # vol seq number
    pvd[128:132]=ble16(SS)               # logical block size
    pvd[132:140]=ble32(len(lpt))         # path table size
    struct.pack_into('<I',pvd,140,18)    # L path table loc
    struct.pack_into('<I',pvd,144,0)
    struct.pack_into('>I',pvd,148,19)    # M path table loc
    struct.pack_into('>I',pvd,152,0)
    pvd[156:190]=dirrec(b'\x00',root_extent,SS,True)
    pvd[190:318]=b' '*128                 # vol set id
    pvd[318:446]=b'VWIFI LAB'.ljust(128)  # publisher
    pvd[446:574]=b' '*128
    pvd[574:702]=b' '*128
    pvd[813:830]=dt17(); pvd[830:847]=dt17(); pvd[847:864]=dt17(); pvd[864:881]=dt17()
    pvd[881]=1
    putsec(16, pvd)
    # terminator
    term=bytearray(SS); term[0]=0xFF; term[1:6]=b'CD001'; term[6]=1
    putsec(17, term)
    # file data (may span multiple sectors -> write directly)
    for nm,e,ln,data,ns in entries:
        img[e*SS:e*SS+len(data)]=data
    assert len(img)==SS*total, "img resized!"
    open(out,'wb').write(img)
    print("wrote %s: %d sectors, %d bytes"%(out,total,len(img)))

if __name__=='__main__':
    base='/home/claude/project/qemu/virtual-wifi/iso'
    files=[('INSVW.BAT',base+'/INSVW.BAT'),('INSVWIFI.EXE',base+'/INSVWIFI.EXE'),
           ('VWIFI.SYS',base+'/VWIFI.SYS'),('VWIFI.INF',base+'/VWIFI.INF'),
           ('PROBE.BAT',base+'/PROBE.BAT'),('WLANAPI.DLL',base+'/WLANAPI.DLL'),
           ('WLANPROB.EXE',base+'/WLANPROB.EXE')]
    build(files,'/home/claude/project/qemu/virtual-wifi/vwifi2new.iso')
