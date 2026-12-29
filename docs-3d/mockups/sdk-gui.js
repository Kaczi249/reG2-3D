// Clickable mockup of the SDK's new window. Nothing here is the program: it only shows how the window would work.
'use strict'
const $ = s => document.querySelector(s)
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]))
const PATHS = {
  play: '<path d="M5 3l8 5-8 5z" fill="currentColor"/>', stop: '<path d="M4 4h8v8H4z" fill="currentColor"/>', down: '<path d="M4 6l4 4 4-4"/>',
  undo: '<path d="M6 3L3 6l3 3M3 6h6a4 4 0 010 8H6"/>', redo: '<path d="M10 3l3 3-3 3M13 6H7a4 4 0 000 8h3"/>',
  pin: '<path d="M8 14s4-4.500 4-7.500a4 4 0 00-8 0C4 9.500 8 14 8 14z"/>', phone: '<path d="M4 2h3l1 3-2 1.500a8 8 0 003.500 3.500L11 8l3 1v3a2 2 0 01-2 2A10 10 0 012 4a2 2 0 012-2z"/>',
  car: '<path d="M2 10V8l2-1 1.500-3h5L12 7l2 1v2zM4.500 10v2M11.500 10v2"/>', man: '<circle cx="8" cy="4" r="2"/><path d="M4 14v-3a4 4 0 018 0v3"/>',
  talk: '<path d="M2 3h12v8H7l-3 3v-3H2z"/>', loop: '<path d="M13 8a5 5 0 11-1.500-3.500M12 2v3H9"/>', fork: '<path d="M8 2v4M8 6L4 10v4M8 6l4 4v4"/>',
  gun: '<path d="M2 5h12v3H8l-1 5H4l1-5H2z"/>', cash: '<path d="M11 4.500C10 3 5.500 3 5.500 5.500S11 8 11 10.500 6 13 5 11.500M8 1.500v13"/>', arrow: '<path d="M8 13V3M4 7l4-4 4 4"/>',
  shield: '<path d="M8 2l5 2v4c0 3-2.500 5-5 6-2.500-1-5-3-5-6V4z"/>', plus: '<path d="M8 3v10M3 8h10"/>', bin: '<path d="M3 4h10M6 4V2h4v2M4 4l1 10h6l1-10"/>', pause: '<path d="M6 3v10M10 3v10"/>',
  file: '<path d="M4 2h5l3 3v9H4z"/>', dice: '<rect x="3" y="3" width="10" height="10" rx="2"/><path d="M6 6h.01M10 10h.01M8 8h.01"/>', flag: '<path d="M4 14V2h8l-2 3 2 3H4"/>'}
const icon = n => `<svg class="i" viewBox="0 0 16 16" aria-hidden="true">${PATHS[n]}</svg>`

const TABS = {level: 'Poziom', world: 'Świat', scripts: 'Skrypty', models: 'Modele'}
const CARS = ['Romero', 'Wellard', 'Aniston BD4', 'Pacifier', 'G4 Bank Van', 'Beamer', 'Box Car', 'Box Truck', 'Bug', 'Bulwark', 'Bus', 'Cop Car']
const TILES = ['Mur szary', 'Okno łukowe', 'Cegła', 'Blacha', 'Obramowanie', 'Chodnik', 'Bruk', 'Trawa', 'Jezdnia', 'Woda', 'Fasada', 'Okna w cegle', 'Jasny kamień', 'Witryna', 'Neon']
const WEAPONS = {PISTOL: 'pistolet', MACHINE_GUN: 'karabin', ROCKET: 'wyrzutnia', SHOTGUN: 'strzelba'}
const LOOKS = {CRIMINAL: 'przestępca', DUMMY: 'przechodzień'}
const FACES = [
  {name: 'Trawnik', at: '148, 104, 2', side: 'góra', tile: 7, turn: 0, wall: 0, bullet: 0, flat: 0, d: '0,268 100,266 216,474 0,545'},
  {name: 'Elewacja', at: '155, 101, 4', side: 'ściana południowa', tile: 0, turn: 0, wall: 1, bullet: 1, flat: 0, d: '540,152 684,146 648,322 536,340'},
  {name: 'Dach', at: '159, 109, 4', side: 'góra', tile: 4, turn: 90, wall: 0, bullet: 0, flat: 0, d: '582,708 768,560 848,604 848,800 566,800'}]

const say = 'var(--say)', world = 'var(--world)', player = 'var(--player)', flow = 'var(--flow)'
const place = (a, dy) => a + (dy ? ` + (0, ${dy})` : '')
const KINDS = {
  msg: {c: say, i: 'flag', n: 'Wielki napis', t: 'Pokaż wielki napis {0}', f: [['text', 'Treść']], d: ['Nowy napis'], code: a => [`DISPLAY_MESSAGE ("${a[0]}")`]},
  brief: {c: say, i: 'talk', n: 'Szef mówi', t: 'Szef mówi: {0}', f: [['text', 'Treść', 'Tekst między # # gra pokazuje na niebiesko.']], d: ['Nowa wiadomość'], code: a => [`DISPLAY_BRIEF ("${a[0]}")`]},
  char: {c: world, i: 'man', n: 'Stwórz postać', t: 'Stwórz postać {0} w miejscu {1}, wygląd: {2}', f: [['name', 'Nazwa w skrypcie'], ['place', 'Miejsce'], ['look', 'Wygląd'], ['shift', 'Odsunięcie na południe', 'W kratkach mapy.']], d: ['ktos', 'place_far_2', 'DUMMY', 0], code: a => [`${a[0]} = CREATE_CHAR (${place(a[1], a[3])}, 0, 5, ${a[2]})`]},
  guard: {c: world, i: 'shield', n: 'Pilnuj miejsca', t: '{0} pilnuje miejsca {1}', f: [['char', 'Kto'], ['place', 'Miejsce']], d: ['target', 'place_far_1'], code: a => [`SET_CHAR_OBJ (${a[0]}, GUARD_SPOT, ${a[1]})`]},
  arrow: {c: world, i: 'arrow', n: 'Strzałka na cel', t: 'Strzałka prowadzi do {0}', f: [['char', 'Do kogo']], d: ['target'], code: a => [`POINT_ARROW_AT (marker, ${a[0]})`]},
  gun: {c: player, i: 'gun', n: 'Daj broń', t: 'Gracz dostaje {0}, amunicja: {1}', f: [['weapon', 'Broń'], ['num', 'Amunicja']], d: ['PISTOL', 50], code: a => [`GIVE_WEAPON (p1, ${a[0]}, ${a[1]})`]},
  score: {c: player, i: 'cash', n: 'Nagroda', t: 'Gracz dostaje {0} $', f: [['num', 'Kwota']], d: [10000], code: a => [`ADD_SCORE (p1, ${a[0]})`]},
  whil: {c: flow, i: 'loop', n: 'Dopóki ktoś żyje', t: 'Powtarzaj, dopóki żyje {0}', f: [['char', 'Kto']], d: ['target'], body: 1, code: a => [`WHILE NOT HAS_CHAR_DIED (${a[0]})`, 'ENDWHILE']},
  iff: {c: flow, i: 'fork', n: 'Jeśli ktoś nie żyje', t: 'Jeśli nie żyje {0}', f: [['char', 'Kto']], d: ['target'], body: 1, code: a => [`IF HAS_CHAR_DIED (${a[0]})`, 'ENDIF']},
  wait: {c: flow, i: 'pause', n: 'Czekaj', t: 'Czekaj {0} s', f: [['num', 'Sekundy']], d: [1], code: a => [`DELAY_HERE (${Math.round(a[0] * 30)})`]}}

let ids = 0
const B = (k, a, body) => ({id: ++ids, k, a, ...(KINDS[k].body ? {body: body || []} : {})})
const target = () => [B('msg', ['Zlecenie na osobę']), B('brief', ['Ktoś za dużo mówi. #Ucisz go#. Pilnuje go ochroniarz.']), B('gun', ['PISTOL', 50]),
  B('char', ['target', 'place_far_1', 'CRIMINAL', 0]), B('char', ['guard', 'place_far_1', 'CRIMINAL', 0]), B('guard', ['guard', 'place_far_1']), B('arrow', ['target']),
  B('whil', ['target'], [B('wait', [1])]), B('score', [30000]), B('msg', ['Zlecenie wykonane!'])]
const JOBS = {target: ['Zlecenie na osobę', 'Znaleźć kogoś i go uciszyć', target],
  delivery: ['Dostawa', 'Odstawić furgonetkę na miejsce', () => [B('msg', ['Dostawa']), B('brief', ['Furgonetka stoi niedaleko. #Odstaw ją# na miejsce.']), B('score', [20000])]],
  race: ['Wyścig', 'Zaliczyć punkty na czas', () => [B('msg', ['Wyścig przez punkty']), B('brief', ['Trzy punkty, pięć minut.']), B('score', [15000])]]}

function fresh() {
  ids = 0
  return {
    seed: '2', size: 'średni', islands: 'z ziarna', river: 'z ziarna', fly: 'z ziarna', char: 'z ziarna', plan: 'a',
    places: {
      place_start: ['Start gracza', 160.5, 118.5, 'start'], place_near_1: ['Telefon', 155.5, 117.5, 'job'], place_near_2: ['Blisko startu 2', 163.5, 114.5], place_near_3: ['Blisko startu 3', 155.5, 122.5],
      place_road_1: ['Droga 1', 178.5, 116.5, 'road'], place_road_3: ['Droga 3', 162.5, 142.5, 'road'], place_far_1: ['Daleko 1', 41.5, 55.5], place_far_2: ['Daleko 2', 70.5, 200.5],
      place_far_3: ['Daleko 3', 214.5, 201.5], place_far_4: ['Daleko 4', 214.5, 54.5], place_far_5: ['Daleko 5', 41.5, 130.5], place_far_6: ['Daleko 6', 127.5, 54.5]},
    missions: [{name: 'Zlecenie na osobę', phone: 'place_near_1', blocks: target()}],
    faces: FACES.map(f => ({...f})), gaps: 1121,
    car: {family: 'lata 50.', H: 315, nose: 57, cowl: 64, boot: 60, tail: 53, wheel: 60}}
}
let doc = fresh(), past = [], future = [], saved = true
const ui = {at: 'start', place: 'place_near_1', view: 'both', mission: 0, block: 5, face: 1, car: 0, model: 'make', menu: false, pick: null, playing: false, palette: ''}

const change = fn => { past.push(JSON.stringify(doc)); future = []; saved = false; fn(); draw() }
const step = (from, to) => { if (from.length) { to.push(JSON.stringify(doc)); doc = JSON.parse(from.pop()); saved = false; draw() } }
let hush
const toast = t => { $('#toast').textContent = t; clearTimeout(hush); hush = setTimeout(() => $('#toast').textContent = '', 3600) }

// ---- blocks
const mission = () => doc.missions[ui.mission]
function find(id, list = mission().blocks) {
  for (let n = 0; n < list.length; n++) {
    if (list[n].id === id) return {list, n, b: list[n]}
    const inner = list[n].body && find(id, list[n].body)
    if (inner) return inner
  }
}
const walk = (list, fn) => list.forEach(b => { fn(b); if (b.body) walk(b.body, fn) })
const people = () => { const out = []; walk(mission().blocks, b => b.k === 'char' && out.push(b.a[0])); return out }
const placeName = p => doc.places[p] ? doc.places[p][0] : p
function shown(type, v) {
  if (type === 'place') return placeName(v)
  if (type === 'weapon') return WEAPONS[v]
  if (type === 'look') return LOOKS[v]
  if (type === 'num') return Number(v).toLocaleString('pl')
  if (type === 'text') return '„' + v + '”'
  return v
}
function faults() {
  const out = []
  doc.missions.forEach((m, n) => {
    const made = [], here = ui.mission
    ui.mission = n
    walk(m.blocks, b => {
      KINDS[b.k].f.forEach(([type], i) => {
        if (type === 'char' && !made.some(c => c.a[0] === b.a[i])) out.push({bad: 1, m: n, id: b.id, t: `„${b.a[i]}” nie istnieje w tym miejscu misji. Najpierw stwórz tę postać.`, fix: made.length && ['Użyj „' + made[0].a[0] + '”', () => { b.a[i] = made[0].a[0] }]})
      })
      if (b.k === 'char') {
        const twin = made.find(c => c.a[1] === b.a[1] && Number(c.a[3]) === Number(b.a[3]))
        if (twin) out.push({m: n, id: b.id, t: `„${twin.a[0]}” i „${b.a[0]}” stają w tym samym miejscu i pozabijają się od razu.`, fix: ['Odsuń o 1,5 kratki', () => { b.a[3] = 1.5 }]})
        made.push(b)
      }
    })
    ui.mission = here
  })
  return out
}
function blockHtml(b, bad) {
  const k = KINDS[b.k], text = esc(k.t).replace(/\{(\d)\}/g, (_, i) => `<span class="chip">${esc(shown(k.f[i][0], b.a[i]))}</span>`)
  return `<div><div class="b ${bad.has(b.id) ? 'bad' : ''}" tabindex="0" draggable="true" data-block="${b.id}" aria-current="${ui.block === b.id}"><span class="k" style="--c:${k.c}">${icon(k.i)}</span><span class="t">${text}</span></div>` +
    (b.body ? `<div class="body">${b.body.map(x => blockHtml(x, bad)).join('') || '<p class="muted">Pusto. Zaznacz blok wyżej i wybierz polecenie z listy.</p>'}</div>` : '') + '</div>'
}
function codeLines(list, deep) {
  const out = [], pad = '    '.repeat(deep)
  for (const b of list) {
    const [open, close] = KINDS[b.k].code(b.a)
    out.push([b.id, pad + open])
    if (close) out.push(...codeLines(b.body, deep + 1), [b.id, pad + close])
  }
  return out
}
const paint = s => esc(s).replace(/(&quot;.*?&quot;)|(\/\/.*)|\b(WHILE|ENDWHILE|IF|ENDIF|NOT|MISSION|ENDMISSION|FUNCTION|ENDFUNCTION)\b|\b([A-Z][A-Z_]{4,})(?= \()/g,
  (m, s1, c, kw, o) => `<span class="${s1 ? 's' : c ? 'c' : kw ? 'kw' : 'o'}">${m}</span>`)

// ---- parts of the window
const field = (label, body, help) => `<label class="field"><span>${label}</span>${body}${help ? `<small class="muted">${help}</small>` : ''}</label>`
const seg = (key, options, now) => `<div class="seg">${options.map(o => { const [v, t] = Array.isArray(o) ? o : [o, o]; return `<button data-set="${key}" data-v="${v}" aria-pressed="${v === now}">${t}</button>` }).join('')}</div>`
const picks = (id, options, now) => `<select id="${id}">${options.map(([v, t]) => `<option value="${esc(v)}" ${v === now ? 'selected' : ''}>${esc(t)}</option>`).join('')}</select>`
const pic = () => `background-image:url(img/plan-${doc.plan}.png)`
const pins = () => Object.entries(doc.places).map(([id, [name, x, y, kind]]) => `<button class="pin ${kind || ''} ${x > 190 ? 'flip' : ''}" data-pin="${id}" aria-current="${ui.place === id}" style="left:${x / 2.56}%;top:${y / 2.56}%" aria-label="${name}">${icon(kind === 'start' ? 'flag' : kind === 'job' ? 'phone' : kind === 'road' ? 'car' : 'pin')}<b>${name}</b></button>`).join('')
const uses = id => { const out = []; doc.missions.forEach((m, n) => { if (m.phone === id) out.push([n, 'telefon misji']); walk(m.blocks, b => KINDS[b.k].f.forEach(([t], i) => t === 'place' && b.a[i] === id && out.push([n, KINDS[b.k].n, b.id]))) }); return out }

const VIEWS = {
  level: {
    left: () => `<section class="sec"><header><h2>Miejsca na mapie</h2><button class="quiet" data-do="addplace" title="Dodaj miejsce">${icon('plus')}</button></header>
      <div class="list">${Object.entries(doc.places).map(([id, p]) => `<button data-place="${id}" aria-current="${ui.place === id}">${icon(p[3] === 'start' ? 'flag' : p[3] === 'job' ? 'phone' : p[3] === 'road' ? 'car' : 'pin')}${p[0]}${uses(id).length ? '<small>w misji</small>' : ''}</button>`).join('')}</div></section>`,
    centre: () => `<div class="map"><div class="sheet" style="${pic()}">${pins()}</div></div>`,
    right: () => {
      const p = doc.places[ui.place], u = uses(ui.place)
      return `<section class="sec"><header><h2>${p[0]}</h2></header>
        ${field('Nazwa', `<input data-place-field="0" value="${esc(p[0])}">`)}
        <div class="pair num">${field('Na wschód', `<input type="number" step="0.5" data-place-field="1" value="${p[1]}">`)}${field('Na południe', `<input type="number" step="0.5" data-place-field="2" value="${p[2]}">`)}</div>
        <p class="muted">Przeciągnij punkt na mapie, żeby go przenieść.</p>
        ${u.length ? `<p>Używane w: ${u.map(([n, t, id]) => `<button class="link" data-goto="${n}" data-id="${id || ''}">${esc(doc.missions[n].name)} (${t})</button>`).join(', ')}</p>` : '<p class="muted">Żadna misja go nie używa.</p>'}
        <div class="row"><button data-do="see3d">Zobacz w 3D</button></div></section>
      <section class="sec"><header><h2>Generator poziomu</h2></header>
        ${field('Ziarno', `<div class="row"><input id="seed" value="${esc(doc.seed)}"><button data-do="dice" title="Losuj ziarno" aria-label="Losuj ziarno">${icon('dice')}</button></div>`, 'To samo ziarno zawsze daje ten sam poziom.')}
        <div class="field"><span>Rozmiar</span>${seg('size', ['mały', 'średni', 'duży'], doc.size)}</div>
        <div class="field"><span>Wyspy</span>${seg('islands', ['z ziarna', '1', '2', '3'], doc.islands)}</div>
        <div class="field"><span>Rzeka</span>${seg('river', ['z ziarna', 'nie', 'tak'], doc.river)}</div>
        <div class="field"><span>Estakady</span>${seg('fly', ['z ziarna', 'nie', 'tak'], doc.fly)}</div>
        <button class="primary" data-do="generate">Generuj poziom</button>
        <p class="muted">Misje zostają i dopasują się do nowej mapy. Miejsca dodane ręcznie trzeba będzie sprawdzić.</p></section>`
    },
    says: () => [{t: 'Mapa sprawdzona, bez błędów.', w: '96 budynków, 37 skrzyżowań, 2 wyspy'}]},
  world: {
    left: () => `<section class="sec"><header><h2>Kafle</h2></header><input placeholder="Szukaj: cegła, chodnik, okno…" data-tilefind value="${esc(ui.palette)}">
      <div class="tiles">${TILES.map((t, n) => t.toLowerCase().includes(ui.palette.toLowerCase()) ? `<button data-tile="${n}" title="${t}" aria-label="${t}" aria-pressed="${doc.faces[ui.face].tile === n}" style="background-position-x:${n / 14 * 100}%"></button>` : '').join('')}</div>
      <p class="muted">Kliknięcie kafla maluje zaznaczone miejsce.</p></section>
      <section class="sec"><header><h2>Zmiany na mapie</h2></header><div class="list">${doc.faces.map((f, n) => f.tile !== FACES[n].tile || f.turn !== FACES[n].turn ? `<button data-face="${n}">${icon('pin')}${f.name}<small>${TILES[f.tile]}</small></button>` : '').join('') || '<p class="muted">Jeszcze nic nie zmieniono.</p>'}</div></section>`,
    centre: () => `<svg viewBox="0 0 848 795" preserveAspectRatio="xMidYMid slice" style="width:100%;height:100%"><defs>${doc.faces.map((f, n) => `<pattern id="t${n}" width="44" height="44" patternUnits="userSpaceOnUse" patternTransform="rotate(${f.turn + (n === 1 ? -4 : 0)})"><svg width="44" height="44" viewBox="${f.tile * 64} 0 64 64"><image href="img/kafle.png" width="960" height="64"/></svg></pattern>`).join('')}</defs>
      <image href="img/swiat.jpg" width="848" height="800"/>${doc.faces.map((f, n) => `<polygon points="${f.d}" data-face="${n}" fill="${f.tile !== FACES[n].tile || f.turn !== FACES[n].turn ? `url(#t${n})` : 'transparent'}" stroke="${ui.face === n ? '#f2b632' : 'transparent'}" stroke-width="4" style="cursor:pointer"/>`).join('')}</svg>
      <div class="over"><div class="card muted">Klik zaznacza, prawy przycisk obraca widok, WSAD lata</div></div>
      <div class="over r"><div class="sheet" style="width:150px;${pic()};border:2px solid var(--panel)"><span class="pin start" style="left:60%;top:41%;width:14px;height:14px"></span></div></div>`,
    right: () => {
      const f = doc.faces[ui.face]
      return `<section class="sec"><header><h2>${f.name}</h2><span class="muted num">${f.at}</span></header>
        <div class="row"><div class="bigtile" style="background-position-x:${f.tile / 14 * 100}%;transform:rotate(${f.turn}deg)"></div><div><b>${TILES[f.tile]}</b><p class="muted">${f.side}</p></div></div>
        <div class="field"><span>Obrót</span>${seg('turn', [[0, '0°'], [90, '90°'], [180, '180°'], [270, '270°']], f.turn)}</div></section>
      <section class="sec"><header><h2>Jak działa w grze</h2></header>
        ${[['wall', 'Zatrzymuje ludzi i auta'], ['bullet', 'Zatrzymuje pociski'], ['flat', 'Przezroczyste tło, np. płot albo krata']].map(([k, t]) => `<label class="row"><input type="checkbox" data-flag="${k}" ${f[k] ? 'checked' : ''}>${t}</label>`).join('')}</section>
      <section class="sec"><header><h2>Dobierz automatycznie</h2></header><div class="pair"><button data-soon="Kafel dobrany do sąsiednich ścian.">Do sąsiadów</button><button data-soon="Kliknij na mapie miejsce, z którego wziąć kafel.">Weź z mapy</button></div></section>`
    },
    says: () => doc.gaps ? [{lvl: 'warn', t: `${doc.gaps.toLocaleString('pl')} powierzchni nie ma kafla. Widać je tylko z bliska i od spodu.`, fix: ['Uzupełnij wszystkie', 'gaps']}] : [{t: 'Każda powierzchnia ma kafel.'}]},
  scripts: {
    left: () => `<section class="sec"><header><h2>Misje</h2></header><div class="list">${doc.missions.map((m, n) => `<button data-mission="${n}" aria-current="${ui.mission === n}">${icon('phone')}${esc(m.name)}</button>`).join('')}</div>
      <button data-do="newjob">${icon('plus')} Nowa misja</button></section>
      <section class="sec"><header><h2>Dodaj polecenie</h2></header><input placeholder="Szukaj polecenia…" data-find><div class="pal">${Object.entries(KINDS).map(([k, v]) => `<button draggable="true" data-new="${k}"><i style="--c:${v.c}">${icon(v.i)}</i>${v.n}</button>`).join('')}</div></section>
      <section class="sec"><header><h2>Do podglądu</h2></header><div class="list"><button data-soon="Obiekty dodane przez generator, tylko do czytania.">${icon('file')}Obiekty z generatora</button><button data-soon="109 skryptów z gry, w blokach albo jako tekst, tylko do czytania.">${icon('file')}Misje z gry<small>109</small></button></div></section>`,
    centre: () => {
      const m = mission(), bad = new Set(faults().filter(f => f.m === ui.mission).map(f => f.id)), lines = [[0, 'FUNCTION main'], ...codeLines(m.blocks, 1), [0, 'ENDFUNCTION']]
      const blocks = `<div><div class="blocks"><p class="head"><b>${esc(m.name)}</b><br>Zaczyna się, gdy gracz odbierze telefon w miejscu: <button class="link" data-do="phone">${esc(placeName(m.phone))}</button></p>${m.blocks.map(b => blockHtml(b, bad)).join('')}</div></div>`
      const text = `<div><div class="code">${lines.map(([id, s], n) => `<div data-line="${id}" class="${id && id === ui.block ? 'on' : ''}"><span class="n">${n + 1}</span>${paint(s)}</div>`).join('')}</div></div>`
      return `<div class="tools"><div style="width:300px">${seg('view', [['blocks', 'Bloki'], ['both', 'Obok siebie'], ['text', 'Tekst']], ui.view)}</div><span class="muted">Bloki i tekst to ten sam plik.</span></div><div class="split">${ui.view !== 'text' ? blocks : ''}${ui.view !== 'blocks' ? text : ''}</div>`
    },
    right: () => {
      const at = find(ui.block)
      if (!at) return '<section class="sec"><h2>Nic nie zaznaczono</h2><p class="muted">Kliknij blok, żeby zmienić jego wartości.</p></section>'
      const b = at.b, k = KINDS[b.k]
      const input = ([type, label, help], i) => {
        const v = b.a[i], id = 'f' + i
        if (type === 'place') return `<div class="field"><span>${label}</span><div class="row"><div class="grow">${picks(id, Object.entries(doc.places).map(([p, d]) => [p, d[0]]), v)}</div><button data-do="pick" data-i="${i}">${icon('pin')} Mapa</button></div></div>`
        if (type === 'weapon' || type === 'look') return field(label, picks(id, Object.entries(type === 'weapon' ? WEAPONS : LOOKS), v))
        if (type === 'char') return field(label, picks(id, [...new Set([...people(), v])].map(p => [p, p]), v))
        return field(label, `<input id="${id}" ${type === 'num' || type === 'shift' ? 'type="number" step="' + (type === 'num' ? 1 : .5) + '"' : ''} value="${esc(v)}">`, help)
      }
      return `<section class="sec"><header><h2>${k.n}</h2><button class="quiet" data-do="delblock" title="Usuń blok" aria-label="Usuń blok">${icon('bin')}</button></header>${k.f.map(input).join('')}</section>
        ${k.f.some(f => f[0] === 'text') ? `<section class="sec"><header><h2>Tak to wygląda w grze</h2></header><div style="background:#5c6660;border-radius:5px;padding:16px 12px;text-align:center;color:#ffcf3a;font:italic 700 ${b.k === 'msg' ? 23 : 15}px/1.25 Impact,'Arial Narrow',sans-serif;text-shadow:2px 2px #6b2410;overflow-wrap:anywhere">${esc(b.k === 'msg' ? String(b.a[0]).toUpperCase() : b.a[0]).replace(/#(.*?)#/g, '<span style="color:#6fd6f2">$1</span>')}</div></section>` : ''}
        <section class="sec"><p class="muted">Kolejność zmienisz, przeciągając blok albo klawiszami Alt + ↑ i Alt + ↓.</p></section>`
    },
    says: () => { const f = faults(); return f.length ? f.map(x => ({lvl: x.bad ? 'bad' : 'warn', t: x.t, w: doc.missions[x.m].name, goto: x, fix: x.fix && [x.fix[0], x]})) : [{t: 'Skrypt jest poprawny.', w: `misje: ${doc.missions.length}`}] }},
  models: {
    left: () => `<section class="sec">${picks('group', ['Pojazdy (83)', 'Postacie', 'Broń', 'Roślinność', 'Obiekty'].map(x => [x, x]), 'Pojazdy (83)')}<input placeholder="Szukaj modelu…" data-find>
      <div class="list">${CARS.map((c, n) => `<button data-car="${n}" aria-current="${ui.car === n}"><span class="thumb" style="background-position-x:${n / 11 * 100}%"></span>${c}</button>`).join('')}</div><button data-soon="Tu wybierasz obrazek auta z góry, analizator mierzy go i powstaje nowy model.">${icon('plus')} Nowe auto ze sprite'a</button></section>`,
    centre: () => `<div class="tools"><div style="width:250px">${seg('model', [['look', 'Podgląd'], ['make', 'Generator']], ui.model)}</div><span class="muted">${ui.model === 'make' ? 'Długości z obrazka, wysokości z suwaków.' : 'Obrót myszą, kółko przybliża.'}</span></div><div class="car3d" role="img" aria-label="Podgląd 3D auta Romero"></div>${ui.model === 'make' ? draft() : ''}`,
    right: () => {
      const c = doc.car, slide = (k, label, lo, hi, unit) => `<label class="field"><span class="row"><span class="grow">${label}</span><output class="num">${c[k]}${unit}</output></span><input type="range" min="${lo}" max="${hi}" value="${c[k]}" data-slide="${k}"></label>`
      return ui.model === 'look' ? `<section class="sec"><header><h2>${CARS[ui.car]}</h2></header><p class="num">39 816 trójkątów<br>0,50 × 1,00 kratki, wysokość 0,38</p></section>
        <section class="sec"><header><h2>Pokaż</h2></header>${['Postać dla skali', 'Lakier z gry', 'Obrys sprite’a', 'Krawędzie', 'Otwarte drzwi'].map((t, n) => `<label class="row"><input type="checkbox" ${n < 2 ? 'checked' : ''}>${t}</label>`).join('')}</section>`
      : `<section class="sec"><header><h2>Nadwozie</h2></header>${field('Wzór', picks('family', ['lata 40.', 'lata 50.', 'sportowe', 'garbus', 'furgon', 'terenowe'].map(x => [x, x]), c.family), 'Ustawia wysokości na start. Potem je poprawiasz.')}</section>
        <section class="sec"><header><h2>Wysokości</h2><span class="muted">podajesz ręcznie</span></header>${slide('H', 'Dach (tysięczne kratki)', 240, 420, '')}${slide('nose', 'Początek maski', 35, 75, '%')}${slide('cowl', 'Maska przy szybie', 50, 80, '%')}${slide('boot', 'Bagażnik przy szybie', 40, 80, '%')}${slide('tail', 'Koniec bagażnika', 30, 70, '%')}${slide('wheel', 'Koła', 45, 85, '')}</section>
        <section class="sec"><header><h2>Z analizatora</h2><span class="muted">pewność</span></header>${[['Obrys', 'wysoka'], ['Szyby i dach', 'wysoka'], ['Lampy', 'średnia'], ['Linie drzwi', 'niska, sprawdź']].map(([a, b]) => `<div class="row"><span class="grow">${a}</span><span class="muted">${b}</span></div>`).join('')}</section>
        <section class="sec"><button class="primary" data-soon="Powstaje plik modelu w folderze projektu. Pliki gry zostają bez zmian.">Zbuduj model</button></section>`
    },
    says: () => ui.model === 'make' ? [{lvl: 'warn', t: 'Linie drzwi na obrazku są słabo widoczne. Porównaj je z podglądem.', w: 'Romero'}] : [{t: 'Model wczytany.', w: 'car_000.glb'}]}}

// The sprite and the side view under it share their lengths: what the picture gives stands on the dashed lines.
function draft() {
  const c = doc.car, X = v => 40 + v * 3.6, G = 398, Y = share => G - c.H / 1000 * 460 * share, r = c.wheel * .46
  const marks = [[38, 'maska'], [45, 'szyba'], [95, 'dach'], [116, 'szyba tylna']]
  const body = `M${X(3)} ${G - 20} Q${X(1)} ${Y(c.nose / 100)} ${X(8)} ${Y(c.nose / 100)} Q${X(24)} ${Y(c.cowl / 100) - 3} ${X(38)} ${Y(c.cowl / 100)} L${X(47)} ${Y(.95)} Q${X(68)} ${Y(1.05)} ${X(95)} ${Y(.95)} L${X(114)} ${Y(c.boot / 100)} Q${X(124)} ${Y(c.boot / 100)} ${X(126)} ${Y(c.tail / 100)} L${X(126)} ${G - 20} Z`
  const glass = `M${X(41)} ${Y(c.cowl / 100) + 2} L${X(49)} ${Y(.9)} Q${X(68)} ${Y(.97)} ${X(93)} ${Y(.9)} L${X(108)} ${Y(c.boot / 100) + 2} Z`
  return `<div class="draft"><div class="legend"><span><i></i>zmierzone na obrazku</span><span><i class="h"></i>ustawione suwakami</span></div>
    <svg viewBox="0 -8 540 414" preserveAspectRatio="xMidYMid meet" role="img" aria-label="Obrazek auta z góry i jego profil z boku">
    <g transform="translate(${X(2) + 450} -92) rotate(90)"><image href="img/sprite.png" width="436" height="450" y="0" x="-8" style="image-rendering:pixelated"/></g>
    ${marks.map(([v, t]) => `<path d="M${X(v)} 14V${G}" stroke="var(--say)" stroke-width="1.500" stroke-dasharray="5 4"/><text x="${X(v) + (v === 38 ? -5 : 5)}" y="${v > 100 ? 256 : 248}" text-anchor="${v === 38 ? 'end' : 'start'}" font-size="13" fill="var(--say)">${t}</text>`).join('')}
    <path d="${body}" fill="#b5312a" stroke="var(--accent)" stroke-width="2.500"/><path d="${glass}" fill="#1b2329"/>
    ${[26, 103].map(x => `<circle cx="${X(x)}" cy="${G - r}" r="${r}" fill="#151515"/><circle cx="${X(x)}" cy="${G - r}" r="${r * .5}" fill="#cfd3d6"/>`).join('')}<path d="M${X(-4)} ${G}H${X(132)}" stroke="var(--muted)"/></svg></div>`
}

const NOTES = {
  start: ['Dziś program otwiera od razu ostatni projekt. Tu najpierw widać projekty z ich mapami.', 'Projekt przykładowy to gotowy poziom z trzema misjami do podejrzenia i popsucia.'],
  level: ['Mapa nie jest już tylko obrazkiem: widać na niej miejsca, których używają misje, i da się je przesuwać.', 'Generator ma swoje pola po prawej, jak właściwości w każdej innej zakładce.', 'Dla miejsca widać, która misja go używa, i można do niej przejść.'],
  world: ['Kafel wybiera się z obrazków, nie z numeru.', '„wall”, „bullet” i „flat” mają opisy tego, co robią w grze.', 'Menu nie zmienia się po wejściu do zakładki. Zagraj, Cofnij i zapis są te same co wszędzie.', 'W rogu jest mapa całego poziomu.'],
  scripts: ['Misję układa się z bloków. Obok widać ten sam skrypt jako tekst.', 'Miejsce wskazuje się na mapie, zamiast wpisywać jego nazwę.', 'Komunikat o błędzie mówi, co się stanie w grze, i proponuje naprawę. Jeden taki czeka na dole.', 'Napisy widać tak, jak pokaże je gra.'],
  models: ['Generator aut stoi obok podglądu.', 'Obrazek z góry i profil z boku mają wspólne linie, bo obrazek daje długości, a wysokości trzeba podać.', 'Przy każdym pomiarze z analizatora widać, na ile jest pewny.']}

function draw() {
  const keep = document.activeElement && document.activeElement.id, scroll = [...document.querySelectorAll('#left,#right,.split>div')].map(e => e.scrollTop)
  if (ui.at === 'start') {
    $('#app').style.gridTemplateRows = '1fr'
    $('#app').innerHTML = `<main id="start"><div><div><h1>reG2-3D SDK</h1><p class="muted">Poziomy, misje i modele do gry. Pliki gry zostają nietknięte.</p></div>
      <div class="cards"><button data-do="newproject"><span class="pic">${icon('plus')}</span><span class="cap"><b>Nowy projekt</b><span class="muted">Poziom z ziarna, gotowy do gry</span></span></button>
      ${[['a', 'Mój poziom', '1 misja, dziś 08:18'], ['b', 'Port', '3 misje, wczoraj'], ['c', 'Osiedle 77', 'bez misji, 27 grudnia']].map(([p, n, t]) => `<button data-open="${p}" data-name="${n}"><span class="pic" style="background-image:url(img/plan-${p}.png)"></span><span class="cap"><b>${n}</b><span class="muted">${t}</span></span></button>`).join('')}</div>
      <div class="row"><button data-open="a" data-name="Przykład">Otwórz projekt przykładowy</button><button data-soon="Tu otwiera się okno wyboru folderu.">Otwórz z dysku…</button></div></div></main>`
    return
  }
  const v = VIEWS[ui.at], bad = faults().filter(f => f.bad).length
  $('#app').style.gridTemplateRows = ''
  $('#app').innerHTML = `<header id="bar"><div class="row"><button class="quiet project" data-do="home" title="Wszystkie projekty">${esc(ui.name || 'Mój poziom')}</button><span class="muted">${saved ? 'zapisane' : 'niezapisane zmiany'}</span>${saved ? '' : '<button data-do="save">Zapisz</button>'}</div>
    <nav id="tabs" role="tablist">${Object.entries(TABS).map(([k, t], n) => `<button role="tab" data-tab="${k}" aria-selected="${ui.at === k}" title="F${n + 1}">${t}</button>`).join('')}</nav>
    <div class="row end"><button class="quiet" data-do="undo" title="Cofnij (Ctrl+Z)" aria-label="Cofnij" ${past.length ? '' : 'disabled'}>${icon('undo')}</button><button class="quiet" data-do="redo" title="Ponów (Ctrl+Shift+Z)" aria-label="Ponów" ${future.length ? '' : 'disabled'}>${icon('redo')}</button>
    <div class="play"><button data-do="play" title="F5">${icon(ui.playing ? 'stop' : 'play')} ${ui.playing ? 'Zakończ grę' : 'Zagraj'}</button><button data-do="menu" aria-label="Skąd zacząć grę">${icon('down')}</button></div></div>
    ${ui.menu ? `<div class="menu">${['Od startu gracza', 'Od zaznaczonego miejsca', 'Od razu w zaznaczonej misji'].map(t => `<button data-from="${t}">${t}</button>`).join('')}</div>` : ''}</header>
    <div id="work"><aside id="left">${v.left()}</aside><main id="centre">${v.centre()}${ui.pick !== null ? `<div class="pick"><div class="tools"><b>Kliknij miejsce na mapie</b><button data-do="nopick">Anuluj</button></div><div class="map"><div class="sheet" data-pickmap style="${pic()}">${pins()}</div></div></div>` : ''}</main><aside id="right">${v.right()}</aside>
    <footer id="says" aria-label="Komunikaty">${v.says().map((s, n) => `<div class="say"><span class="dot ${s.lvl || ''}"></span><span>${esc(s.t)}</span>${s.fix ? `<button data-fix="${n}">${esc(s.fix[0])}</button>` : ''}${s.goto ? `<button class="link" data-show="${n}">Pokaż</button>` : ''}<span class="where">${esc(s.w || '')}</span></div>`).join('')}</footer></div>`
  if (bad && ui.at !== 'scripts') $('#says').insertAdjacentHTML('beforeend', `<div class="say"><span class="dot bad"></span><span>Skrypty mają błędy: ${bad}. Gra z nimi nie ruszy.</span><button class="link" data-tab="scripts">Pokaż</button></div>`)
  document.querySelectorAll('#left,#right,.split>div').forEach((e, n) => { e.scrollTop = scroll[n] || 0 })
  if (keep && document.getElementById(keep)) document.getElementById(keep).focus()
}

// ---- dialogs
const dialog = (title, body, foot) => { $('#dialog').innerHTML = `<header>${title}</header><div class="in">${body}</div><footer>${foot}</footer>`; $('#dialog').showModal() }
let draftJob
function newJob() {
  dialog('Nowa misja', `<div class="jobs">${Object.entries(JOBS).map(([k, j]) => `<button data-job="${k}" aria-pressed="${draftJob === k}"><b>${j[0]}</b><span class="muted">${j[1]}</span></button>`).join('')}</div>
    ${field('Nazwa', `<input id="jobname" value="${JOBS[draftJob][0]} ${doc.missions.length + 1}">`)}<div class="pair">${field('Telefon stoi w', picks('jobphone', Object.entries(doc.places).map(([p, d]) => [p, d[0]]), 'place_near_2'))}${field('Nagroda ($)', '<input id="jobcash" type="number" value="25000">')}</div>
    <p class="muted">Powstanie działająca misja z bloków. Wszystko zmienisz później.</p>`, '<button data-do="close">Anuluj</button><button class="primary" data-do="makejob">Utwórz misję</button>')
}

const plans = ['a', 'b', 'c']
const ACTIONS = {
  notes: () => dialog('Co się zmienia: ' + (TABS[ui.at] || 'ekran startowy'), `<ul>${NOTES[ui.at].map(n => `<li>${n}</li>`).join('')}</ul>`, '<button class="primary" data-do="close">Zamknij</button>'),
  theme: () => document.body.classList.toggle('light'),
  reset: () => { doc = fresh(); past = []; future = []; saved = true; Object.assign(ui, {at: 'start', block: 5, mission: 0, pick: null, playing: false, menu: false, place: 'place_near_1'}); draw() },
  close: () => $('#dialog').close(), home: () => { ui.at = 'start'; draw() }, save: () => { saved = true; draw(); toast('Zapisano projekt') },
  undo: () => step(past, future), redo: () => step(future, past), menu: () => { ui.menu = !ui.menu; draw() },
  newproject: () => { doc = fresh(); doc.missions = [{name: 'Pierwsza misja', phone: 'place_near_1', blocks: [B('msg', ['Pierwsza misja'])]}]; ui.name = 'Nowy projekt'; ui.block = 1; ui.at = 'level'; past = []; saved = false; draw() },
  play: () => {
    if (!ui.playing && faults().some(f => f.bad)) { ui.at = 'scripts'; draw(); return toast('Najpierw popraw błędy zaznaczone na dole') }
    ui.playing = !ui.playing; draw(); if (ui.playing) toast('Tu startuje gra w osobnym oknie, z Twoim poziomem')
  },
  dice: () => { $('#seed').value = Math.floor(Math.random() * 1e6) },
  generate: () => change(() => { doc.seed = $('#seed').value; doc.plan = doc.seed === '2' ? 'a' : plans[(plans.indexOf(doc.plan) + 1) % 3]; toast('Poziom gotowy. Makieta ma tylko trzy mapy na zmianę') }),
  addplace: () => change(() => { let n = 1; while (doc.places['moje_' + n]) n++; doc.places['moje_' + n] = ['Moje miejsce ' + n, 128, 128]; ui.place = 'moje_' + n }),
  see3d: () => { ui.at = 'world'; draw() }, gaps: () => change(() => { doc.gaps = 0 }),
  phone: () => { ui.at = 'level'; ui.place = mission().phone; draw() },
  pick: e => { ui.pick = +e.dataset.i; draw() }, nopick: () => { ui.pick = null; draw() },
  delblock: () => { const at = find(ui.block); if (at) change(() => { at.list.splice(at.n, 1); const next = at.list[Math.min(at.n, at.list.length - 1)]; ui.block = next ? next.id : 0 }) },
  newjob: () => { draftJob = 'target'; newJob() },
  makejob: () => {
    const name = $('#jobname').value.trim() || 'Nowa misja', phone = $('#jobphone').value, cash = +$('#jobcash').value || 0
    $('#dialog').close()
    change(() => { const blocks = JOBS[draftJob][2](); walk(blocks, b => { if (b.k === 'score') b.a[0] = cash; if (b.k === 'char' && b.a[0] === 'guard') b.a[3] = 1.5 }); blocks[0].a[0] = name; doc.places[phone][3] = 'job'; doc.missions.push({name, phone, blocks}); ui.mission = doc.missions.length - 1; ui.block = blocks[0].id })
  }}

function insert(kind, where) {
  change(() => {
    const b = B(kind, [...KINDS[kind].d]), at = where || find(ui.block)
    if (KINDS[kind].f[0][0] === 'char' && people().length) b.a[0] = people()[0]
    if (!at) mission().blocks.push(b)
    else if (where) at.list.splice(at.n, 0, b)
    else if (at.b.body && !at.b.body.length) at.b.body.push(b)
    else at.list.splice(at.n + 1, 0, b)
    ui.block = b.id
  })
}
document.addEventListener('click', e => {
  const t = e.target.closest('button,[data-block],[data-line],polygon,[data-pickmap]')
  if (ui.menu && !(t && t.dataset.do === 'menu') && !(t && t.dataset.from)) { ui.menu = false; if (!t) return draw() }
  if (!t) return
  const d = t.dataset
  if (ui.pick !== null && t.closest('.pick') && !d.do) {
    const sheet = t.closest('.sheet'), i = ui.pick, at = find(ui.block)
    if (!sheet || !at) return
    const r = sheet.getBoundingClientRect(), x = Math.floor((e.clientX - r.left) / r.width * 256) + .5, y = Math.floor((e.clientY - r.top) / r.height * 256) + .5
    ui.pick = null
    return change(() => { let id = d.pin; if (!id) { let n = 1; while (doc.places['moje_' + n]) n++; id = 'moje_' + n; doc.places[id] = ['Moje miejsce ' + n, x, y] } at.b.a[i] = id })
  }
  if (d.do) return ACTIONS[d.do](t)
  if (d.soon) return toast(d.soon)
  if (d.open) { doc = fresh(); past = []; future = []; saved = true; doc.plan = d.open; if (d.open === 'b') ['delivery', 'race'].forEach(j => doc.missions.push({name: JOBS[j][0], phone: j === 'race' ? 'place_near_3' : 'place_near_2', blocks: JOBS[j][2]()})); ui.name = d.name; ui.mission = 0; ui.block = 5; ui.at = 'level'; return draw() }
  if (d.tab) { ui.at = d.tab; ui.pick = null; return draw() }
  if (d.from) { ui.menu = false; ui.playing = false; return ACTIONS.play() }
  if (d.set) {
    const v = d.set === 'turn' ? +d.v : d.v
    if (d.set === 'view' || d.set === 'model') { ui[d.set] = v; return draw() }
    return change(() => { if (d.set === 'turn') doc.faces[ui.face].turn = v; else doc[d.set] = v })
  }
  if (d.pin) { ui.place = d.pin; return draw() }
  if (d.place) { ui.place = d.place; return draw() }
  if (d.goto) { ui.at = 'scripts'; ui.mission = +d.goto; if (d.id) ui.block = +d.id; return draw() }
  if (d.tile) return change(() => { doc.faces[ui.face].tile = +d.tile })
  if (d.face) { ui.face = +d.face; return draw() }
  if (d.mission) { ui.mission = +d.mission; ui.block = mission().blocks[0] ? mission().blocks[0].id : 0; return draw() }
  if (d.new) return insert(d.new)
  if (d.block || +d.line) { ui.block = +(d.block || d.line); return draw() }
  if (d.car) { ui.car = +d.car; draw(); return +d.car ? toast('Makieta ma podgląd 3D tylko dla Romero') : 0 }
  if (d.job) { draftJob = d.job; return newJob2() }
  if (d.show) { const f = VIEWS.scripts.says()[+d.show].goto; ui.mission = f.m; ui.block = f.id; return draw() }
  if (d.fix) { const f = VIEWS[ui.at].says()[+d.fix].fix[1]; return f === 'gaps' ? ACTIONS.gaps() : change(() => f.fix[1]()) }
})
const newJob2 = () => { $('#dialog').close(); newJob() }
document.addEventListener('change', e => {
  const t = e.target, d = t.dataset
  if (/^f\d$/.test(t.id)) { const at = find(ui.block), i = +t.id[1], num = t.type === 'number'; return change(() => {
    if (KINDS[at.b.k].f[i][0] === 'name') { const was = at.b.a[i]; walk(mission().blocks, b => KINDS[b.k].f.forEach(([type], n) => { if (type === 'char' && b.a[n] === was) b.a[n] = t.value })) }
    at.b.a[i] = num ? +t.value : t.value }) }
  if (d.placeField) return change(() => { doc.places[ui.place][+d.placeField] = +d.placeField ? Math.min(255.5, Math.max(.5, +t.value)) : t.value })
  if (d.flag) return change(() => { doc.faces[ui.face][d.flag] = +t.checked })
  if (d.slide) { saved = false; return draw() }
  if (t.id === 'family') return change(() => { const f = {'lata 40.': [325, 63, 65, 62, 40, 70], 'lata 50.': [315, 57, 64, 60, 53, 60], sportowe: [268, 50, 64, 66, 58, 66], garbus: [335, 52, 60, 56, 42, 60], furgon: [410, 60, 75, 78, 68, 62], terenowe: [360, 70, 72, 70, 66, 80]}[t.value]; Object.assign(doc.car, {family: t.value, H: f[0], nose: f[1], cowl: f[2], boot: f[3], tail: f[4], wheel: f[5]}) })
})
document.addEventListener('input', e => {
  const d = e.target.dataset, q = e.target.value.toLowerCase()
  if (d.slide) { doc.car[d.slide] = +e.target.value; e.target.closest('.field').querySelector('output').textContent = e.target.value + (/H|wheel/.test(d.slide) ? '' : '%'); $('.draft').outerHTML = draft() }
  if ('find' in d) e.target.parentNode.querySelectorAll('.pal button,.list button').forEach(b => { b.hidden = !b.textContent.toLowerCase().includes(q); b.style.display = b.hidden ? 'none' : '' })
  if ('tilefind' in d) document.querySelectorAll('.tiles button').forEach(b => { b.style.display = b.title.toLowerCase().includes(q) ? '' : 'none' })
})
// a pin is dragged; a slider's old value is kept for undo
let drag = null
document.addEventListener('pointerdown', e => {
  if (e.target.dataset && e.target.dataset.slide) { past.push(JSON.stringify(doc)); future = []; saved = false }
  const pin = e.target.closest('[data-pin]')
  if (pin && ui.pick === null) { drag = {id: pin.dataset.pin, pin, was: JSON.stringify(doc), box: pin.parentNode.getBoundingClientRect()}; pin.setPointerCapture(e.pointerId) }
})
document.addEventListener('pointermove', e => {
  if (!drag) return
  const r = drag.box, at = (v, a, b) => Math.min(255.5, Math.max(.5, Math.floor((v - a) / b * 256) + .5)), p = doc.places[drag.id]
  if (!drag.moved && Math.hypot(e.movementX, e.movementY) < 1) return
  drag.moved = true; p[1] = at(e.clientX, r.left, r.width); p[2] = at(e.clientY, r.top, r.height)
  drag.pin.style.left = p[1] / 2.56 + '%'; drag.pin.style.top = p[2] / 2.56 + '%'
})
document.addEventListener('pointerup', () => { if (!drag) return; const d = drag; drag = null; ui.place = d.id; if (d.moved) { past.push(d.was); future = []; saved = false } draw() })
// blocks are dragged: a new one from the list, or one from the mission
let carried = null
document.addEventListener('dragstart', e => { const t = e.target.closest && e.target.closest('[data-block],[data-new]'); if (t) { carried = t.dataset; e.dataTransfer.setData('text/plain', ''); e.dataTransfer.effectAllowed = 'move' } })
const clear = () => document.querySelectorAll('.drop').forEach(x => x.classList.remove('drop'))
document.addEventListener('dragover', e => { clear(); const t = carried && e.target.closest('[data-block]'); if (t) { e.preventDefault(); t.classList.add('drop') } })
document.addEventListener('dragend', () => { carried = null; clear() })
document.addEventListener('drop', e => {
  const t = carried && e.target.closest('[data-block]')
  if (!t) return
  e.preventDefault()
  const to = +t.dataset.block, c = carried
  carried = null
  if (c.new) return insert(c.new, find(to))
  const id = +c.block, from = find(id)
  if (id === to || from.b.body && find(to, from.b.body)) return clear()
  change(() => { from.list.splice(from.n, 1); const at = find(to); at.list.splice(at.n, 0, from.b); ui.block = id })
})
document.addEventListener('keydown', e => {
  if (ui.at === 'start' || $('#dialog').open) return
  const typing = /INPUT|SELECT/.test(e.target.tagName), key = e.key
  const hit = fn => { e.preventDefault(); fn() }
  if (/^F[1-4]$/.test(key)) hit(() => { ui.at = Object.keys(TABS)[key[1] - 1]; ui.pick = null; draw() })
  else if (key === 'F5') hit(ACTIONS.play)
  else if (e.ctrlKey && key.toLowerCase() === 's') hit(ACTIONS.save)
  else if (e.ctrlKey && key.toLowerCase() === 'z' && !typing) hit(e.shiftKey ? ACTIONS.redo : ACTIONS.undo)
  else if (key === 'Escape' && ui.pick !== null) hit(ACTIONS.nopick)
  else if (ui.at === 'scripts' && !typing && ui.pick === null) {
    const at = find(ui.block)
    if (key === 'Delete') hit(ACTIONS.delblock)
    else if (key === 'Enter' && e.target.dataset.block) hit(() => { ui.block = +e.target.dataset.block; draw() })
    else if (e.altKey && at && /^Arrow(Up|Down)$/.test(key)) hit(() => { const n = at.n + (key === 'ArrowUp' ? -1 : 1); if (n >= 0 && n < at.list.length) change(() => { at.list.splice(at.n, 1); at.list.splice(n, 0, at.b) }) })
  }
})
draw()
