import fs from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createRequire} from 'node:module';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const require=createRequire(import.meta.url);
const sharp=require('sharp');
const source=path.resolve(root,'../../prototype/dist');
await fs.mkdir(path.join(root,'reference'),{recursive:true});
await fs.copyFile(path.join(source,'model.mjs'),path.join(root,'reference/model.mjs'));
const {albums,allTracks,playlists}=await import('../reference/model.mjs');
const code=await fs.readFile(path.join(source,'app.mjs'),'utf8');
// Icons are tools/icons.mjs.
const artCode=code.slice(code.indexOf('function art('),code.indexOf('\n}',code.indexOf('function art('))+2);
await fs.writeFile(path.join(root,'reference/art-function.js'),artCode);
const render=new Function('a',`const artCache=new Map(); const escape=s=>s.replaceAll('&','&amp;').replaceAll('<','&lt;'); ${artCode}; art(a); return decodeURIComponent(artCache.get(a.id).split(',').slice(1).join(','));`);
await fs.mkdir(path.join(root,'package/art'),{recursive:true});
for(let i=0;i<albums.length;i++){
 const svg=render(albums[i]);
 for(const size of [64,88,145,164,206,240,300]){
  const pixels=await sharp(Buffer.from(svg)).resize(size,size).removeAlpha().raw().toBuffer();
  const raw=Buffer.alloc(size*size*2);
  for(let j=0;j<size*size;j++)raw.writeUInt16LE(((pixels[j*3]>>3)<<11)|((pixels[j*3+1]>>2)<<5)|(pixels[j*3+2]>>3),j*2);
  await fs.writeFile(path.join(root,'package/art',size===240?`${i}.rgb565`:`${i}-${size}.rgb565`),raw);
 }
}
const artists=[...new Set(albums.map(a=>a.artist))];
const str=s=>JSON.stringify(s);
let text='/* Generated from the approved browser fixture library. */\n';
text+=`const char *const artist_names[ARTIST_COUNT]={${artists.map(str).join(',')}};\n`;
text+=`const Album library[ALBUM_COUNT]={\n${albums.map(a=>`{${str(a.title)},${artists.indexOf(a.artist)},${a.year},${str(a.genre)},${allTracks.findIndex(t=>t.albumId===a.id)},${a.tracks.length}}`).join(',\n')}\n};\n`;
text+=`const Track tracks[TRACK_COUNT]={\n${allTracks.map(t=>`{${str(t.title)},${albums.findIndex(a=>a.id===t.albumId)},${t.seconds}}`).join(',\n')}\n};\n`;
text+=`const char *const playlist_names[PLAYLIST_COUNT]={${playlists.map(p=>str(p.title)).join(',')}};\n`;
text+=`static const Playlist initial_playlists[PLAYLIST_COUNT]={${playlists.map(p=>`{${p.tracks.length},{${p.tracks.map(id=>allTracks.findIndex(t=>t.id===id)).join(',')}}}`).join(',')}};\n`;
await fs.writeFile(path.join(root,'src/library.inc'),text);
console.log(`Generated ${albums.length} RGB565 covers and ${allTracks.length} tracks.`);
