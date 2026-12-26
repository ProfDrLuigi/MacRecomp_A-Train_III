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
pack=Path(__file__).resolve().parents[2]/'work.zip'
subprocess.run([*prefix,game,'--install-work',pack],env=env,check=True)
subprocess.run([*prefix,game,'--import',args.media.resolve()],env=env,check=True)
def run(app,name,seconds,capture=True,**actions):
    # Give the Intel slice more time, including when both this Python
    # interpreter and the game run through Rosetta.
    seconds=seconds*2+4 if intel_test else seconds
    settings=env.copy()
    if app==editor:
        settings['MR_DISPLAY_PREFS_PATH']=str(out/'editor-display.plist')
    if app==game:
        # These waits count render passes, not milliseconds. Under Rosetta
        # the two startup dialogs alone can take longer than the test limit.
        settings.update(MR_RESOLUTION='1920x1080',
                        MR_BUTTONCLICK='960,540,16',
                        MR_MODALCLICK='990,505,8;939,625,24' if intel_test else '990,505,50;939,625,150')
    if 'MR_MODALCLICK' in actions:
        settings['MR_MODALCLICK']=actions.pop('MR_MODALCLICK')
    if capture:
        settings['MR_RENDER_SHOT']=str(out/(name+'.ppm'))
    settings.update(MR_PREFS_PATH=str(out/(app.name+'.prefs')), MR_TEST_QUIT_AFTER=str(seconds),**actions)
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

def check_intro_load():
    # Click the visible, scaled controls through SDL. Supply only the result
    # of the native file chooser to keep the test unattended.
    settings=dict(MR_MODALCLICK='',MR_DISPLAY_PREFS_PATH=str(out/'intro-load.plist'),
                  MR_LANGUAGE='de',MR_ZOOM='3')
    log=run(game,'intro-open',3,capture=False,MR_TEST_INTRO_CLICK='1020,640,400',
            MR_OPEN_PATH=str(original),**settings)
    assert log.count('[File] StandardFile selector 2 ')==1 and "OpenRF 'Example_1.atrain'" in log
    # Cancel the picker, retry with OK, cancel again, then back out of Load
    # and confirm the first scenario. The startup dialog must stay alive.
    log=run(game,'intro-retry',3,capture=False,MR_OPEN_PATH='',
            MR_TEST_INTRO_CLICK='1020,640,400;912,690,400;1120,690,400;912,690,400',**settings)
    assert len(re.findall(r'\[File\] StandardFile selector 2 .* -> cancelled',log))==2
    assert re.search(r'\[view\] window=.* zoom=3 ',log)
    # Explicitly leaving the chooser before loading used to exit with
    # status 71 during sound shutdown (PurgeMem).
    log=run(game,'intro-quit',2,capture=False,MR_TEST_INTRO_CLICK='1120,690,400',**settings)
    assert 'Returned from entry' in log and '[File] StandardFile' not in log
    print('Startup Load, cancel, retry, new scenario and quit OK',flush=True)

def check_station_preview():
    # The dock shortens the viewport. An outline projected twice misses
    # the fill by several tiles here. Verify both diagonal station sizes.
    prefs=out/'station-display.plist'
    for name,y in [('small',801),('large',874)]:
        prefs.write_bytes(plistlib.dumps(dict(Width=1920,Height=1080,Zoom=3,
            PanelScale=100,ToolbarScale=100,ModernHouses=True,ToolbarBottom=True,
            AutoHideMenu=True,ToolbarX=33,ToolbarY=0,GameSpeed=0,SmoothTrains=False,Language=1)))
        run(game,'preview-'+name,4,MR_DISPLAY_PREFS_PATH=str(prefs),MR_TEST_TOOLS='b',
            MR_TEST_DOZE='0,0',MR_LANGUAGE='de',MR_ZOOM='3',
            MR_TEST_TRACK_CURSOR=f'!211,{y},300;463,245,350')
        with (out/f'preview-{name}.ppm').open('rb') as shot:
            assert shot.readline().strip()==b'P6'
            w,h=map(int,shot.readline().split())
            assert shot.readline().strip()==b'255'
            rgb=shot.read()
        def yellow(col,row):
            i=3*(row*w+col)
            return rgb[i]>=250 and 218<=rgb[i+1]<=230 and 65<=rgb[i+2]<=80
        for x,y in [(1558,746),(1620,777),(1433,870),(1371,839)]:
            # Convert logical points to pixels on both Retina and 1x displays.
            assert any(yellow(col,row)
                       for row in range((y-4)*h//1080,(y+4)*h//1080)
                       for col in range((x-4)*w//1920,(x+4)*w//1920)),(name,x,y)
    print('Docked station preview corners for both sizes OK',flush=True)

def check_intro_skip(log, cursor):
    # The first click must take us directly to the scenario chooser (PICT 512).
    start=log.index('[intro] picture=257 seconds=8')
    chooser=log.index('[art] id=512 ')
    assert log.index('[cursor] '+cursor+' ') < start < chooser
    assert log[start:chooser].count('[intro] picture=')==1
    assert '[cursor] system\n' not in log[start:chooser]

def check_launch():
    log=run(game,'launch',12 if intel_test else 6,MR_INTRO_TRACE='1',MR_ART_TRACE='1',
            MR_ZOOM='4' if intel_test else '1',
            MRCLICK='52,10,8' if intel_test else '52,10,26',MR_MENU_PICK='80,86',
            MR_EDITOR_SHOT=str(out/'editor.ppm'),MR_TEST_PAUSED_RESOLUTION='0')
    check_intro_skip(log,'railway')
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

def check_preferences(modern):
    # Use the gear or the Options menu and real modal click targets at 140%.
    # The editor has no music control and uses different row positions.
    for app,item,language_y,tools_y,filename in (
        (editor,4,469,729,'editor-display.plist'),
        (game,2,515,739,'display.plist'),
    ):
        path=out/filename
        for button,action in ((1380,'discard'),(552,'apply')):
            initial=dict(Width=1920,Height=1080,PanelScale=140,ToolbarScale=100,
                         Zoom=2,Language=1,ModernHouses=modern,LotBoundaries=False,
                         ToolbarBottom=bool(app==game and modern and action=='discard'))
            path.write_bytes(plistlib.dumps(initial))
            name=f'{app.name}-{action}-{int(modern)}'
            # Change resolution, language, toolbar size and position, lot lines and graphics.
            graphic=1060 if modern else 1350
            # Property lines, dock, cursor, scrolling, then auto-hide (game only).
            controls=(556,624,691,761) if app==editor else (544,600,655,711,767)
            gear=app==game and modern
            launch=dict(MR_TEST_TOOLS='ULG') if gear else dict(
                MRCLICK='106,10,8' if intel_test else '106,10,26',MR_MENU_PICK=f'112,{10+19*item}')
            toggles=''.join(f'!522,{y},300;' for y in controls)
            # The first click on the disabled track must leave 60 FPS alone.
            # Then turn VSync off, select the maximum, and exercise OK or Cancel.
            frame_options='!1468,835,300;!522,835,300;!1468,835,300;'
            log=run(app,name,12,capture=False,MR_LANGUAGE='de',MR_MODERN_HOUSES=str(int(modern)),
                    **launch,MR_MENU_RENDER_TRACE='1',
                    MR_TEST_TRACK_CURSOR=f'!1214,{339 if app==editor else 405},410;!1460,{language_y},300;!1460,{tools_y},300;'
                                         f'{toggles}{frame_options}!{graphic},228,300;!{button},913,350')
            assert f'[menu] result 131/{item}' in log, log[-1200:]
            bar=[line for line in log.splitlines() if '[native-menu] bar' in line]
            assert bar and all(s not in line for s in ('Bearbeiten','Ansicht','text=*') for line in bar)
            assert b'bar text=\xf0 ' in (out/(name+'.log')).read_bytes()
            if gear:
                assert '[test-tools] G at' in log and 'Spiel-Optionen' not in log.split('[menu] result 131/2')[0]
            assert '[preferences] '+action in log, log[-1200:]
            display=plistlib.loads(path.read_bytes())
            applied=action=='apply'
            assert display['Language']==(2 if applied else 1), display
            assert display['ToolbarScale']==(105 if applied else 100), display
            assert display['LotBoundaries']==applied, display
            assert display['VSync']==(not applied),display
            assert display['FrameLimit']==(240 if applied else 60),display
            assert display.get('RailCursor',True)==(not applied),display
            if applied:
                assert '[cursor] railway' in log and '[cursor] system' in log
            if app==game:
                assert display.get('AutoHideMenu',True)==(not applied),display
            assert display.get('ToolbarBottom',False)==(initial['ToolbarBottom']!=applied),display
            assert display.get('EdgeScroll',False)==applied,display
            assert display['ModernHouses']==(not modern if applied else modern), display
            assert ((display['Width'],display['Height'])!=(1920,1080))==applied, display
    print('Game and editor menus, preferences apply and cancel OK, modern =',modern,flush=True)

def check_ski_advisor():
    # Exercise the actual TextEdit paragraph, including both encodings.
    titles=('Ski Resort Construction:', 'Skigebiet bauen', 'Construire une station de ski',
            'Construir una estación de esquí', 'スキー場の建設', '建造滑雪场', 'Een skigebied aanleggen',
            'Κατασκευή χιονοδρομικού κέντρου', 'Costruire una stazione sciistica')
    for lang,title in enumerate(titles):
        (out/'display.plist').write_bytes(plistlib.dumps(dict(
            Width=1920,Height=1080,Zoom=4,PanelScale=100,ToolbarScale=100,
            ModernHouses=True,ToolbarBottom=False,GameSpeed=0,Language=lang)))
        name=f'ski-{lang}'
        run(game,name,5,MR_TEST_TOOLS='f',MR_TEST_TRACK_CURSOR='!728,444,350',MR_TTF_TRACE='1')
        data=(out/(name+'.log')).read_bytes()
        assert ('[info-ttf] '+title+'\r').encode('utf-8' if lang>=4 else 'mac_roman') in data, name
        if lang:
            assert b'[info-ttf] Ski Resort Construction:' not in data, name
    print('Ski advisor rendered in all nine languages',flush=True)

def check_schedule_switch():
    # The fifth scenario has two real junctions. Changing the first
    # changes the break in the diagram without changing any label.
    (out/'display.plist').write_bytes(plistlib.dumps(dict(
        Width=1920,Height=1080,Zoom=4,PanelScale=100,ToolbarScale=100,
        ModernHouses=True,ToolbarBottom=False,GameSpeed=0,Language=1)))
    log=run(game,'schedule-switch',7,MR_TEST_TOOLS='d',MR_PANEL_TRACE='1',
            MR_MODALCLICK='990,577,8;939,625,24' if intel_test else '990,577,50;939,625,150',
            MR_TEST_TRACK_CURSOR='!705,485,300;!715,690,400;!715,715,450;!715,745,900')
    routes=[int(n) for n in re.findall(r'\[schedule\] route=(\d+)',log) if int(n)]
    assert len(set(routes))>=2, routes
    assert re.findall(r'\[schedule\] press=(\d+)',log)==['0','1','2'], log[-1200:]
    print('Switch diagram, route change, test run and end test OK',flush=True)

def check_zoom():
    # Cross multiple atlas resolutions with both input paths. Check the
    # actual rendered coverage on each viewport, including the final frame.
    for app,path in ((game,out/'display.plist'),(editor,out/'editor-display.plist')):
        path.write_bytes(plistlib.dumps(dict(Width=1920,Height=1080,Zoom=5,
            Language=0,ModernHouses=True,SmoothZoom=True,SmoothTrains=True)))
        log=run(app,app.name+'-zoom',9,MR_HOUSE_TRACE='1',MR_TEST_WHEEL='1500,330',
                MR_TEST_TOOLS='~~~~^^^^----++++',MR_TEST_PAN='1700,900')
        assert log.count('[wheel]')==8 and log.count('[toolbar] zoom delta=')==8, log[-1400:]
        assert 'Residential artwork:' not in log and 'unavailable:' not in log
        views=re.findall(r'\[housing\] frame=.*?blocks=(\d+) view=(\d+)x(\d+).*?scale=(\d+)',log)
        assert len({w for _,w,_,_ in views})==5 and len({s for *_,s in views})>=2, views[-3:]
        assert all(int(n)>int(w)*int(h)*.8 for n,w,h,_ in views), views[-3:]
        assert plistlib.loads(path.read_bytes())['Zoom']==5
    print('Modern wheel and toolbar zoom across all five levels OK',flush=True)

def check_turn_motion():
    # The fifth scenario has moving trains already on the tracks. Allow
    # their cadence to settle before rotating through all four views.
    (out/'display.plist').write_bytes(plistlib.dumps(dict(Width=1920,Height=1080,Zoom=3,
        ToolbarBottom=True,GameSpeed=4,ModernHouses=True,SmoothTrains=True)))
    # Reading frames back from Metal can dominate the simulation under
    # Rosetta. Sample actual poses directly from the presentation pass.
    sequence='.................>..........>..........>..........>' if intel_test else '........>......>......>......>'
    log=run(game,'turn-motion',16,capture=False,MR_TRAIN_PATH_TEST='0',MR_TRAIN_MOTION_TRACE='1',
            MR_TEST_TOOLS=sequence,
            MR_MODALCLICK='990,577,8;939,625,24' if intel_test else '990,577,50;939,625,150')
    assert re.findall(r'\[turn\] angle=(\d+)',log)==['90','180','270','0']
    views=log.split('[turn]')
    steps=[re.findall(r'\[train-motion\] train=0 .*?duration=(\d+) ms',v) for v in views]
    assert len(steps[0])>=2,steps
    # A reset repeats the startup estimate instead of using measured steps.
    assert sum(bool(s) for s in steps[1:])>=2,steps
    assert any(s and s[0]!=steps[0][0] for s in steps[1:]),steps
    # Undo the 2:1 projection before measuring cars and couplers. The
    # apparent screen width should change, the ground length must not.
    frames={}
    for tick,slot,x,y,u,v in re.findall(
            r'\[rail-pose\] (\d+) train=0 slot=(\d+) cell=\d+ center=([^,]+),(\S+) axis=([^,]+),(\S+)',log):
        centre=complex(float(x),2*float(y))
        axis=complex(float(u),2*float(v))
        assert abs(2*abs(axis)-(16*2**.5-.58))<.001,(tick,slot,axis)
        frames.setdefault(tick,{})[int(slot)]=(centre-axis,centre+axis)
    coupled=0
    for tick,parts in frames.items():
        for j in (0,1):
            if j in parts and j+1 in parts:
                gap=min(abs(a-b) for a in parts[j] for b in parts[j+1])
                assert .45<gap<.65,(tick,j,gap)
                coupled+=1
    assert coupled>10,coupled
    # At least one turn should catch the lead car in mid-step. It can
    # legitimately be waiting at a station during the other turns.
    continued=False
    for v in views[1:]:
        before_step=v.split('[train-motion] train=0 ')[0]
        centres=re.findall(r'\[rail-pose\] \d+ train=0 slot=0 cell=\d+ center=(\S+)',before_step)
        if len(set(centres))>=2:continued=True
    assert continued,'No in-flight motion survived the camera turns'
    print('Smooth train motion and timing across all four camera turns OK',flush=True)

def check_bottom_toolbar():
    # Send real SDL events at the toolbar edge, then select an icon.
    # A bottom toolbar must never write over the floating palette's anchor.
    for app,modern,w,h,tool,command in (
        (game,True,1920,1080,'a',1),
        (editor,False,1024,768,'t',20),
    ):
        path=out/('display.plist' if app==game else 'editor-display.plist')
        path.write_bytes(plistlib.dumps(dict(Width=w,Height=h,Zoom=3,GameSpeed=4,
            Language=1,ModernHouses=modern,ToolbarBottom=True,ToolbarScale=150,
            ToolbarX=4500,ToolbarY=2000)))
        sequence='+]-[O' if app==game else '+-'
        log=run(app,app.name+'-dock',6,MR_TEST_TOOLS=sequence+tool,
                MR_MENU_RENDER_TRACE='1',MR_TEST_TOOLBAR_DRAG='1',MR_RESOLUTION=f'{w}x{h}')
        assert '[test] drag toolbar' in log and '[toolbar] position' not in log
        assert '[funds]' not in log and 'bottom=1' in log
        assert '[toolbar] zoom delta=1 level=4' in log and '[toolbar] zoom delta=-1 level=3' in log
        if app==game:
            assert '[ownership] visible=1' in log
        click=re.search(rf'\[test-tools\] {tool} at (\d+),(\d+) guest .*? command (\d+)',log)
        assert click and int(click[2])>=h*.8 and int(click[3])==command,log[-1500:]
        display=plistlib.loads(path.read_bytes())
        assert display['ToolbarBottom'] and (display['ToolbarX'],display['ToolbarY'])==(4500,2000)
        assert display['Zoom']==3 and (app==editor or display['GameSpeed']==4)
    print('Bottom toolbar positioning, controls and saved floating position OK',flush=True)

def check_large_ui():
    # Keep the same relative size above the former 1200-point limit.
    path=out/'editor-display.plist'
    path.write_bytes(plistlib.dumps(dict(Width=2056, Height=1329, PanelScale=150, Zoom=3,
        ModernHouses=True, ToolbarBottom=True, ToolbarScale=150)))
    log=run(editor,'large-ui',4,MR_TEST_TOOLS='g')
    scale=re.search(r'\[view\] window=2056x1329 .*? ui=([\d.]+)',log)
    assert scale and abs(float(scale[1])-1329/600)<.01
    assert '[cursor] railway 37x53' in log and '[test-tools] g at' in log
    path.write_bytes(plistlib.dumps(dict(Width=2056, Height=1329, PanelScale=130, Zoom=3,
        ModernHouses=True, RailCursor=False)))
    log=run(editor,'large-system',3)
    # Check the arrow's visible height in window points. The system's
    # transparent canvas and hotspot vary between macOS releases.
    arrow=re.search(r'\[cursor\] system-scaled (\d+)x(\d+) hotspot=(\d+),(\d+) size=(\d+) density=(\d+)',log)
    assert arrow,log[-900:]
    w,h,x,y,visible,density=map(int,arrow.groups())
    assert visible==63 and h>=visible and 0<=x<w and 0<=y<h and density in (1,2),arrow[0]
    assert '[cursor] railway' not in log
    print('Large Retina interface and both cursor sizes OK',flush=True)

def check_game_menu():
    path=out/'display.plist'
    path.write_bytes(plistlib.dumps(dict(Width=1920,Height=1080,Zoom=3,
        Language=1,ModernHouses=True,PanelScale=150)))
    log=run(game,'reveal',6,MR_TEST_TOOLS='ULK.LK',MR_MENU_RENDER_TRACE='1')
    assert re.findall(r'\[menu-reveal\] (\w+)',log)==['edge','hidden','tab','hidden']
    assert '[native-menu] bar' in log and '[cursor] railway 30x43' in log
    assert '[status-strip] 01.04.01' in log and '[funds]' not in log
    assert 'Spiel-Optionen' not in log
    print('Combined status strip, game menu edge reveal, delayed hide and Tab OK',flush=True)

def check_night_trees():
    # The first scenario has two conifers on the near bank by the factory.
    # Sample the Metal output, since the indexed map intentionally contains
    # bright proxy colours underneath the modern art.
    (out/'display.plist').write_bytes(plistlib.dumps(dict(
        Width=1920,Height=1080,Zoom=4,ModernHouses=True,GameSpeed=10,
        ToolbarBottom=False,SmoothZoom=False,SmoothTrains=True)))
    log=run(game,'riverbank',7,MR_HOUSE_TRACE='1',MR_NIGHT_TEST_SPEED='0',
            MR_NIGHT_CAPTURE=str(out/'night'))
    views=re.findall(r'\[housing\] frame=.*?light=(\d+) blocks=\d+ view=(\d+)x(\d+)',log)
    assert views and views[-1][0]=='255',views[-3:]
    vw,vh=map(int,views[-1][1:])
    with (out/'riverbank.ppm').open('rb') as shot:
        assert shot.readline().strip()==b'P6'
        w,h=map(int,shot.readline().split())
        assert shot.readline().strip()==b'255'
        rgb=shot.read()
    def patch(x,y,right,bottom):
        return b''.join(rgb[3*(row*w+x*w//vw):3*(row*w+right*w//vw)]
                        for row in range(y*h//vh,bottom*h//vh))
    # No yellow strips or thin bright outlines anywhere in the grove.
    assert max(patch(262,161,311,194)[::3])<105
    # Foliage covers the water at both treetops, with open water in between.
    for x,tree in ((271,True),(284,False),(303,True)):
        pixels=patch(x,190,x+2,192)
        assert (sum(pixels[1::3])>sum(pixels[2::3]))==tree,x
    print('Nighttime tree edges and river occlusion OK',flush=True)

def check_bank_date():
    path=out/'display.plist'
    path.write_bytes(plistlib.dumps(dict(Width=1920,Height=1080,Zoom=3,
        Language=1,ModernHouses=True,PanelScale=150,ToolbarBottom=True,GameSpeed=10)))
    log=run(game,'bank-date',8,MR_TEST_TOOLS='v',MR_TEST_TOOL_HOUR='11',
            MR_PANEL_TRACE='1',MR_TTF_TRACE='1',MR_LANGUAGE='de')
    # The first scenario starts in April of year 1. Its standard loan term
    # is three years. Check both the guest data and the translated glyphs.
    due=re.search(r'\[entry\] 120,74 .* 04/(\d\d)/04',log)
    assert due and f'[info-ttf] {due[1]}.04.04 ' in log
    assert f'[info-ttf] {due[1]}.04.       11:00 ' in log
    print('Bank loan date and clock use the simulation month and year OK',flush=True)

def check_map_edges():
    path=out/'display.plist'
    prefs=dict(Width=1920,Height=1080,Zoom=3,ToolbarBottom=True,ToolbarScale=100,
               Language=1,ModernHouses=True,GameSpeed=4)
    path.write_bytes(plistlib.dumps(prefs))
    log=run(game,'edge-disabled',4,MR_TEST_TOOLS='@',MR_TEST_EDGE_POINTS='1919,510')
    assert '[edge]' not in log
    prefs['EdgeScroll']=True
    path.write_bytes(plistlib.dumps(prefs))
    def scroll(name,points,expected):
        # Start away from the bounds so the viewport itself has to move.
        log=run(game,name,7,MR_TEST_PAN='250,300',MR_MENU_RENDER_TRACE='1',
                MR_TEST_TOOLS='@'*len(points)+'L',MR_TEST_EDGE_POINTS=';'.join(points))
        directions=re.findall(r'\[edge\] direction=(\S+)',log)
        assert [d for i,d in enumerate(directions) if not i or d!=directions[i-1]]==expected,directions
        positions=[int(v) for v in re.findall(r'\[pan\] delta=0,-?\d+ viewport=\d+,(\d+)',log)]
        assert min(positions)<300 and positions[-1]>min(positions),positions
        assert '[menu-reveal] edge' not in log
    scroll('edges',['1919,510','930,18','960,937','1,500','1,1050','960,0','960,1079'],
           ['1,0','0,-1','0,1','-1,0','0,-1','0,1'])
    # The upper left still reveals the menu. The dock buttons and dialogs
    # consume hover input even when they are next to the window edge.
    log=run(game,'edge-ui',6,MR_TEST_TOOLS='@@G@',MR_MENU_RENDER_TRACE='1',
            MR_TEST_EDGE_POINTS='80,0;1919,1050;1919,500')
    assert '[menu-reveal] edge' in log and '[edge]' not in log and '[menu] result 131/2' in log
    prefs.update(ToolbarBottom=False,ToolbarScale=150)
    path.write_bytes(plistlib.dumps(prefs))
    scroll('edge-status',['960,1','440,1079','960,0','1580,1079'],['0,-1','0,1']*2)
    # At 1x the original scrollbar can have a zero range. The rows under
    # a full-width dock still have to be reachable in both directions.
    prefs.update(Zoom=1,ToolbarBottom=True)
    path.write_bytes(plistlib.dumps(prefs))
    log=run(game,'edge-full-map',6,MR_TEST_TOOLS='@.@.L',MR_TEST_EDGE_POINTS='960,1079;960,0')
    positions=[int(v) for v in re.findall(r'\[pan\] delta=0,-?\d+ viewport=\d+,(\d+)',log)]
    assert positions and max(positions)>max(positions[0],positions[-1]),positions
    print('Map and window edges, menu reveal, toolbar and modal protection OK',flush=True)

def check_classic_controls():
    display_path=out/'display.plist'
    display=plistlib.loads(display_path.read_bytes())
    zoom=4 if intel_test else 2
    display.update(Language=0,Zoom=zoom,ModernHouses=False,GameSpeed=4,ToolbarBottom=False,AutoHideMenu=False,RailCursor=False)
    display_path.write_bytes(plistlib.dumps(display))
    log=run(game,'classic-controls',8 if intel_test else 6,MR_LANGUAGE='en',MR_MODERN_HOUSES='0',
            MR_TEST_TOOLS='+]-[',MR_SPEED_TRACE='1',MR_MENU_RENDER_TRACE='1',MR_INTRO_TRACE='1',MR_ART_TRACE='1')
    check_intro_skip(log,'system-scaled')
    assert '[funds]' in log and '[cursor] railway' not in log
    assert f'[toolbar] zoom delta=1 level={zoom+1}' in log
    assert f'[toolbar] zoom delta=-1 level={zoom}' in log
    display=plistlib.loads(display_path.read_bytes())
    assert display['Zoom']==zoom and display['GameSpeed']==4 and not display['ModernHouses']
    print('Classic zoom and speed controls OK',flush=True)

if args.smoke:
    check_intro_load()
    check_launch()
    check_preferences(False)
    check_preferences(True)
    check_classic_controls()
    shutil.rmtree(out)
    raise SystemExit(0)

def check_intro_loop():
    # No test clicks. Verify one full cycle at the original speed.
    import time
    path=out/'intro-loop.log'
    settings=dict(env,MR_INTRO_TRACE='1',MR_PREFS_PATH=str(out/'intro.prefs'))
    with path.open('wb') as f, subprocess.Popen([*prefix,game,'--play'],env=settings,cwd=out,
                                               stdout=f,stderr=subprocess.STDOUT) as proc:
        try:
            deadline=time.monotonic()+45
            while proc.poll() is None and time.monotonic()<deadline:
                if path.read_bytes().count(b'[intro] picture=')>=4:
                    break
                time.sleep(.2)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
    pictures=re.findall(r'\[intro\] picture=(\d+) seconds=(\d+)',path.read_text(errors='replace'))
    assert pictures==[('257','8'),('256','8'),('258','12'),('257','8')],pictures
    print('Original intro sequence loops until a click OK',flush=True)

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

check_intro_loop()
check_intro_load()
check_station_preview()
check_launch()
for i in range(1,7):
    log=run(editor,f'example{i}',5,MRCLICK='180,10,22',MR_MENU_PICK=f'190,{10+19*i}',
            MR_TEST_TRACK_CURSOR='!315,427,250')
    assert f"OpenRF 'Example_{i}'" in log
print('All six editor templates OK',flush=True)
log=run(editor,'airport',3,MR_OPEN_PATH=str(original.with_name('Example_5.atrain')),MR_MODERN_HOUSES='1')
assert '[airport] runway=6195' in log, log[-1000:]
print('Airport traffic detected on the example runway',flush=True)
for turn in (0,1):
    log=run(editor,f'rescue{turn}',8,MR_OPEN_PATH=str(original.with_name('Example_5.atrain')),
            MR_DISPLAY_PREFS_PATH=str(out/'rescue-display.plist'),MR_RESOLUTION='1920x1080',
            MR_ZOOM='5',MR_TEST_PAN='1408,704',MR_MODERN_HOUSES='1',
            MR_TEST_TOOLS='>>>' if turn else '',MR_TEST_AIRPORT_RESCUE=f'5,-4,{turn},{3 if turn else 1}',
            MR_TEST_OVERFLIGHT='3' if turn else '4')
    assert '[air] type=' not in log.split('[airport] departure=')[0], 'Two simultaneous planes'
    if turn:
        assert all(f'[turn] angle={degrees} ' in log for degrees in (90,180,270)),log[-1200:]
    phases=re.findall(r'\[airport\] rescue=(\w+) seconds=[\d.-]+ altitude=([\d.]+)',log)
    # The half-second clear interval can fall between frames in accelerated tests.
    assert [p for p,h in phases if p!='clear']==[
        'approach','dispatch','foam','extinguished','ready','airborne'], phases
    assert all(float(h)==0 for p,h in phases if p not in ('approach','airborne')),phases
    assert float(phases[-1][1])>0,phases
print('Airport rescue and takeoff in both directions OK',flush=True)
blank=original.with_name('Example_7.atrain')
assert set(tiles(blank))<={0,1}
log=run(editor,'blank',2,MR_MODERN_HOUSES='1')
assert "OpenRF 'Example_7'" in log
log=run(editor,'blank-menu',4,MR_MODERN_HOUSES='1',MR_LANGUAGE='de',
        MRCLICK='242,10,40',MR_MENU_PICK='251,143',MR_TEST_TRACK_CURSOR='!486,430,480')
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
# Confirm the displayed resolution selector and graphics button act on
# the editor window when the user confirms the new preferences dialog.
log=run(editor,'resolution',6,MR_RESOLUTION='1920x1080',MRCLICK='106,10,26',MRMENU='131,4',
        MR_TEST_TRACK_CURSOR='!1214,339,420;!1060,228,320;!552,913,350')
display=plistlib.loads((out/'editor-display.plist').read_bytes())
assert '[preferences] apply' in log and not display['ModernHouses'] and display['Language']==1, display
width,height=display['Width'],display['Height']
assert (width,height)!=(1920,1080) and f'[view] window={width}x{height} ' in log, log[-1000:]
print('Language, resolution and graphics settings persist independently',flush=True)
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
        # The game bar only draws its translated titles on reveal.
        log=run(app,f'{app.name}-lang{language}',5,MR_TEST_NATIVE_VIEW_ACTION=str(16+language),
                MR_TEST_TOOLS='U' if app==game else '',
                MR_TTF_TRACE='1',MR_MODERN_HOUSES='1')
        assert f'[language] selected={language} game=0' in log, log[:1500]
        assert plistlib.loads((out/prefs).read_bytes())['Language']==language
        assert f'[info-ttf] {title} ' in log, log[-1400:]
print('Five startup languages in game and editor OK')
check_ski_advisor()
check_schedule_switch()
check_zoom()
check_turn_motion()
check_preferences(False)
check_preferences(True)
check_large_ui()
check_game_menu()
check_night_trees()
check_bank_date()
check_map_edges()
check_bottom_toolbar()
check_classic_controls()
# This temporary tree includes original data and uncompressed screenshots.
# Keep diagnostics on failure, clean up a successful run.
shutil.rmtree(out)
