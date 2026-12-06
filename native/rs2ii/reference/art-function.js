function art(a,className='',label=true){
  if(!artCache.has(a.id)){
    const [p,q,r]=a.color;
    let shapes='';
    if(a.art==='coast')shapes=`<path d="M0 120Q100 130 230 210T500 270V500H0Z" fill="${q}"/><path d="M0 280Q180 210 300 290T500 340V500H0Z" fill="${r}"/><path d="M0 355Q160 280 300 345T500 405V500H0Z" fill="${r}" opacity=".5"/><circle cx="390" cy="126" r="34" fill="#f4e4bb"/>`;
    if(a.art==='sun')shapes=`<circle cx="250" cy="238" r="150" fill="${q}"/><path d="M0 285Q140 210 280 300T500 310V500H0Z" fill="${r}"/><path d="M0 340Q200 250 500 380" fill="none" stroke="${p}" stroke-width="2"/>`;
    if(a.art==='forest')shapes=Array.from({length:11},(_,i)=>`<path d="M${i*53-15} 500V${85+(i%3)*50}l-40 240h80l-40-240" stroke="${r}" stroke-width="8" fill="${i%2?q:r}" opacity="${.4+i/25}"/>`).join('');
    if(a.art==='circle')shapes=`<rect x="65" y="90" width="370" height="330" fill="${q}"/><circle cx="250" cy="255" r="130" fill="${p}"/><circle cx="285" cy="240" r="120" fill="${r}"/><path d="M75 420 425 90" stroke="${p}" stroke-width="2"/>`;
    if(a.art==='lines')shapes=Array.from({length:8},(_,i)=>`<path d="M${-150+i*90} 500 500 ${-150+i*90}" stroke="${i%2?q:r}" stroke-width="32" opacity=".8"/>`).join('');
    if(a.art==='glass')shapes=`<rect x="85" y="100" width="180" height="300" fill="${q}" transform="rotate(-15 180 250)"/><rect x="200" y="80" width="180" height="300" fill="${r}" opacity=".75" transform="rotate(18 280 250)"/><path d="M125 120 350 390" stroke="${p}" stroke-width="5"/>`;
    const svg=`<svg xmlns="http://www.w3.org/2000/svg" width="500" height="500" viewBox="0 0 500 500"><rect width="500" height="500" fill="${p}"/>${shapes}<text x="30" y="42" fill="${r}" font-family="Arial,sans-serif" font-size="15" letter-spacing="4">${escape(a.artist.toUpperCase())}</text><text x="30" y="465" fill="#f2f1e7" font-family="Arial,sans-serif" font-size="20" letter-spacing="3">${escape(a.title.toUpperCase())}</text></svg>`;
    artCache.set(a.id,'data:image/svg+xml,'+encodeURIComponent(svg));
  }
  return `<img class="hero-cover ${className}" src="${artCache.get(a.id)}" alt="${label?escape(a.title+' — illustrative cover'):''}" draggable="false">`;
}