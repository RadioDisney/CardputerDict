from pathlib import Path
from PIL import Image,ImageChops
import sys,json,re,time
sys.path.insert(0,'/Users/huxunxun/WorkSpace/CardputerDict/tools')
from serial_link import open_device
from device_check import command,screenshot
root=Path(__file__).resolve().parent;results={}
def items(s):return [line for line in s.splitlines() if line.startswith('FAVORITE order=')]
def nav(s):return next(line for line in s.splitlines() if line.startswith('FAVORITES_NAV '))
def value(s,key):return int(re.search(r'\b'+key+r'=(\d+)',s)[1])
EN='/dictionaries/ecdict.ifo';ZH='/dictionaries/cedict.ifo';WI='@wiki'
with open_device('/dev/cu.usbmodem414301',timeout=.1) as p:
 def run(cmd):
  s=command(p,cmd,timeout=90);assert 'ERR ' not in s,(cmd,s);print(cmd,flush=True);return s
 def locate(index):
  run('lookup apple');run('press favorites')
  for _ in range(index):run('press down')
  s=run('input state');assert value(nav(s),'selected')==index,s;return s
 first=run('status');assert 'CardputerDict 0.8.2' in first,first
 original=items((root/'favorites-before.txt').read_text());assert items(run('favorites list'))==original
 added=[]
 for source,word in [(EN,'apple'),(EN,'hello'),(ZH,'苹果'),(WI,'苹果')]:
  assert not any('source='+source+' word='+word==line.split(' ',2)[-1] for line in original)
  run(('wiki ' if source==WI else 'lookup ')+word);s=run('press favorite');assert 'added=1' in s,s;added.append((source,word))
 time.sleep(2.6);baseline=locate(4);screenshot(p,root/'position-before.png')
 opened=run('press enter');assert 'FAVORITES_OPEN' in opened and 'reader=1' in nav(opened),opened
 run('press space');back=run('press backspace');assert 'page=4 ' in back and nav(back)==nav(baseline),back
 screenshot(p,root/'position-after.png');assert ImageChops.difference(Image.open(root/'position-before.png'),Image.open(root/'position-after.png')).getbbox() is None
 results['backspace_position_and_pixels']={'before':baseline,'opened':opened,'returned':back}
 run('press enter');back=run('press `');assert 'page=4 ' in back and nav(back)==nav(baseline),back;results['backtick']=back
 run('press enter');back=run('press favorites');assert 'page=4 ' in back and nav(back)==nav(baseline),back;results['fn_b']=back
 # Held Backspace must return only once until released.
 run('press enter');run('keytest-hold-backspace');time.sleep(1.5);held=run('input state');assert 'page=4 ' in held and nav(held)==nav(baseline),held;results['held_backspace']=held
 # Wiki reader uses the same return origin and list scroll position.
 baseline_wiki=locate(6);wiki=run('press enter');assert 'FAVORITES_OPEN source=@wiki' in wiki and 'reader=1' in nav(wiki),wiki
 run('press space');back=run('press backspace');assert nav(back)==nav(baseline_wiki) and 'page=4 ' in back,back;results['wiki']=back
 # Exiting text selection first preserves the reader, then back returns to favorites.
 locate(4);run('press enter');run('press ctrl-f');s=run('press backspace');assert 'page=1 ' in s and 'reader=1' in nav(s),s
 s=run('press backspace');assert 'page=4 ' in s and 'selected=4' in nav(s),s;results['selection_then_return']=s
 # If the read entry is removed, return selects the nearest remaining item.
 locate(3);run('press enter');s=run('press favorite');assert 'added=0' in s,s;added.remove((EN,'apple'))
 s=run('press backspace');assert 'page=4 ' in s and 'selected=3' in nav(s),s;results['deleted_entry_fallback']=s
 # Direct lookup / switching sources starts normal search navigation.
 run('lookup hello');s=run('press backspace');assert 'page=0 ' in s and 'reader=0' in nav(s),s
 locate(0);run('press enter');run('press tab');s=run('press enter');s=run('press backspace');assert 'page=0 ' in s and 'reader=0' in nav(s),s
 results['normal_lookup_returns_search']=s
 # Remove only newly added test entries, leaving the user's exact records/order.
 for source,word in reversed(added):
  run(('wiki ' if source==WI else 'lookup ')+word);s=run('press favorite');assert 'added=0' in s,s
 assert items(run('favorites list'))==original
 final=run('status');before=(root/'status-before.txt').read_text()
 for key in ['wifi_configured','volume']:assert value(before,key)==value(final,key),(key,final)
 assert value(final.split('BACKLIGHT ')[1],'level')==value(before.split('BACKLIGHT ')[1],'level'),final
 assert 'dropped=0' in final,final
 run('press favorites');screenshot(p,root/'original-favorites-preserved.png')
 results.update(final=final,original_favorites_preserved=True,passed=True)
(root/'device-check.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
print('Passed: Backspace/backtick/Fn+B restore identical favorite list position/pixels; held backspace, wiki/pages/selection and removed-entry fallback; ordinary search unchanged; original favorites/settings preserved.')
