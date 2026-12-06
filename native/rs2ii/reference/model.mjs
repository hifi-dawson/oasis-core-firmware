// Original demonstration library. No remote media or real audio is used.
export const albums = [
  { id:'quiet', title:'Quiet Hours', artist:'Northbound', year:2026, genre:'Ambient', color:['#c6cbb4','#799d9b','#214f60'], art:'coast', tracks:['Weightless','Still Water','Low Tide','A Place to Land','First Light','Quiet Hours'] },
  { id:'distance', title:'The Distance Between', artist:'Northbound', year:2024, genre:'Ambient', color:['#dec5ac','#a27c71','#463c55'], art:'sun', tracks:['Far From Here','Slow Motion','The Distance Between','Signals','Homeward'] },
  { id:'forest', title:'Forest Floor', artist:'Northbound', year:2022, genre:'Ambient', color:['#b9c8a4','#4f7965','#183b3b'], art:'forest', tracks:['Canopy','Moss','Understory','Ferns','Forest Floor'] },
  { id:'blue', title:'Blue in Green', artist:'Mara Ellis Trio', year:2025, genre:'Jazz', color:['#a2c8d1','#376d87','#172e51'], art:'circle', tracks:['After the Rain','Blue in Green','Seven Windows','Late Checkout','Almost Morning'] },
  { id:'sunday', title:'Sunday, Slowly', artist:'Mara Ellis Trio', year:2023, genre:'Jazz', color:['#ead7ad','#bc8c60','#745142'], art:'lines', tracks:['Sunday, Slowly','Coffee for Two','Open Windows','Three Steps','The Long Way'] },
  { id:'glass', title:'Glass / Light', artist:'Arden', year:2026, genre:'Electronic', color:['#c6c7eb','#9285b8','#524d7d'], art:'glass', tracks:['Refraction','Glass / Light','Soft Focus','Prism','Afterimage','Dissolve'] },
  { id:'tides', title:'Tides', artist:'Arden', year:2024, genre:'Electronic', color:['#b4d8d3','#5a9c9b','#235b71'], art:'coast', tracks:['Tidal','Pull','Drift','Undertow','Return'] },
  { id:'night', title:'Night Forms', artist:'Arden', year:2021, genre:'Electronic', color:['#aeabc4','#706a9c','#30344d'], art:'sun', tracks:['Night Forms','Streetlights','Nocturne','Empty Streets','Daybreak'] }
];
export const homeOptions = [
  ['music','Music','music'], ['playlists','Playlists','queue'], ['albums','Albums','album'], ['artists','Artists','artist'],
  ['favorites','Favorites','heart'], ['folders','Folders','folder'], ['recent','Recently added','clock'], ['queue','Up next','queue'], ['settings','Settings','settings']
];
export const musicOptions = [
  ['albums','Albums','album'], ['artists','Artists','artist'], ['albumArtists','Album artists','artist'], ['tracks','All tracks','music'], ['genres','Genres','tag'],
  ['years','Years','calendar'], ['favorites','Favorites','heart'], ['mostPlayed','Most played','play'], ['playlists','Playlists','queue'], ['folders','Folders','folder'], ['recent','Recently added','clock']
];
export const defaultPrefs = () => ({ layoutVersion:2, homePlayer:false, bottomPlayer:true, pins:[], home:['music','playlists','albums','artists','settings'], music:['albums','artists','playlists','tracks','favorites','folders','recent'], albumDetail:'detailed', views:{all:'list',artist:'list'}, sort:'year', appearance:'dark', profile:'standard', zoom:0.8 });
export function albumById(id) { return albums.find(a=>a.id===id); }
export function tracksFor(id) { const a=albumById(id); return a ? a.tracks.map((title,i)=>({ id:`${id}-${i}`, albumId:id, title, artist:a.artist, seconds:218 + ((i*47+id.length*13)%153), number:i+1 })) : []; }
export const allTracks = albums.flatMap(a=>tracksFor(a.id));
export const trackById = id => allTracks.find(t=>t.id===id);
export const playlists = [
  {id:'evening',title:'Evening listening',description:'A slower pace at the end of the day.',tracks:['quiet-0','blue-1','glass-1','tides-2','sunday-0','forest-1']},
  {id:'focus',title:'Deep focus',description:'Room to think. Space to settle.',tracks:['forest-0','quiet-2','distance-1','glass-4','night-2']},
  {id:'sunday',title:'Sunday mornings',description:'Unhurried starts and open windows.',tracks:['sunday-0','blue-0','quiet-4','sunday-2']}
];
export const playlistById=id=>playlists.find(p=>p.id===id);
export function restorePlaylists(saved={}){return playlists.map(p=>({...p,tracks:Array.isArray(saved?.[p.id])&&saved[p.id].length?saved[p.id].filter(trackById):[...p.tracks]})).map(p=>({...p,tracks:p.tracks.length?p.tracks:[...playlistById(p.id).tracks]}));}
export function selectionTracks(type,id,lists=playlists){
  if(type==='track')return trackById(id)?[id]:[];
  if(type==='album')return tracksFor(id).map(t=>t.id);
  if(type==='artist')return browseAlbums({artist:id}).flatMap(a=>tracksFor(a.id).map(t=>t.id));
  if(type==='playlist')return [...(lists.find(p=>p.id===id)?.tracks||[])];
  return [];
}
export function addToPlaylist(lists,id,trackIds){return lists.map(p=>p.id===id?{...p,tracks:[...new Set([...p.tracks,...trackIds.filter(trackById)])]}:p);}
export const pinKey=p=>`${p.type}:${p.id}`;
export function pinItem(pin){
  if(!pin||typeof pin.id!=='string')return null;
  if(pin.type==='album'){const a=albumById(pin.id);return a?{title:a.title,subtitle:'Album · '+a.artist,coverId:a.id}:null;}
  if(pin.type==='track'){const t=trackById(pin.id);return t?{title:t.title,subtitle:'Track · '+t.artist,coverId:t.albumId}:null;}
  if(pin.type==='artist'){const a=albums.find(a=>a.artist===pin.id);return a?{title:a.artist,subtitle:'Artist',coverId:a.id}:null;}
  if(pin.type==='playlist'){const p=playlistById(pin.id);return p?{title:p.title,subtitle:'Playlist · '+p.tracks.length+' tracks',coverId:trackById(p.tracks[0]).albumId}:null;}
  return null;
}
export function sanitizePins(pins){if(!Array.isArray(pins))return [];const seen=new Set();return pins.filter(p=>{if(!pinItem(p)||seen.has(pinKey(p)))return false;seen.add(pinKey(p));return true;}).map(p=>({type:p.type,id:p.id}));}
export function togglePin(pins,pin){if(!pinItem(pin))return pins;return pins.some(p=>pinKey(p)===pinKey(pin))?pins.filter(p=>pinKey(p)!==pinKey(pin)):[...pins,{type:pin.type,id:pin.id}];}
export function browseAlbums({artist,query='',sort='year'}={}) {
  return albums.filter(a=>(!artist || a.artist===artist) && `${a.title} ${a.artist}`.toLowerCase().includes(query.toLowerCase())).sort((a,b)=>sort==='name'?a.title.localeCompare(b.title):b.year-a.year || a.title.localeCompare(b.title));
}
export function sanitizePrefs(saved={}) {
  const d=defaultPrefs();
  if(typeof saved.homePlayer==='boolean')d.homePlayer=saved.homePlayer;
  if(typeof saved.bottomPlayer==='boolean')d.bottomPlayer=saved.bottomPlayer;
  for (const [key, options] of [['home',homeOptions],['music',musicOptions]]) if(Array.isArray(saved[key])) d[key]=[...new Set(saved[key].filter(id=>options.some(o=>o[0]===id)))];
  d.pins=sanitizePins(saved.pins);
  // Upgrade existing previews once, without resetting their customized ordering.
  if(saved.layoutVersion!==2)for(const key of ['home','music'])if(d[key].length&&!d[key].includes('playlists'))d[key].splice(Math.min(2,d[key].length),0,'playlists');
  if(['detailed','compact'].includes(saved.albumDetail))d.albumDetail=saved.albumDetail;
  if(['dark','light'].includes(saved.appearance))d.appearance=saved.appearance;
  if(['standard','compact'].includes(saved.profile))d.profile=saved.profile;
  if([0.65,0.8,1].includes(saved.zoom))d.zoom=saved.zoom;
  if(['year','name'].includes(saved.sort))d.sort=saved.sort;
  for(const key of ['all','artist'])if(['list','flow'].includes(saved.views?.[key]))d.views[key]=saved.views[key];
  return d;
}
let serial=0;
export const entryFor = id => ({key:`q-${Date.now()}-${serial++}`,trackId:id});
export function createPlayback(ids=tracksFor('quiet').map(t=>t.id),index=0) { return {entries:ids.filter(trackById).map(entryFor),index,playing:false,elapsed:0}; }
export function enqueue(playback,ids,where='end') {
  const fresh=ids.filter(trackById).map(entryFor);
  const at=where==='next'&&playback.entries.length?playback.index+1:playback.entries.length;
  return {...playback,entries:[...playback.entries.slice(0,at),...fresh,...playback.entries.slice(at)]};
}
export function moveEntry(playback,key,delta) {
  const entries=[...playback.entries], from=entries.findIndex(e=>e.key===key), to=from+delta;
  if(from<0||to<0||to>=entries.length)return playback;
  const current=entries[playback.index]?.key;
  entries.splice(to,0,entries.splice(from,1)[0]);
  return {...playback,entries,index:entries.findIndex(e=>e.key===current)};
}
export function removeEntry(playback,key) {
  const from=playback.entries.findIndex(e=>e.key===key); if(from<0)return playback;
  const current=playback.entries[playback.index]?.key, entries=playback.entries.filter(e=>e.key!==key);
  if(!entries.length)return {...playback,entries,index:0,playing:false,elapsed:0};
  const removingCurrent=current===key;
  return {...playback,entries,index:removingCurrent?Math.min(from,entries.length-1):entries.findIndex(e=>e.key===current),elapsed:removingCurrent?0:playback.elapsed};
}
export function advance(playback,delta) {
  const next=playback.index+delta;
  if(next<0)return {...playback,elapsed:0};
  if(next>=playback.entries.length)return {...playback,playing:false};
  return {...playback,index:next,elapsed:0};
}
export function reorder(items,id,delta) {const next=[...items],i=next.indexOf(id),to=i+delta;if(i<0||to<0||to>=next.length)return items;next.splice(to,0,next.splice(i,1)[0]);return next;}
