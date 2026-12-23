#!/usr/bin/env python3
"""Exercise the packaged editor and game in isolated, hidden Metal windows."""
import argparse, os, plistlib, re, shutil, subprocess, struct, tempfile
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("bundle", type=Path)
parser.add_argument("media", type=Path)
parser.add_argument("--arch", choices=("arm64", "x86_64"), help="Force the architecture used for runtime checks")
parser.add_argument("--smoke", action="store_true", help="Check game/editor launch, editor settings and classic controls")
args=parser.parse_args()
if not __debug__:
    parser.error("Run tests with Python assertions enabled")
prefix=["/usr/bin/arch", "-"+args.arch] if args.arch else []
intel_test=args.arch=="x86_64"
bundle=args.bundle.resolve()/'Contents'
game=bundle/'MacOS/A-Train III'
editor=bundle/'MacOS/A-Train Construction Set'
out=Path(tempfile.mkdtemp(prefix='atrain-metal-'))
original=out/'media/GameData/work/atcs/Examples/Example_1.atrain'
print(out,flush=True)
env={k:v for k,v in os.environ.items() if not k.startswith(('MR','ATRAIN_'))}
env.update(ATRAIN_DATA_ROOT=str(out/'media'),MTL_HUD_ENABLED='1', SDL_AUDIODRIVER='dummy', SDL_RENDER_DRIVER='metal',
           MR_TEST_HIDDEN_WINDOW='1', SDL_VIDEO_MAC_ACTIVATE_WHEN_SHOWN='0',
           MRFILE='1', MR_VIEW_TRACE='1', MR_DISPLAY_PREFS_PATH=str(out/'display.plist'))
with (out/'display.plist').open('wb') as file:
    plistlib.dump(dict(Width=1920,Height=1080,Zoom=1,SmoothZoom=False,Fullscreen=False,
                       German=True,ToolbarX=33,ToolbarY=0,GameSpeed=0,SmoothTrains=False,ModernHouses=True),file)
with (out/'editor-display.plist').open('wb') as file:
    plistlib.dump(dict(Width=960,Height=720,Zoom=1,SmoothZoom=False,Fullscreen=False,
                       Language=0,ToolbarX=0,ToolbarY=-1,GameSpeed=0,SmoothTrains=False,ModernHouses=False),file)
subprocess.run([*prefix,game,'--import',args.media.resolve()],env=env,check=True)
def run(app,name,seconds,**actions):
    # Give the Intel slice more time, including when both this Python
    # interpreter and the game run through Rosetta.
    seconds=seconds*2+4 if intel_test else seconds
    settings=env.copy()
    if app==editor:
        settings['MR_DISPLAY_PREFS_PATH']=str(out/'editor-display.plist')
    if app==game:
        settings.update(MR_RESOLUTION='1920x1080',MR_BUTTONCLICK='960,540,100',
                        MR_MODALCLICK='990,505,50;939,625,150')
    settings.update(MR_PREFS_PATH=str(out/(app.name+'.prefs')), MR_TEST_QUIT_AFTER=str(seconds),
                    MR_RENDER_SHOT=str(out/(name+'.ppm')),**actions)
    log=out/(name+'.log')
    with log.open('wb') as file:
        subprocess.run([*prefix,app,"--play"],env=settings,cwd=out,stdout=file,stderr=subprocess.STDOUT,
                       timeout=seconds+45,check=True)
    data=log.read_text(errors='replace')
    assert 'Native renderer: metal' in data and 'unimplemented' not in data and 'm68k:' not in data, log
    if app==game:
        assert '[view] title=A-Train III' in data
        assert all(line=='[view] title=A-Train III' for line in data.splitlines()
                   if line.startswith('[view] title=') and not (name=='launch' and line.startswith('[view] title=A-Train Construction Set ')))
    return data

def check_launch():
    log=run(game,'launch',12 if intel_test else 6,
            MR_ZOOM='4' if intel_test else '1',
            MRCLICK='52,10,8' if intel_test else '52,10,26',MR_MENU_PICK='80,86',
            MR_EDITOR_SHOT=str(out/'editor.ppm'),MR_TEST_PAUSED_RESOLUTION='0')
    assert log.count('[editor] launched pid=')==1 and "OpenRF 'Example_7'" in log
    assert '[pause] active=1' in log and '[pause] Construction Set opened' in log
    assert '[pause] active=0' not in log
    assert (out/'editor.ppm').is_file()
    # Check the real SDL window size, not only the requested/saved settings.
    resized=re.search(r"\[display\] applied=(\d+x\d+) actual=(\d+x\d+) paused=1",log)
    assert resized and resized[1]==resized[2] and resized[2]!="1920x1080",log[-2000:]
    w,h=map(int,resized[2].split("x"))
    settings=plistlib.loads((out/'display.plist').read_bytes())
    assert (settings['Width'],settings['Height'])==(w,h)
    print('Game menu, automatic pause, real paused window resize and editor launch OK',flush=True)

def check_editor_menu():
    # Exercise View in the game window instead of the native macOS menu bar.
    # The editor omits the two music rows, so Resolution and Language are last.
    prefs=out/'editor-display.plist'
    prefs.write_bytes(plistlib.dumps(dict(Width=960,Height=720,Language=0,
                                          Zoom=2,ModernHouses=True)))
    log=run(editor,'view-resolution',5,MR_LANGUAGE='en',MR_RESOLUTION='960x720',
            MRCLICK='310,10,35',MR_VIEW_PICK='310,162',MR_TEST_VIEW_CHOICE='13')
    assert '[view] menu resolution index=13' in log
    display=plistlib.loads(prefs.read_bytes())
    assert (display['Width'],display['Height'])==(1920,1080)
    log=run(editor,'view-language',5,MR_LANGUAGE='en',MR_RESOLUTION='960x720',
            MRCLICK='310,10,35',MR_VIEW_PICK='310,181',MR_TEST_VIEW_CHOICE='8')
    assert '[view] menu language index=8' in log
    assert plistlib.loads(prefs.read_bytes())['Language']==8
    print('In-window resolution and language menus OK',flush=True)

def check_classic_controls():
    display_path=out/'display.plist'
    display=plistlib.loads(display_path.read_bytes())
    zoom=4 if intel_test else 2
    display.update(Language=0,Zoom=zoom,ModernHouses=False,GameSpeed=4)
    display_path.write_bytes(plistlib.dumps(display))
    log=run(game,'classic-controls',8 if intel_test else 6,MR_LANGUAGE='en',MR_MODERN_HOUSES='0',
            MR_TEST_TOOLS='+]-[',MR_SPEED_TRACE='1')
    assert f'[toolbar] zoom delta=1 level={zoom+1}' in log
    assert f'[toolbar] zoom delta=-1 level={zoom}' in log
    display=plistlib.loads(display_path.read_bytes())
    assert display['Zoom']==zoom and display['GameSpeed']==4 and not display['ModernHouses']
    print('Classic zoom and speed controls OK',flush=True)

if args.smoke:
    check_launch()
    check_editor_menu()
    check_classic_controls()
    shutil.rmtree(out)
    raise SystemExit(0)

def tiles(path):
    raw=path.read_bytes()
    base,table=struct.unpack_from('>II',raw)
    types=table+struct.unpack_from('>H',raw,table+24)[0]
    for i in range(1+struct.unpack_from('>H',raw,types)[0]):
        kind,_,offset=struct.unpack_from('>4sHH',raw,types+2+8*i)
        if kind==b'MPms':
            start=base+(struct.unpack_from('>I',raw,types+offset+4)[0]&0xffffff)
            assert struct.unpack_from('>I',raw,start)[0]==14336
            return struct.unpack_from('>7168H',raw,start+4)
    raise RuntimeError('No tile data')

check_launch()
for i in range(1,7):
    log=run(editor,f'example{i}',2,MRCLICK='228,10,22',MR_MENU_PICK=f'238,{10+19*i}',
            MR_TEST_TRACK_CURSOR='!362,408,250')
    assert f"OpenRF 'Example_{i}'" in log
print('All six editor templates OK',flush=True)
blank=original.with_name('Example_7.atrain')
assert set(tiles(blank))<={0,1}
log=run(editor,'blank',2,MR_MODERN_HOUSES='1')
assert "OpenRF 'Example_7'" in log
log=run(editor,'blank-menu',4,MR_MODERN_HOUSES='1',MR_LANGUAGE='de',
        MRCLICK='338,10,40',MR_MENU_PICK='347,143',MR_TEST_TRACK_CURSOR='!486,430,480')
assert log.count("OpenRF 'Example_7'")==2
print('Modern blank map and save dialog OK',flush=True)
saved=out/'Test.atrain'
log=run(editor,'paint',5,MR_OPEN_PATH=str(original),MR_MODERN_HOUSES='1',MR_LANGUAGE='en',MRCLICK='22,222,20',
        MR_TEST_TRACK_CURSOR='!215,200,300;!630,620,450;!648,630,450;!48,10,500',
        MR_MENU_PICK='80,47',MR_AUDIO_CAPTURE=str(out/'paint.pcm'),MR_SAVE_PATH=str(saved))
assert 'Saved resource fork' in log and (out/'paint.pcm').stat().st_size>0
changed=[(i,x,y) for i,(x,y) in enumerate(zip(tiles(original),tiles(saved))) if x!=y]
water=[(i,x,y) for i,x,y in changed if y==52]
assert water==[(5272,105,52),(5336,1,52)], water[:10]
print('Paint, sampled sound and saved water tiles OK',flush=True)
log=run(editor,'reopened',2,MR_OPEN_PATH=str(saved),MRCLICK='22,248,20')
assert "OpenRF 'Test.atrain'" in log
log=run(game,'loaded',6,MR_OPEN_PATH=str(saved),MRCLICK='52,10,22',MR_MENU_PICK='80,47',
        MR_TEST_TRACK_CURSOR='!960,646,600')
assert "OpenRF 'Test.atrain'" in log
log=run(editor,'language',3,MR_TEST_NATIVE_VIEW_ACTION='8',MR_MODERN_HOUSES='1')
with (out/'editor-display.plist').open('rb') as file:
    display=plistlib.load(file)
assert display['Language']==1 and display['ModernHouses']
log=run(editor,'resolution',3,MR_TEST_NATIVE_VIEW_ACTION='1013')
with (out/'editor-display.plist').open('rb') as file:
    display=plistlib.load(file)
assert (display['Width'],display['Height'])==(1920,1080) and display['Language']==1
log=run(editor,'original',3,MR_TEST_NATIVE_VIEW_ACTION='10')
with (out/'editor-display.plist').open('rb') as file:
    display=plistlib.load(file)
assert not display['ModernHouses'] and display['Language']==1
print('Language, native resolution and graphics settings persist independently',flush=True)
# Switch from Lake to Island in the enlarged panel. Check the actual
# painted tile in the saved map as well as the visible brush selection.
pl=out/'editor-display.plist'
prefs=plistlib.loads(pl.read_bytes())
prefs.update(Width=960,Height=720,PanelScale=140,ToolbarScale=100,Zoom=1,
             ToolbarX=0,ToolbarY=-1,Language=0,ModernHouses=True)
pl.write_bytes(plistlib.dumps(prefs))
island=out/'Island.atrain'
log=run(editor,'island',5,MR_OPEN_PATH=str(original),MR_MODERN_HOUSES='1',MR_LANGUAGE='en',MR_TEST_TOOLS='t',
        MR_TEST_TRACK_CURSOR='!274,321,320;!274,232,400;!391,607,500;!48,10,600',
        MR_MENU_PICK='80,47',MR_SAVE_PATH=str(island))
assert tiles(original)[5136]==52 and tiles(island)[5136] in (0,1)
print('Island brush at 140% converts water to land OK',flush=True)
subprocess.run(['codesign','--verify','--deep','--strict',bundle.parent],check=True)
print('Reload in the Construction Set and game, bundle signature OK')
# Language selection must work while there is no game window yet.
for language, title in enumerate(('ファイル', '文件', 'Bestand', 'Αρχείο', 'File'),4):
    for app, prefs in ((game, 'display.plist'),(editor, 'editor-display.plist')):
        log=run(app,f'{app.name}-lang{language}',3,MR_TEST_NATIVE_VIEW_ACTION=str(16+language),
                MR_TTF_TRACE='1',MR_MODERN_HOUSES='1')
        assert f'[language] selected={language} game=0' in log, log[:1500]
        assert plistlib.loads((out/prefs).read_bytes())['Language']==language
        assert f'[info-ttf] {title} ' in log, log[-1400:]
print('Five startup languages in game and editor OK')
check_editor_menu()
check_classic_controls()
# This temporary tree includes original data and uncompressed screenshots.
# Keep diagnostics on failure, clean up a successful run.
shutil.rmtree(out)
