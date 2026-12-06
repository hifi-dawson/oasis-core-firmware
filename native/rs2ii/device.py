"""Stage and check the standalone UI on SD0. Interactive trials are bounded to 40s."""
from pathlib import Path
from datetime import datetime,timezone
import argparse,hashlib,json,re,shlex,subprocess,sys,uuid,os,shutil
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/'tools'))
from capture import normalize_output,select_device
from harmonic_state import PLAYER_SHA256
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=['check','interactive'])
    parser.add_argument('--ready',action='store_true',help='Device awake, stock playback stopped, user ready for a 38-second touch trial')
    parser.add_argument('--adb',default=os.environ.get('OASIS_ADB') or shutil.which('adb') or 'adb')
    parser.add_argument('--serial')
    args=parser.parse_args()
    live=args.action=='interactive'
    if live and not args.ready:parser.error('Interactive requires --ready after the device/user are ready')
    build=json.loads((ROOT/'build/build.json').read_text())
    assert sha(ROOT/'package/oasis-ui')==build['sha256'] and build['audio_writes'] is False
    for n,h in build['sources'].items():assert sha(ROOT/n)==h,'Source changed; rebuild first'
    for n,h in build['assets'].items():assert sha(ROOT/'package'/n)==h,'Asset changed; rebuild first'
    evidence=ROOT/'evidence';evidence.mkdir(exist_ok=True)
    if live:
        assert any((r:=json.loads(p.read_text())).get('passed') and r.get('sha256')==build['sha256'] and r.get('cleanup_confirmed') for p in evidence.glob('check-*.json')),'This exact binary must first pass device.py check'
    listing=subprocess.check_output([args.adb,'devices'],text=True,timeout=20)
    serial=select_device(listing,args.serial);base=[args.adb,'-s',serial]
    def shell(script,timeout=25):
        p=subprocess.run(base+['shell','sh -c '+shlex.quote(script)],stdin=subprocess.DEVNULL,capture_output=True,check=True,timeout=timeout)
        return normalize_output(p.stdout+p.stderr).decode(errors='replace')
    config=json.loads(shell('cat /usr/resource/config.json'))
    product=next(x for x in config if x.get('type')=='product')
    assert product.get('device')=='RS2II' and product.get('version')=='1.2','Expected RS2II stock 1.2'
    # Exact baselines observed on this RS2 II. Never accept an arbitrary process.
    profiles=[('hiby_player',PLAYER_SHA256,'/usr/data/mnt/sd_0'),
              ('sonix_player','95e3594bbab1f61010ef823c0d2b76c00483bb19f8874982483e6eb48e427380','/mnt/sd_0')]
    active=[]
    for name,digest,card in profiles:
        found=shell('pidof '+name).strip()
        if re.fullmatch(r'\d+',found):active.append((name,digest,card,found))
    assert len(active)==1,'Expected one known foreground player'
    player,digest,card,pid=active[0]
    assert shell('sha256sum /usr/bin/'+player).split()[0]==digest,'Player differs from verified baseline'
    before=shell(f'cat /proc/{pid}/stat').strip().rsplit(')',1)[1].split();assert before[0] not in ['T','Z','X']
    assert any(len(x.split())>=4 and x.split()[1:3]==[card,'exfat'] and 'rw' in x.split()[3].split(',') for x in shell('cat /proc/mounts').splitlines()),'Writable exFAT SD0 required'
    memory=re.search(r'^MemAvailable:\s+(\d+)',shell('cat /proc/meminfo'),re.M)
    assert memory and int(memory[1])>=12*1024,'Need 12 MiB available RAM'
    free=shell('df -k '+card).splitlines()[-1].split();assert len(free)>=6 and int(free[-3])>=48*1024,'Need 48 MiB free on SD0'
    remote=card+'/.oasis-ui-test-'+uuid.uuid4().hex
    stamp=datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S.%fZ')
    report={'action':args.action,'sha256':build['sha256'],'serial':serial,'foreground_player':player,'foreground_sha256':digest,'stock_pid':pid,'stock_start_time':before[19],'audio_writes':False,'firmware_changes':False,'stock_pause_requested':live,'temporary_directory':remote,'passed':False,'cleanup_confirmed':False,'checks':{}}
    try:
        assert 'CREATED' in shell(f'mkdir {remote} && mkdir {remote}/fonts {remote}/art && echo CREATED')
        for file in (ROOT/'package').rglob('*'):
            if not file.is_file():continue
            dest=remote+'/'+file.relative_to(ROOT/'package').as_posix()
            subprocess.run(base+['push',str(file),dest],capture_output=True,check=True,timeout=40)
            assert shell('sha256sum '+shlex.quote(dest)).split()[0]==sha(file),'Push hash mismatch'
        actions=['interactive'] if live else ['abi-check','self-test','touch-info','offscreen-test']
        markers={'abi-check':'OASIS_ABI_OK','self-test':'DISPLAY_LEASE_SELFTEST_OK no_hardware_access','touch-info':'TOUCH_INFO_OK read_only','offscreen-test':'OASIS_UI_TEST_OK','interactive':'OASIS_LIVE_NO_AUDIO_OR_SETTINGS_WRITES'}
        for mode in actions:
            args_remote='--'+mode+(' '+pid if live else '')
            output=shell(f'cd {remote} || exit 78\nchmod 700 oasis-ui || exit 78\nLD_BIND_NOW=1 ./oasis-ui {args_remote}\nrc=$?\nprintf "\\nOASIS_EXIT %d\\n" "$rc"',timeout=60)
            report['checks'][mode]=output;print(output,flush=True)
            assert markers[mode] in output and output.rstrip().endswith('OASIS_EXIT 0'),'Native check failed: '+mode
        if live:
            assert 'DISPLAY_LEASE_RESTORED backup=1 resume=1 error=0' in output and 'DISPLAY_LEASE_INPUT_RELEASED 1' in output,'Guardian restoration not confirmed'
        else:
            captures=evidence/('screens-'+stamp);captures.mkdir()
            report['captures']={}
            for name in ['home','home-player','artist-flow','album','context','queue','now-playing','shade','shade-day','shade-drag','settings','home-day','music-tiles','music-list','music-tiles-clean','music-list-clean','music-customize','back-swipe']:
                dest=captures/(name+'.ppm');src=remote+'/'+name+'.ppm'
                subprocess.run(base+['pull',src,str(dest)],capture_output=True,check=True,timeout=25)
                assert sha(dest)==shell('sha256sum '+src).split()[0]
                report['captures'][str(dest.relative_to(ROOT))]=sha(dest)
        after=shell(f'cat /proc/{pid}/stat').strip().rsplit(')',1)[1].split()
        report['stock_identity_unchanged']=shell('pidof '+player).strip()==pid and before[19]==after[19]
        report['stock_state_after']=after[0]
        assert report['stock_identity_unchanged'] and after[0] not in ['T','Z','X'],'Stock identity/state changed'
        report['passed']=True
    finally:
        assert re.fullmatch(re.escape(card)+r'/\.oasis-ui-test-[0-9a-f]{32}',remote)
        try:report['cleanup_confirmed']='REMOVED' in shell(f'rm -rf {remote}; test ! -e {remote} && echo REMOVED')
        finally:
            path=evidence/(args.action+'-'+stamp+'.json');path.write_text(json.dumps(report,indent=2)+'\n');print(path)
    assert report['cleanup_confirmed'],'Temporary cleanup not confirmed'
if __name__=='__main__':main()
