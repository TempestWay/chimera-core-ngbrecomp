from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import json, subprocess

def revision(d):
    return subprocess.check_output(['git','-C',d,'rev-parse','HEAD'],text=True).strip()

url='https://github.com/TempestWay/chimera-core-ngbrecomp'
version='0.3.0-alpha-'+revision('.')[:8]
buttons=['P1 '+s for s in 'Up Down Left Right A B X Y Black White Start Back LT RT'.split()]
controller='Xbox Controller'
config=dict(coreName='ngbrecomp',kind='game',systemId='NGB',
    systemNames={'NGB':'Ninja Gaiden Black (experimental)'},
    author='gamboozino (ngbrecomp), TempestWay (Chimera)',url=url,
    version=version,runsOn=['windows-x86_64','linux-x86_64'],romFile='rom',
    deterministic=False,memoryLayoutMiB=[128,4,60,4,768],
    video=dict(drawEveryFrame=True,width=960,height=540,vsyncNumerator=60,
               vsyncDenominator=1,getBgra='GetVideoBgra'),
    audio=dict(samplesPerFrame=800,channels=2,rate=48000,get='GetAudio'),
    input=dict(name=controller,buttons=buttons,axes=[dict(name='P1 '+name,min=-32767,max=32767,neutral=0,header=key) for name,key in zip(['Left Stick X','Left Stick Y','Right Stick X','Right Stick Y'],['LX','LY','RX','RY'])],
               mnemonics=dict(zip([s[3:] for s in buttons],'UDLRABXYkwSbl r'.replace(' ','')))),
    settings=[dict(name="renderer",display="renderer",type="enum",options=["vulkan-hw"],default="vulkan-hw")],firmware=[])
files={'waterbox.config':config,
       'build.json':dict(version=version,source=dict(commit=revision('.'),origin=url,dirty=False),
                         guestKit=dict(name='miniBox',commit=revision('kit')),
                         upstream=dict(name='ngbrecomp',pin=revision('upstream'))),
       'file_slots.json':dict(slots=[dict(id='disc',title='disc.title',min=1,max=1,
                                           formats=['iso'],help='disc.help'),
                dict(id='savedata',title='save.title',min=0,max=1,
                     formats=['ngbs'],help='save.help')]),
       'languages/en.json':dict(texts={'save.title':'Save Data (optional)',
          'save.help':'Select the ZIP exported by Chimera or the extracted 5443000D.ngbs before starting the project.',
          'renderer':'Renderer','disc.title':'Xbox ISO','disc.help':'Ninja Gaiden Black USA (5443000D). Experimental.'})}
stage=Path("build/stage")
import shutil
stage.mkdir(exist_ok=True)
shutil.copyfile("build/core.wbx",stage/"core.wbx")
for name,obj in files.items():
    (stage/name).parent.mkdir(exist_ok=True,parents=True)
    (stage/name).write_text(json.dumps(obj,indent=2))
subprocess.run(["python3","kit/source/guest/windows/add-windows.py",stage],check=True)
assert any(w["id"]=="kit.savedata" for w in json.loads((stage/"waterbox.config").read_text())["windows"])
with ZipFile('build/ngbrecomp.chimeraCore','w',ZIP_DEFLATED) as z:
    for file in stage.rglob("*"):
        if file.is_file(): z.write(file,file.relative_to(stage))
    z.writestr('LICENSES.md','\n\n'.join(Path(p).read_text() for p in
        ['upstream/LICENSE','upstream/THIRD_PARTY.md','kit/LICENSE','kit/NOTICE','/usr/share/doc/libxxhash-dev/copyright']))



