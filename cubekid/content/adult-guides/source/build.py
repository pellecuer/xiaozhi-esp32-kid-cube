import json, sys, html, pathlib
OUT = pathlib.Path(sys.argv[1])

I = {  # simple line icons, 24x24, stroke currentColor
 'target':'<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="5"/><circle cx="12" cy="12" r="1.5" fill="currentColor"/>',
 'clock':'<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
 'hand':'<circle cx="12" cy="7" r="4"/><path d="M4 21c0-4.5 3.5-8 8-8s8 3.5 8 8"/>',
 'eye':'<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>',
 'yes':'<circle cx="12" cy="12" r="9"/><path d="M8 12.5l3 3 5-6"/>',
 'no':'<circle cx="12" cy="12" r="9"/><path d="M9 9l6 6M15 9l-6 6"/>',
 'duo':'<circle cx="8" cy="8" r="3"/><circle cx="17" cy="9" r="2.4"/><path d="M2.5 20c0-3.5 2.5-6 5.5-6s5.5 2.5 5.5 6M13.5 20c.3-3 1.6-5 3.5-5s3.6 2 4 5"/>',
 'leaf':'<path d="M5 19c0-9 6-14 15-14 0 9-5 15-14 15"/><path d="M5 19l8-8"/>',
 'pen':'<path d="M4 20l1-4L16 5l3 3L8 19z"/><path d="M14 7l3 3"/>',
 'idea':'<path d="M9 18h6M10 21h4"/><path d="M12 3a6 6 0 0 0-3.5 10.9c.6.5 1 1.2 1 2.1h5c0-.9.4-1.6 1-2.1A6 6 0 0 0 12 3z"/>',
 'shield':'<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/><path d="M9 12l2 2 4-4"/>',
}
def ic(name, size=18, sw=1.8):
    return f'<svg viewBox="0 0 24 24" width="{size}" height="{size}" fill="none" stroke="currentColor" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round">{I[name]}</svg>'

HERO = {
 'shop':'<path d="M10 34h60l-6-16H16z"/><path d="M10 34c0 5 4 8 8.5 8S27 39 27 34c0 5 4 8 8.5 8S44 39 44 34c0 5 4 8 8.5 8S61 39 61 34c0 5 4 8 9 8"/><path d="M16 42v30h48V42"/><rect x="24" y="52" width="14" height="20"/><rect x="45" y="52" width="13" height="10"/><circle cx="88" cy="60" r="11"/><text x="82.5" y="65.5" font-size="15" fill="currentColor" stroke="none" font-family="Inter" font-weight="700">€</text><circle cx="94" cy="36" r="8"/><text x="90" y="40.5" font-size="11" fill="currentColor" stroke="none" font-family="Inter" font-weight="700">€</text>',
 'bowl':'<path d="M12 46h70c0 16-15 28-35 28S12 62 12 46z"/><path d="M6 46h82"/><path d="M62 40L80 8"/><path d="M80 8c6 2 9 8 6 13-3 4-8 4-11 2"/><path d="M28 40c0-6 6-10 12-8 3-6 12-6 15 0"/><circle cx="96" cy="30" r="5"/><circle cx="100" cy="50" r="4"/>',
 'lock':'<rect x="16" y="34" width="46" height="38" rx="6"/><path d="M26 34V24a13 13 0 0 1 26 0v10"/><circle cx="39" cy="50" r="4"/><path d="M39 54v8"/><path d="M74 20h20M74 32h14M74 44h22M74 56h10"/><text x="76" y="76" font-size="14" fill="currentColor" stroke="none" font-family="JetBrains Mono" font-weight="700">A=7</text>',
}

F = json.load(open(sys.argv[2]))

CSS = open(sys.argv[3]).read()

def nb(t):
    import re
    t=re.sub(r' ([?!:;»])','\u202f\\1',t)
    return re.sub(r'« ','«\u202f',t)
def page(f):
    f={k:(nb(v) if isinstance(v,str) else [nb(x) if isinstance(x,str) else [nb(y) for y in x] for x in v] if isinstance(v,list) else v) for k,v in f.items()}
    c = f['color']; s = f['soft']
    lv = ''.join(f'<div class="lv"><b>{k}</b><span>{html.escape(v)}</span></div>' for k,v in f['levels'])
    look = ''.join(f'<li>{html.escape(x)}</li>' for x in f['look'])
    say = ''.join(f'<div class="bub yes">{ic("yes",16)}<span>«\u202f{html.escape(x)}\u202f»</span></div>' for x in f['say'])
    avoid = ''.join(f'<div class="bub no">{ic("no",16)}<span>{html.escape(x)}</span></div>' for x in f['avoid'])
    after = ''.join(f'<div class="chip">{ic("leaf",15)}<span>{html.escape(x)}</span></div>' for x in f['after'])
    safety = f'<div class="safety">{ic("shield",16)}<span>{html.escape(f["safety"])}</span></div>' if f.get('safety') else ''
    return f'''<!DOCTYPE html><html lang="fr"><head><meta charset="utf-8"><style>{CSS}</style></head>
<body style="--c:{c};--s:{s}"><div class="page">
<header><div class="ht"><div class="tag">Fiche adulte · {html.escape(f['tag'])}</div>
<h1>{html.escape(f['title'])}</h1><p class="sub">{html.escape(f['tagline'])}</p></div>
<svg class="hero" viewBox="0 0 110 84" fill="none" stroke="currentColor" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round">{HERO[f['hero']]}</svg></header>

<section class="tiles">
 <div class="tile">{ic('target',22)}<h3>Le but</h3><p>{html.escape(f['goal'])}</p></div>
 <div class="tile">{ic('clock',22)}<h3>Préparer · {html.escape(f['prep_time'])}</h3><p>{html.escape(f['prep'])}</p></div>
 <div class="tile accent">{ic('hand',22)}<h3>Votre rôle</h3><p>{html.escape(f['role'])}</p></div>
</section>

<section class="levels"><div class="lh">À l'école</div>{lv}</section>

<section class="talk">
 <div class="col"><h2>{ic('yes',18)} On dit</h2>{say}</div>
 <div class="col muted"><h2>{ic('no',18)} On évite</h2>{avoid}</div>
</section>

<section class="row2">
 <div class="card"><h2>{ic('eye',18)} Pendant le jeu, je regarde</h2><ul>{look}</ul>
  <div class="tip">{ic('idea',16)}<span>{html.escape(f['tip'])}</span></div></div>
 <div class="card duo"><h2>{ic('duo',18)} À deux</h2><p>{html.escape(f['duo'])}</p>{safety}</div>
</section>

<section class="after"><h2>{ic('leaf',18)} Et après, sans écran</h2><div class="chips">{after}</div></section>

<section class="fill"><h2>{ic('pen',18)} Notre moment <small>à remplir ensemble, si vous voulez</small></h2>
 <div class="ln"><span>Le</span><i></i><span>avec</span><i></i></div>
 <div class="ln"><span>Ce qui nous a fait sourire</span><i></i></div>
 <div class="ln"><span>La prochaine fois, on essaie</span><i></i></div>
</section>
<footer>Cette page reste à la maison : rien n'est noté ni envoyé. · La fiche de l'enfant se corrige seule : laissez chercher.</footer>
</div></body></html>'''

OUT.mkdir(parents=True, exist_ok=True)
for f in F:
    (OUT/f"{f['slug']}.html").write_text(page(f))
print('ok')
