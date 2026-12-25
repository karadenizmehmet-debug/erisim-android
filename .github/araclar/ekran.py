"""Geçici: emülatörde ekran görüntüsü alır (yayından önce kaldırılır)."""
import subprocess as s, sys, time, re, os, xml.etree.ElementTree as T
os.makedirs('ekran',exist_ok=True)
def adb(*a,**k): return s.run(['adb',*a],capture_output=True,timeout=120,**k).stdout
def sh(c): return adb('shell',c).decode(errors='ignore')
def cek(ad):
    if bul("isn't responding"):
        w=bul('Wait'); w and sh(f'input tap {w[0]} {w[1]}')
    time.sleep(1.5); open(f'ekran/{ad}.png','wb').write(adb('exec-out','screencap','-p'))
def agac():
    for _ in range(4):
        sh('uiautomator dump /sdcard/u.xml'); x=adb('exec-out','cat','/sdcard/u.xml')
        try: return T.fromstring(x)
        except Exception: time.sleep(1)
    return None
def bul(m):
    a=agac()
    if a is None: return None
    for n in a.iter('node'):
        if m in (n.get('text') or '') or m in (n.get('content-desc') or ''):
            b=list(map(int,re.findall(r'\d+',n.get('bounds')))); return (b[0]+b[2])//2,(b[1]+b[3])//2
def tik(m):
    if bul("isn't responding"):
        w=bul('Wait'); w and sh(f'input tap {w[0]} {w[1]}'); time.sleep(3)
    k=bul(m); print('tik',m,k,flush=True)
    if k: sh(f'input tap {k[0]} {k[1]}')
    time.sleep(1.5); return bool(k)
def ac(b): print(sh(f'am start -W -n {b}')); time.sleep(6)
for h in sys.argv[1:]:
    k,_,v=h.partition('=')
    print('>>',h,flush=True)
    if k=='kur': print(s.run(['adb','install','-r','-g',v],capture_output=True,text=True))
    elif k=='ac': ac(v)
    elif k=='cek': cek(v)
    elif k=='tik': tik(v)
    elif k=='sh': print(sh(v))
    elif k=='bekle': time.sleep(float(v))
    elif k=='agac':
        a=agac(); open(f'ekran/{v}.txt','w').write('\n'.join(f"{n.get('bounds')} {n.get('text')} | {n.get('content-desc')} | f={n.get('focused')}" for n in (a.iter('node') if a is not None else []) if n.get('text') or n.get('content-desc') or n.get('focused')=='true'))
open('ekran/logcat.txt','w').write('\n'.join(l for l in sh('logcat -d').splitlines() if re.search(r'AndroidRuntime|FATAL|Guncelle',l))[-20000:])
