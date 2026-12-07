from pathlib import Path
import sys,re,json,time
sys.path.insert(0,'/Users/huxunxun/WorkSpace/CardputerDict/tools')
from serial_link import open_device
from device_check import command,screenshot
root=Path(__file__).resolve().parent;results={}
def field(s,key):return int(re.search(r'\b'+key+r'=(\d+)',s)[1])
def entries(s):
 return [(m[1],m[2]) for line in s.splitlines() if (m:=re.match(r'FAVORITE order=\d+ source=(\S+) word=(.*)',line))]
EN='/dictionaries/ecdict.ifo';ZH='/dictionaries/cedict.ifo';WI='@wiki'
with open_device('/dev/cu.usbmodem414301',timeout=.1) as p:
 def run(cmd):
  s=command(p,cmd,timeout=90);assert 'ERR ' not in s,(cmd,s);print(cmd,flush=True);return s
 def listing():return run('favorites list')
 def restart():
  run('status');p.reset_input_buffer();p.write(b'restart\n');p.flush();logs=bytearray();deadline=time.monotonic()+30
  while time.monotonic()<deadline:
   logs.extend(p.read(p.in_waiting or 1))
   if b'CardputerDict ready.' in logs:break
  text=logs.decode('utf-8',errors='replace');assert 'RESTARTING' in text and 'CardputerDict ready.' in text,text
  assert 'CardputerDict 0.8.0' in run('status');return text
 initial=run('status');assert 'CardputerDict 0.8.0' in initial and 'sd=1' in initial,initial
 initial_list=listing();assert field(initial_list,'count')==0 and 'ready=1' in initial_list,initial_list
 results['initial']=initial
 run('press favorites');screenshot(p,root/'empty.png');run('press favorites')
 expected=[]
 for source,word in [(EN,'apple'),(EN,'hello'),(ZH,'苹果'),(WI,'苹果'),(EN,'world'),(EN,'light')]:
  s=run(('wiki ' if source==WI else 'lookup ')+word);assert 'NOT_FOUND' not in s,s
  saved=run('press favorite');assert 'FAVORITES_CHANGE added=1' in saved,saved
  expected.insert(0,(source,word));actual=listing();assert entries(actual)==expected,(expected,actual)
 results['latest_first']=listing()
 screenshot(p,root/'saved-star.png');run('press favorites');screenshot(p,root/'latest-first.png')
 run('press down');run('press down');opened=run('press enter');assert 'FAVORITES_OPEN source=@wiki word=苹果' in opened,opened
 assert entries(listing())==expected
 results['wiki_open']=opened
 s=run('press favorite');assert 'added=0' in s,s;expected.remove((WI,'苹果'))
 s=run('press favorite');assert 'added=1' in s,s;expected.insert(0,(WI,'苹果'));assert entries(listing())==expected
 results['readded_moves_first']=listing()
 run('press ctrl-f');run('press ctrl-right');before=run('input state');changed=run('press favorite');assert 'TEXT_SELECTION active=1' in changed,changed
 assert next(l for l in before.splitlines() if l.startswith('TEXT_SELECTION '))==next(l for l in changed.splitlines() if l.startswith('TEXT_SELECTION ')),changed
 run('press favorite');run('press ctrl-f')
 run('press favorites');deleted=run('press favorite');assert 'added=0' in deleted,deleted;expected.remove((WI,'苹果'));assert entries(listing())==expected
 results['remove_in_list']=deleted
 opened=run('press enter');assert 'FAVORITES_OPEN source='+EN+' word=light' in opened,opened
 run('press favorites');run('press down');run('press down');opened=run('press enter');assert 'FAVORITES_OPEN source='+ZH+' word=苹果' in opened,opened
 results['chinese_open']=opened
 results['restart']=restart();assert entries(listing())==expected,listing();results['after_restart']=listing()
 # Direction-key autorepeat and paging work in the new list too.
 run('press favorites');run('keytest-hold-direction down 1200');time.sleep(1.4);s=run('status');assert 'selected=4' in s.split('FAVORITES ')[1],s
 results['list_repeat']=s
 run('press favorites');run('press favorites');s=run('status');assert 'selected=0' in s.split('FAVORITES ')[1],s
 screenshot(p,root/'after-restart.png')
 # Only these test entries exist. Remove them and persist the original empty book.
 for _ in range(len(expected)):
  s=run('press favorite');assert 'added=0' in s,s
 assert field(listing(),'count')==0
 results['cleanup_restart']=restart();assert field(listing(),'count')==0
 run('lookup apple');run('press tab');s=run('input state');assert 'query=apple composition= ' in s,s
 run('lookup apple');run('press fn-h');time.sleep(2.6);screenshot(p,root/'help.png');run('press `');run('lookup apple')
 final=run('status');before=(root/'status-before.txt').read_text()
 for key in ['wifi_configured','volume']:assert field(before,key)==field(final,key),(key,final)
 assert field(final.split('BACKLIGHT ')[1],'level')==field(before.split('BACKLIGHT ')[1],'level'),final
 assert 'dropped=0' in final,final
 results['final']=final;results['passed']=True
(root/'device-check.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
print('Favorites passed: newest-first across sources, list open/remove, re-add moves first, selection retained, source-specific query, persisted ordering, held arrows, restart/cleanup, settings preserved.')
