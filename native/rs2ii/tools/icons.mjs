// Icons for LVGL: the prototype's stroke set plus the native additions, each at
// 32 px (buttons) and 24 px (the tiles beside settings and menu rows), and the
// Darwin emblem from the stock launcher tile, cut to rounded squares. Writes
// src/icons.inc with the pixels and the IC_ names, so the two never disagree.
import fs from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createRequire} from 'node:module';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const sharp=createRequire(import.meta.url)('sharp');
const code=await fs.readFile(path.resolve(root,'../../prototype/dist/app.mjs'),'utf8');
const iconCode=code.slice(code.indexOf('const iconPaths='),code.indexOf('\n};',code.indexOf('const iconPaths='))+3);
const paths=new Function(`${iconCode}; return iconPaths;`)();
Object.assign(paths,{
 moon:'<path d="M20 15.2A8.5 8.5 0 0 1 8.8 4a8.5 8.5 0 1 0 11.2 11.2Z"/>',
 gain_low:'<path d="M5 19v-4M12 19v-8M19 19V5" opacity=".3"/><path d="M5 19v-4" stroke-width="3"/>',
 gain_medium:'<path d="M19 19V5" opacity=".3"/><path d="M5 19v-4M12 19v-8" stroke-width="3"/>',
 gain_high:'<path d="M5 19v-4M12 19v-8M19 19V5" stroke-width="3"/>',
 player:'<rect x="3" y="3" width="18" height="18" rx="3"/><path d="m10 7 6 4-6 4ZM7 18h10"/>',
 down:'<path d="m6 9 6 6 6-6"/>',
 heart_fill:'<path d="M20.8 4.7a5.5 5.5 0 0 0-7.8 0L12 5.8l-1.1-1.1a5.5 5.5 0 0 0-7.8 7.8L12 21l8.8-8.5a5.5 5.5 0 0 0 0-7.8Z" fill="white"/>',
 // The refinement pass (D31): one stroke family for settings, menus and the header.
 playlist:'<path d="M21 15V6"/><path d="M18.5 18a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5Z"/><path d="M12 12H3M16 6H3M12 18H3"/>',
 gear:'<path d="M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.08a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2z"/><circle cx="12" cy="12" r="3"/>',
 sliders:'<path d="M21 4h-7M10 4H3M21 12h-9M8 12H3M21 20h-5M12 20H3M14 2v4M8 10v4M16 18v4"/>',
 screen:'<rect width="14" height="20" x="5" y="2" rx="2"/><path d="M12 18h.01"/>',
 search:'<circle cx="11" cy="11" r="8"/><path d="m21 21-4.3-4.3"/>',
 play_next:'<path d="M16 12H3M16 18H3M10 6H3"/><path d="M21 18V8a2 2 0 0 0-2-2h-5"/><path d="m16 8-2-2 2-2"/>',
 add_queue:'<path d="M11 12H3M16 6H3M16 18H3M18 9v6M21 12h-6"/>',
 add_playlist:'<path d="M11 12H3M16 6H3M11 18H3"/><path d="M18 21v-8M14 17h8"/>',
 pin:'<path d="M12 17v5M9 10.76a2 2 0 0 1-1.11 1.79l-1.78.9A2 2 0 0 0 5 15.24V16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1v-.76a2 2 0 0 0-1.11-1.79l-1.78-.9A2 2 0 0 1 15 10.76V7a1 1 0 0 1 1-1 2 2 0 0 0 0-4H8a2 2 0 0 0 0 4 1 1 0 0 1 1 1z"/>',
 order:'<path d="m21 16-4 4-4-4M17 20V4M3 8l4-4 4 4M7 4v16"/>',
 flow:'<path d="M2 3v18M22 3v18"/><rect width="12" height="18" x="6" y="3" rx="2"/>',
 page:'<rect width="18" height="18" x="3" y="3" rx="2"/><path d="M7 8h10M7 12h10M7 16h6"/>',
 grid:'<rect width="7" height="7" x="3" y="3" rx="1.5"/><rect width="7" height="7" x="14" y="3" rx="1.5"/><rect width="7" height="7" x="14" y="14" rx="1.5"/><rect width="7" height="7" x="3" y="14" rx="1.5"/>',
 list:'<path d="M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01"/>',
 timer:'<path d="M10 2h4M12 14l3-3"/><circle cx="12" cy="14" r="8"/>',
 motion:'<path d="M12.8 19.6A2 2 0 1 0 14 16H2"/><path d="M17.5 8a2.5 2.5 0 1 1 2 4H2"/><path d="M9.8 4.4A2 2 0 1 1 11 8H2"/>',
 switch_key:'<circle cx="15" cy="12" r="3"/><rect width="20" height="14" x="2" y="5" rx="7"/>',
 lock:'<rect width="18" height="11" x="3" y="11" rx="2"/><path d="M7 11V7a5 5 0 0 1 10 0v4"/>',
 flip:'<path d="M3 12a9 9 0 0 1 9-9 9.75 9.75 0 0 1 6.74 2.74L21 8"/><path d="M21 3v5h-5"/><path d="M21 12a9 9 0 0 1-9 9 9.75 9.75 0 0 1-6.74-2.74L3 16"/><path d="M8 16H3v5"/>',
 sort:'<path d="m3 16 4 4 4-4M7 20V4M11 4h10M11 8h7M11 12h4"/>',
 playback:'<circle cx="12" cy="12" r="10"/><path d="m10 8 6 4-6 4z"/>',
 grip:'<path d="M4 8h16M4 12h16M4 16h16"/>',
 backspace:'<path d="M10 5a2 2 0 0 0-1.344.519l-6.328 5.74a1 1 0 0 0 0 1.481l6.328 5.741A2 2 0 0 0 10 19h10a2 2 0 0 0 2-2V7a2 2 0 0 0-2-2z"/><path d="m12 9 6 6M18 9l-6 6"/>',
 shift:'<path d="M9 18v-6H5l7-7 7 7h-4v6H9z"/>',
 arrow_down:'<path d="M12 5v14M19 12l-7 7-7-7"/>',
 wave:'<path d="M2 13a2 2 0 0 0 2-2V7a2 2 0 0 1 4 0v13a2 2 0 0 0 4 0V4a2 2 0 0 1 4 0v13a2 2 0 0 0 4 0v-4a2 2 0 0 1 2-2"/>',
 bolt:'<path d="M13 2 4 14h7l-1 8 9-12h-7l1-8z" fill="white"/>',
 scan:'<path d="M21 12a9 9 0 1 1-9-9c2.52 0 4.93 1 6.74 2.74L21 8"/><path d="M21 3v5h-5"/>',
 folder:'<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z"/>',
 box:'<rect x="3" y="3" width="18" height="18" rx="4"/>',
 // Filled, the tick cut out of it: the icon takes one colour when it is drawn.
 box_check:'<mask id="m"><rect x="3" y="3" width="18" height="18" rx="4" fill="white" stroke="none"/><path d="m8 12.5 3 3 5-6.5" stroke="black" stroke-width="2.4"/></mask><rect x="3" y="3" width="18" height="18" rx="4" fill="white" stroke="none" mask="url(#m)"/>',
 // D64: a genre's tag, the status light lit, and the year's calendar.
 tag:'<path d="M12.6 2.6A2 2 0 0 0 11.2 2H4a2 2 0 0 0-2 2v7.2a2 2 0 0 0 .6 1.4l8.7 8.7a2.4 2.4 0 0 0 3.4 0l6.6-6.6a2.4 2.4 0 0 0 0-3.4z"/><circle cx="7.5" cy="7.5" r="1.2" fill="white" stroke="none"/>',
 light:'<circle cx="12" cy="12" r="4" fill="white" stroke="none"/><circle cx="12" cy="12" r="8.5" opacity=".45"/>',
 calendar:'<path d="M8 2v4M16 2v4"/><rect width="18" height="18" x="3" y="4" rx="2"/><path d="M3 10h18"/>',
 // D66: the battery's row in Display.
 battery:'<rect width="16" height="10" x="2" y="7" rx="2.5"/><path d="M22 11v2M6 11v2M10 11v2"/>',
 // D67: audiobooks, the skips (a number goes in the middle), speed.
 book:'<path d="M4 19.5v-15A2.5 2.5 0 0 1 6.5 2H19a1 1 0 0 1 1 1v18a1 1 0 0 1-1 1H6.5a1 1 0 0 1 0-5H20"/><path d="M9 7h7M9 11h5"/>',
 skip_back:'<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/>',
 skip_ahead:'<path d="M21 12a9 9 0 1 1-3-6.7L21 8"/><path d="M21 3v5h-5"/>',
 gauge:'<path d="m12 14 4-4"/><path d="M3.34 19a10 10 0 1 1 17.32 0"/>',
 // D81: a track's words.
 lyrics:'<path d="M3 6h13M3 11h13M3 16h7"/><circle cx="15.5" cy="19" r="2.5"/><path d="M18 19V10.5l3-1"/>',
 // D132: the volume, beside the wheel.
 volume:'<path d="M11 4.702a.705.705 0 0 0-1.203-.498L6.413 7.587A1.4 1.4 0 0 1 5.416 8H3a1 1 0 0 0-1 1v6a1 1 0 0 0 1 1h2.416a1.4 1.4 0 0 1 .997.413l3.383 3.384A.705.705 0 0 0 11 19.298z"/><path d="M16 9a5 5 0 0 1 0 6"/><path d="M19.364 18.364a9 9 0 0 0 0-12.728"/>',
 // D84: the equalizers each their own, side by side on Home.
 peq:'<path d="M2 18c5 0 5-12 10-12s5 12 10 12M2 21h20"/>',
 mseb:'<path d="M2 10v3M6 6v11M10 3v18M14 8v7M18 5v13M22 10v3"/>',
 // D82: the card as files.
 file:'<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7ZM14 2v4a2 2 0 0 0 2 2h4"/>',
 document:'<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7ZM14 2v4a2 2 0 0 0 2 2h4M16 13H8M16 17H8M10 9H8"/>',
 picture:'<path d="M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM21 15l-3.09-3.09a2 2 0 0 0-2.82 0L6 21M9 11a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"/>',
 // D78: the equalizer.
 eq:'<path d="M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M2 14h4M10 8h4M18 16h4"/>',
 // D77: the clock.
 clock:'<circle cx="12" cy="12" r="10"/><path d="M12 6v6l4 2"/>',
 // D76: the power menu.
 power:'<path d="M12 2v10"/><path d="M18.4 6.6a9 9 0 1 1-12.8 0"/>',
 restart:'<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/>',
 // D72: the card, with its corner cut and its contacts.
 card:'<path d="M8 2h8a2 2 0 0 1 2 2v16a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6Z"/><path d="M9 6v3M12.5 6v3M16 6v3"/>',
 // D68: a podcast's broadcast mark.
 podcast:'<path d="M16.85 18.58a9 9 0 1 0-9.7 0"/><path d="M8 14a5 5 0 1 1 8 0"/><circle cx="12" cy="11" r="1"/><path d="M13 17a1 1 0 1 0-2 0l.5 4.5a.5.5 0 1 0 1 0z"/>',
 // The R1's radios: Wi-Fi at each strength, the arcs not reached faint, and Bluetooth.
 wifi:'<path d="M12 20h.01" stroke-width="3"/><path d="M2 8.82a15 15 0 0 1 20 0M5 12.86a10 10 0 0 1 14 0M8.5 16.43a5 5 0 0 1 7 0"/>',
 wifi_1:'<path d="M12 20h.01" stroke-width="3"/><path d="M2 8.82a15 15 0 0 1 20 0M5 12.86a10 10 0 0 1 14 0" opacity=".3"/><path d="M8.5 16.43a5 5 0 0 1 7 0"/>',
 wifi_2:'<path d="M12 20h.01" stroke-width="3"/><path d="M2 8.82a15 15 0 0 1 20 0" opacity=".3"/><path d="M5 12.86a10 10 0 0 1 14 0M8.5 16.43a5 5 0 0 1 7 0"/>',
 wifi_0:'<path d="M12 20h.01" stroke-width="3"/><path d="M2 8.82a15 15 0 0 1 20 0M5 12.86a10 10 0 0 1 14 0M8.5 16.43a5 5 0 0 1 7 0" opacity=".3"/>',
 bluetooth:'<path d="m7 7 10 10-5 5V2l5 5L7 17"/>',
 // What runs over Wi-Fi: AirPlay, Wi-Fi transfer and DLNA.
 airplay:'<path d="M5 17H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2h-1"/><path d="m12 15 5 6H7Z"/>',
 upload:'<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><path d="m17 8-5-5-5 5M12 3v12"/>',
 cast:'<path d="M2 8V6a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-6"/><path d="M2 12a9 9 0 0 1 8 8M2 16a5 5 0 0 1 4 4M2 20h.01"/>',
 // D169, D170: rows of their own look, DSD output
 levels:'<path d="M2 12h20"/><path d="M12 2v6M9 5l3 3 3-3"/><path d="M12 22v-6M9 19l3-3 3 3"/>',
 link:'<path d="M9 17H7A5 5 0 0 1 7 7h2M15 7h2a5 5 0 1 1 0 10h-2M8 12h8"/>',
 blend:'<circle cx="9" cy="9" r="7"/><circle cx="15" cy="15" r="7"/>',
 bookmark:'<path d="m19 21-7-4-7 4V5a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2v16z"/>',
 globe:'<circle cx="12" cy="12" r="10"/><path d="M12 2a14.5 14.5 0 0 0 0 20 14.5 14.5 0 0 0 0-20M2 12h20"/>',
 keyboard:'<path d="M10 8h.01M12 12h.01M14 8h.01M16 12h.01M18 8h.01M6 8h.01M7 16h10M8 12h.01"/><rect width="20" height="16" x="2" y="4" rx="2"/>',
 eye:'<path d="M2.062 12.348a1 1 0 0 1 0-.696 10.75 10.75 0 0 1 19.876 0 1 1 0 0 1 0 .696 10.75 10.75 0 0 1-19.876 0"/><circle cx="12" cy="12" r="3"/>',
 eye_off:'<path d="M10.733 5.076a10.744 10.744 0 0 1 11.205 6.575 1 1 0 0 1 0 .696 10.747 10.747 0 0 1-1.444 2.49"/><path d="M14.084 14.158a3 3 0 0 1-4.242-4.242"/><path d="M17.479 17.499a10.75 10.75 0 0 1-15.417-5.151 1 1 0 0 1 0-.696 10.75 10.75 0 0 1 4.446-5.143"/><path d="m2 2 20 20"/>',
 archive:'<rect width="20" height="5" x="2" y="3" rx="1"/><path d="M4 8v11a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8M10 12h4"/>',
 disc:'<circle cx="12" cy="12" r="10"/><circle cx="12" cy="12" r="2"/>',
 // D193: line out
 speaker:'<rect width="16" height="20" x="4" y="2" rx="2"/><circle cx="12" cy="14" r="4"/><path d="M12 6h.01"/>',
 // D334: a video podcast episode's mark, on its row's cover.
 video:'<rect width="14" height="12" x="2" y="6" rx="2"/><path d="m16 10.5 5.2-3a.5.5 0 0 1 .8.4v8.2a.5.5 0 0 1-.8.4L16 13.5"/>'
});
// The first 32 keep their places: older code still names a few by number.
const names=['back','play','pause','prev','next','queue','more','edit','close','music','album','artist','heart','settings','sun','moon','gain_low','gain_medium','gain_high','player','down',
 'shuffle','repeat','repeatOne','chevron','plus','check','trash','home','up','heart_fill','info',
 'playlist','gear','sliders','screen','search','play_next','add_queue','add_playlist','pin','order','flow','page','grid','list','timer','motion','switch_key','lock','flip','sort','playback','wave','backspace','shift','arrow_down','grip','bolt','scan','folder','box','box_check','tag','light','calendar','battery','book','skip_back','skip_ahead','gauge','podcast','card','power','restart','clock','eq','lyrics','file','document','picture','peq','mseb','volume','wifi','wifi_0','wifi_1','wifi_2','bluetooth','airplay','upload','cast','levels','link','blend','bookmark','globe','keyboard','archive','disc','eye','eye_off','speaker','video'];
const enumName=n=>'IC_'+n.replace(/([a-z])([A-Z])/g,'$1_$2').toUpperCase();
const argb=async(svg,size)=>{
 const rgba=await sharp(Buffer.from(svg)).resize(size,size).ensureAlpha().raw().toBuffer();
 for(let j=0;j<rgba.length;j+=4){const r=rgba[j];rgba[j]=rgba[j+2];rgba[j+2]=r;} // LVGL's ARGB8888 is BGRA in memory
 return rgba;
};
const desc=(name,size)=>`{.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_ARGB8888,.w=${size},.h=${size},.stride=${size*4}},.data_size=${size*size*4},.data=${name}}`;
let out='/* Generated by tools/icons.mjs: do not edit. */\n';
out+=`enum {\n    ${names.map(enumName).join(',\n    ')},\n    IC_COUNT\n};\n`;
for(const [set,size,stroke] of [['icon',32,1.6],['icon_small',24,1.75]]){
 for(let i=0;i<names.length;i++){
  const svg=`<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="white" color="white" stroke-width="${stroke}" stroke-linecap="round" stroke-linejoin="round">${paths[names[i]]}</svg>`;
  out+=`static const uint8_t ${set}_pixels_${i}[]={${[...await argb(svg,size)].join(',')}};\n`;
 }
 out+=`static const lv_image_dsc_t ${set === 'icon' ? 'icon_images' : 'icon_small_images'}[]={${names.map((_,i)=>desc(`${set}_pixels_${i}`,size)).join(',')}};\n`;
}
// Now Playing's own buttons at 40 px, for Larger controls (D145); icon_large_index says which IC_ has one.
const large=['play','pause','prev','next','shuffle','repeat','repeatOne','heart','heart_fill','skip_back','skip_ahead'];
for(let k=0;k<large.length;k++){
 const svg=`<svg xmlns="http://www.w3.org/2000/svg" width="40" height="40" viewBox="0 0 24 24" fill="none" stroke="white" color="white" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">${paths[large[k]]}</svg>`;
 out+=`static const uint8_t icon_large_pixels_${k}[]={${[...await argb(svg,40)].join(',')}};\n`;
}
out+=`static const lv_image_dsc_t icon_large_images[]={${large.map((_,k)=>desc(`icon_large_pixels_${k}`,40)).join(',')}};\n`;
out+=`static const signed char icon_large_index[IC_COUNT]={${names.map(n=>large.indexOf(n)).join(',')}};\n`;
// Darwin: HiBy's own mark (reference/hiby/darwin-launcher.png, from the stock
// v1.2 firmware), the emblem cut square and given rounded corners.
const tile=path.join(root,'reference/hiby/darwin-launcher.png');
for(const [size,radius] of [[40,12],[56,16]]){
 const mask=Buffer.from(`<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}"><rect width="${size}" height="${size}" rx="${radius}" fill="white"/></svg>`);
 const rgba=await sharp(tile).extract({left:10,top:4,width:121,height:121}).resize(size,size).ensureAlpha()
  .composite([{input:mask,blend:'dest-in'}]).raw().toBuffer();
 for(let j=0;j<rgba.length;j+=4){const r=rgba[j];rgba[j]=rgba[j+2];rgba[j+2]=r;}
 out+=`static const uint8_t darwin_pixels_${size}[]={${[...rgba].join(',')}};\n`;
 out+=`static const lv_image_dsc_t darwin_${size}=${desc(`darwin_pixels_${size}`,size)};\n`;
}
await fs.writeFile(path.join(root,'src/icons.inc'),out);
console.log(`Generated ${names.length} icons at 32 and 24 px, and the Darwin emblem.`);
