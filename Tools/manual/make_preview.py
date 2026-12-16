#!/usr/bin/env python3
"""Lays a workshop manual out as a book to read in a browser: the preview of the in-game book.

Reads build/manual/<kind>/data.json (manual_data.py) and the pictures render_manual.py made, crops each picture
to what is in it, lays it on the page's paper, and writes build/manual/<kind>/book/index.html with its pictures
beside it in img/. The page breaks itself into book pages in the browser (the same flow the game's book will use).

Usage: python3 Tools/manual/make_preview.py build/manual/scout
"""
import html, json, os, re, sys
from PIL import Image

PAPER = (241, 239, 232)
E = html.escape


def crop_to_paper(src, dst, margin=0.04, bg=PAPER, quality=84, max_w=1100):
    """Crops a transparent render to what is in it, lays it on paper, saves a JPEG. Returns (w, h, box)."""
    im = Image.open(src).convert('RGBA')
    W, H = im.size
    box = im.getchannel('A').point(lambda a: 255 if a > 8 else 0).getbbox() or (0, 0, W, H)
    mx, my = int((box[2] - box[0]) * margin) + 6, int((box[3] - box[1]) * margin) + 6
    box = (max(0, box[0] - mx), max(0, box[1] - my), min(W, box[2] + mx), min(H, box[3] + my))
    im = im.crop(box)
    if bg is not None:
        g = Image.new('RGBA', im.size, (*bg, 255))
        g.alpha_composite(im)
        im = g.convert('RGB')
    if im.size[0] > max_w:
        im = im.resize((max_w, round(im.size[1] * max_w / im.size[0])), Image.LANCZOS)
    if dst.endswith('.png'):
        im.save(dst, optimize=True)
    else:
        im.save(dst, quality=quality, optimize=True, progressive=True)
    return im.size[0], im.size[1], (box[0] / W, box[1] / H, box[2] / W, box[3] / H)


def remap(pt, box):
    x0, y0, x1, y1 = box
    return [(pt[0] - x0) / (x1 - x0), (pt[1] - y0) / (y1 - y0)]


# ---- The truck is "it", never "she" (the person's rule for every manual). Game text is written with "she", so
# every word of the book goes through this on the way out. "her" before a noun is "its"; "her" as the object
# (turn her over, let her cool, tow her back) is "it".
OBJ_NEXT = set("""in into and or but over after where up once a an till until ticking at from back to home sit cool cold
going gently too plenty on as for running stopped takes lit dry off out down with through round by again when while
so then the hard still fast slowly now first before warm run gets is has was will would can could should might be
stand stands rest rests""".split())
_WORD = re.compile(r"\b(she's|She's|she|She|herself|Herself|hers|Hers|her|Her)\b(\s+([A-Za-z']+))?")


def _it(m):
    w, gap, nxt = m.group(1), m.group(2) or '', m.group(3) or ''
    cap = w[0].isupper()
    low = w.lower()
    if low == "she's":
        r = "it's"
    elif low == 'she':
        r = 'it'
    elif low == 'herself':
        r = 'itself'
    elif low == 'hers':
        r = 'its own'
    elif cap:   # a sentence starting "Her ..." is always "Its ..."
        r = 'its'
    elif not nxt or nxt.lower() in OBJ_NEXT:
        r = 'it'
    else:
        r = 'its'
    return (r[0].upper() + r[1:] if cap else r) + gap


def it_not_her(text):
    """Turns she/her into it/its in the words of a piece of HTML, leaving tags alone."""
    parts = re.split(r'(<[^>]*>)', text)
    return ''.join(x if x.startswith('<') else _WORD.sub(_it, x) for x in parts)


KEYS = {'spanner': '2', 'screwdriver': '3', 'jack': '4', '': '1'}


def kbd(k):
    return f'<kbd>{E(k)}</kbd>'


def main(root):
    data = json.load(open(os.path.join(root, 'data.json')))
    src = os.path.join(root, 'img')
    out = os.path.join(root, 'book')
    os.makedirs(os.path.join(out, 'img'), exist_ok=True)
    callouts = json.load(open(os.path.join(src, 'callouts.json'))) if os.path.exists(os.path.join(src, 'callouts.json')) else {}
    jobs = data['jobs']
    chapters = data['chapters']
    labels = {}
    for j in jobs.values():
        for pid, lab in zip(j['parts'], j['labels']):
            labels[pid] = lab
    for u in data['upgrades']:
        labels[u['id']] = u['label']
    pics = {}

    def pic(name, bg=PAPER, fmt='jpg', margin=0.04, max_w=1100):
        p = os.path.join(src, name + '.png')
        if not os.path.exists(p):
            return None
        dst = f'img/{name}.{fmt}'
        w, h, box = crop_to_paper(p, os.path.join(out, dst), margin, bg, max_w=max_w)
        pics[name] = dict(src=dst, w=w, h=h, box=box)
        return pics[name]

    def figure(name, caption, cls='', calls=None, bg=PAPER, pins=None):
        p = pic(name, bg)
        if not p:
            return f'<figure class="fig missing {cls}"><div class="todo">Picture to come</div><figcaption>{caption}</figcaption></figure>'
        marks = ''
        if calls:
            dots = []
            for n, (pid, pt) in enumerate(calls, start=1):
                x, y = remap(pt, p['box'])
                if not (0 <= x <= 1 and 0 <= y <= 1):
                    continue
                # label pushed out from the middle, with a leader line back to the part
                dx, dy = x - 0.5, y - 0.5
                d = max((dx * dx + dy * dy) ** 0.5, 0.05)
                lx, ly = min(0.97, max(0.03, x + dx / d * 0.07)), min(0.95, max(0.05, y + dy / d * 0.07))
                home = ''
                if len(pt) == 4:
                    hx, hy = remap(pt[2:], p['box'])
                    if 0 <= hx <= 1 and 0 <= hy <= 1:
                        home = (f'<line class="home" x1="{x*100:.1f}%" y1="{y*100:.1f}%" x2="{hx*100:.1f}%" y2="{hy*100:.1f}%"/>'
                                f'<circle class="home" cx="{hx*100:.1f}%" cy="{hy*100:.1f}%" r="2.6"/>')
                dots.append(home + f'<line x1="{x*100:.1f}%" y1="{y*100:.1f}%" x2="{lx*100:.1f}%" y2="{ly*100:.1f}%"/>'
                            f'<circle cx="{x*100:.1f}%" cy="{y*100:.1f}%" r="2.2"/>'
                            f'<g class="tag"><circle cx="{lx*100:.1f}%" cy="{ly*100:.1f}%" r="9"/>'
                            f'<text x="{lx*100:.1f}%" y="{ly*100:.1f}%" dy="3.6">{n}</text></g>')
            marks = f'<svg class="calls" aria-hidden="true">{"".join(dots)}</svg>'
        if pins:
            # Its fixing points: a ring on each bolt or screw (dashed where the part itself hides it).
            rings = []
            for x0, y0, seen in pins:
                x, y = remap((x0, y0), p['box'])
                if 0 <= x <= 1 and 0 <= y <= 1:
                    rings.append(f'<circle class="{"pin" if seen else "pin hid"}" cx="{x*100:.1f}%" cy="{y*100:.1f}%" r="5.5"/>'
                                 f'<circle class="pin-dot" cx="{x*100:.1f}%" cy="{y*100:.1f}%" r="1.3"/>')
            marks += f'<svg class="pins" aria-hidden="true">{"".join(rings)}</svg>'
        return (f'<figure class="fig {cls}"><div class="frame" style="aspect-ratio:{p["w"]}/{p["h"]}">'
                f'<img src="{p["src"]}" width="{p["w"]}" height="{p["h"]}" alt="{E(caption)}" loading="lazy">{marks}</div>'
                f'<figcaption>{caption}</figcaption></figure>')

    blocks = []   # (chapter id or '', html, flags)

    def add(ch, h, brk=False, keep=False, anchor=None, cls=''):
        blocks.append(dict(ch=ch, html=h, brk=brk, keep=keep, anchor=anchor, cls=cls))

    def jref(jid):
        j = jobs[jid]
        return f'<a class="jref" data-goto="job-{jid}">{E(j["title"])} <span>{j["number"]}</span></a>'

    name = data['name']
    sim = data['sim']
    torque = data['sim']['torque']
    peak = max(torque, key=lambda t: t[1]) if torque else (0, 0)
    trailer, tracked, fuel = data.get('trailer'), data.get('tracked'), data.get('fuel', '')
    about = re.sub(r'\s*\(.*?\)', '', data.get('about', name).split(':', 1)[-1]).strip()
    # The description up to its first comma ("four-door wagon, V8 diesel"): the engine words follow it.
    about = about.split(',', 1)[0].strip()
    name_words = [w for w in name.split() if not re.fullmatch(r'[IVX]+', w)]   # "Carrick Surveyor III" -> "The Surveyor"
    short = 'trailer' if trailer else name_words[-1]
    It = 'The ' + short          # "The Scout", "The trailer"
    wheel_job = next((j for j in jobs.values() if j['id'] == 'wheels'), None)
    code = ''.join(w[0] for w in name_words[:2]).upper()

    # ---------------------------------------------------------------- front matter
    cover = pic('cover', bg=None, fmt='png', margin=0.02)
    add('', '', brk=True, anchor='cover', cls='cover')
    add('', f'''<div class="title-page">
      <p class="series">Dead Iron shed manuals</p>
      <h1>{E(name)}</h1>
      <p class="sub">Taking it apart, putting it right and making it better: every working part of the {E(about)}{((" and " if " with " in about else " with ") + E(data["engineWords"])) if not trailer and data.get("engineWords") else ""}, chapter by chapter.</p>
      {figure("side", "The left side, drawn from the parts the game builds it from.", "plain")}
      <dl class="imprint"><div><dt>Covers</dt><dd>{len(jobs)} jobs on {sum(len(j["parts"]) for j in jobs.values())} parts, {data["faultCount"]} faults, {len(data["upgrades"])} upgrades</dd></div>
      <div><dt>Leaves out</dt><dd>Body panels{": doors, wings, bonnet, roof and screen" if not trailer else ": floor, sides, roof and doors"}</dd></div>
      <div><dt>Written from</dt><dd>Its own parts register, torque rules and fault charts</dd></div></dl>
    </div>''', brk=True, anchor='title')

    # Contents (filled with page numbers once the book is laid out)
    toc = ['<h2 class="ch-h">Contents</h2><ol class="toc">']
    front = [('using', 'Using this book'), ('glance', f'{It} at a glance'), ('tools', 'Tools for the job'),
             ('torque', 'Torque settings'), ('lifting', 'Lifting and holding it'), ('servicing', 'Routine servicing')]
    for a, t in front:
        toc.append(f'<li class="toc-front"><a data-goto="{a}">{t}</a><span class="pg" data-pg="{a}"></span></li>')
    for ch in chapters:
        toc.append(f'<li class="toc-ch"><a data-goto="ch-{ch["id"]}"><b>{ch["number"]}</b> {E(ch["title"])}</a>'
                   f'<span class="pg" data-pg="ch-{ch["id"]}"></span></li>')
        for jid in ch['jobs']:
            j = jobs[jid]
            toc.append(f'<li class="toc-job"><a data-goto="job-{jid}"><b>{j["number"]}</b> {E(j["title"])}</a>'
                       f'<span class="pg" data-pg="job-{jid}"></span></li>')
    n = len(chapters)
    tail = [('ch-faults', 'Fault finding'), ('ch-upgrades', 'Upgrades')] + ([('ch-diesel', 'Diesel conversion')] if data['diesel'] else []) \
        + [('manifest', 'Parts manifest'), ('index', 'Parts index')]
    for a, t in tail:
        n += 1
        toc.append(f'<li class="toc-ch"><a data-goto="{a}"><b>{n}</b> {t}</a><span class="pg" data-pg="{a}"></span></li>')
    toc.append('</ol>')
    # split the contents into blocks of lines so they flow over pages
    lines = toc[1:-1]
    add('', toc[0], brk=True, anchor='contents', keep=True)
    for i in range(0, len(lines), 6):
        add('', '<ol class="toc">' + ''.join(lines[i:i + 6]) + '</ol>')

    add('', '<h2 class="ch-h">Using this book</h2>', brk=True, anchor='using', keep=True)
    add('', '''<p class="lede">Each job is the whole of one part: where it sits, what has to come off first, how it comes
      off and goes back, the torque its bolts want, and every fault the game can give it, with the fault-finding board's
      tests that point at it. Nothing here is made up for the book: it is written from the same lists the game runs on,
      so a job done by the book is a job done right.</p>''')
    add('', '''<div class="keybox"><h4>How a job page reads</h4><dl class="legend">
      <div><dt><span class="badge">Bonnet</span></dt><dd>Only got at with the bonnet open (left click it).</dd></div>
      <div><dt><span class="badge">Jack</span></dt><dd>A wheel comes off first: jack that corner clear.</dd></div>
      <div><dt><span class="badge hot">Crane</span></dt><dd>Over 150 kg, or lifted at its eye: the engine crane takes it.</dd></div>
      <div><dt><span class="badge">2 hands</span></dt><dd>Over 20 kg: carried in both hands.</dd></div>
      <div><dt><span class="nm">50 Nm</span></dt><dd>What the bolts there are done up to with the torque wrench.</dd></div>
      <div><dt><span class="fig-dot"></span></dt><dd>In the pictures, the part the job is about is drawn in orange.</dd></div>
      </dl></div>''')
    add('', f'''<div class="keybox"><h4>Hands and tools</h4><table class="keys">
      <tr><td>{kbd("1")}</td><td>Hands: a left click takes a part off or picks it up; the next left click puts it down at the orange square.</td></tr>
      <tr><td>{kbd("2")}</td><td>Torque wrench: hold left mouse on a green ring to undo a bolt; hold right mouse on an amber ring to do it up. The mouse wheel sets the torque; it beeps when it gets there.</td></tr>
      <tr><td>{kbd("3")}</td><td>Screwdriver: the same, for screws.</td></tr>
      <tr><td>{kbd("4")}</td><td>Jack: {kbd("E")} sets it under the truck or takes it away; hold left mouse to pump up, right mouse to let down.</td></tr>
      <tr><td>{kbd("1")}</td><td>Engine crane: left click its handle to take hold, left click elsewhere to let go. Mouse wheel up pumps the boom; left click on the hook hooks a lifting eye.</td></tr>
      </table><p class="small">Rings round the bolts: <b class="g">green</b> can be undone now, <b class="a">amber</b> is out and can go back, <b class="r">red</b> is in but slack (short of 90 % of its torque): it rattles until pulled up.</p></div>''')

    # At a glance
    add('', f'<h2 class="ch-h">{It} at a glance</h2>', brk=True, anchor='glance', keep=True)
    add('', figure('hero', f'The {E(name)} as it leaves the works.', 'wide'))
    rows = []
    if not trailer:
        gears = [g for g in sim['gears']['gears'] if g > 0]
        kit = 'carburettor and coil ignition' if fuel == 'petrol' else 'injection pump and glow plugs'
        Eng = data['engineWords'][4:] if data['engineWords'].startswith('the ') else data['engineWords']
        rows.append(('Engine', f'{E(Eng[0].upper() + Eng[1:])}, {kit}. {peak[1]} Nm at {peak[0]} rpm; ticks over at {sim["idle"]} rpm, runs out at {sim["maxRpm"]} rpm'))
        if not tracked:
            rows.append(('Gearbox', f'{len(gears)} forward and reverse, low range ({sim["gears"]["lowRange"]}:1), axles {sim["gears"]["axle"]}:1'))
        volts = 24 if max(sim['volts']) > 20 else 12
        rows.append(('Electrics', f'{volts} volt, {"dynamo and control box" if any(j["id"] == "charging" for j in jobs.values()) else "batteries and starter"}'))
    if data.get('axleCount'):
        rows.append(('Axles', f'{data["axleCount"]}, on leaf springs'))
    if any(j['id'] == 'drums' for j in jobs.values()):
        rows.append(('Brakes', 'Drums all round, hydraulic, with a hand brake on the rear'))
    if any(j['id'] == 'steeringBox' for j in jobs.values()):
        rows.append(('Steering', f'Steering box, {sim["steering"]["turns"]} turns lock to lock, {sim["steering"]["maxDeg"]}&deg; at the wheels'))
    if not tracked and data.get('wheelRadius'):
        rows.append(('Wheels', f'{data["wheels"] if isinstance(data["wheels"], int) else len(data["wheels"])}, {round(data["wheelRadius"]*2,2)} m across'))
    rows.append(('Weight', f'{data["mass"]:,} kg as it comes' + (f'; {data["allowance"]} kg of upgrades on top' if data.get('allowance') else '')))
    if not trailer:
        rows.append(('Fuel tank', f'{sim["fuel"]} litres of {fuel or "diesel"}'))
    rows.append(('Parts', f'{data["partCount"]} places a part comes off, {len(data["upgrades"])} of them for upgrades'))
    add('', '<table class="spec">' + ''.join(f'<tr><th>{a}</th><td>{b}</td></tr>' for a, b in rows) + '</table>')

    # Tools
    add('', '<h2 class="ch-h">Tools for the job</h2>', brk=True, anchor='tools', keep=True)
    add('', '<p class="lede">Everything the jobs and the board\'s tests use. The first four live on the hot bar; the rest go in the backpack and come out for a test.</p>')
    cells = []
    for t in data['tools']:
        p = pic('tool_' + t['id'], max_w=420)
        img = f'<img src="{p["src"]}" width="{p["w"]}" height="{p["h"]}" alt="" loading="lazy">' if p else '<div class="todo">Picture to come</div>'
        cells.append(f'<div class="tool">{img}<p><b>{E(t["name"])}</b>{(" " + kbd(t["key"])) if t["key"] else ""}</p></div>')
    add('', '<div class="tools">' + ''.join(cells) + '</div>')

    # Torque table
    add('', '<h2 class="ch-h">Torque settings</h2>', brk=True, anchor='torque', keep=True)
    add('', '<p class="lede">Set the wrench with the mouse wheel: 5 Nm a notch up to 100, then 10. A bolt done up short of nine tenths of its figure stays slack. Over-tight does no harm.</p>')
    rows = [(j['number'], j['title'], j['bolts'], j['torque']) for j in jobs.values() if j['torque']]
    for i in range(0, len(rows), 14):
        add('', '<table class="torque"><tr><th>Job</th><th>Part</th><th>Bolts</th><th>Nm</th></tr>' + ''.join(
            f'<tr><td>{a}</td><td>{E(b)}</td><td>{c}</td><td class="nm">{d}</td></tr>' for a, b, c, d in rows[i:i + 14]) + '</table>')
    add('', '<p class="small">Screws and parts held by hand have no torque figure: the screwdriver seats them.</p>')

    # Lifting
    add('', '<h2 class="ch-h">Lifting and holding it</h2>', brk=True, anchor='lifting', keep=True)
    add('', f'''<p class="lede">A wheel only comes off with its corner jacked clear, and nothing over 150 kg comes off in your hands.</p>
      <h4>Jacking a corner</h4><ol class="steps"><li>Jack ({kbd("4")}) in hand, look at the axle end just inboard of the tyre and press {kbd("E")} to set it.</li>
      <li>Hold left mouse to pump. The wheel is clear when it carries next to nothing.</li><li>Undo the {wheel_job["bolts"] if wheel_job else 5} wheel nuts with the torque wrench ({kbd("2")}) and lift the wheel off: {wheel_job["mass"] if wheel_job else 25:g} kg{", both hands" if wheel_job and wheel_job["twoHands"] else ""}{" (over 150 kg: the engine crane takes it)" if wheel_job and wheel_job["crane"] else ""}.</li>
      <li>Back on: nuts to 350 Nm, then hold right mouse to let the jack down and {kbd("E")} to take it away.</li></ol>
      <h4>Other places to jack</h4><p>Under the middle of each axle, and under each sill behind the front wheel or ahead of the back one.</p>
      <h4>The engine crane</h4><ol class="steps"><li>Left click the crane's handle to take hold and push it up; left click anywhere else lets go.</li>
      <li>Mouse wheel up pumps the boom a stroke at a time; down lets it back.</li>
      <li>Look at the hook and left click to hook the part's lifting eye. The engine and gearbox each have one on top.</li>
      <li>Pump up, then wheel the crane back with the part hanging. Lower it to the floor or a stand.</li></ol>''')

    # Servicing
    add('', '<h2 class="ch-h">Routine servicing</h2>', brk=True, anchor='servicing', keep=True)
    add('', f'''<p class="lede">Oil wears out in a few hours of running and coolant in about ten. Worn oil reads low on the gauge
      and wears the engine; run long past due, the rings go and it smokes blue. Topping up only mixes new with old.</p>
      <h4>Is it due?</h4><ul class="plain"><li><b>Oil:</b> draw the dipstick (bonnet open, left mouse). <i>Clean and golden</i>, <i>brown</i>, then <i>dark: due a change</i> and <i>black and thin: change it now</i>.</li>
      <li><b>Coolant:</b> radiator cap off. <i>Clean</i>, <i>dull</i>, then <i>going brown: due a flush</i> and <i>rusty brown</i>.</li></ul>
      <h4>Changing the oil</h4><ol class="steps"><li>Put a drain tub on the ground under the sump plug, at the bottom of the engine near its back. Lie down or use the creeper to see it.</li>
      <li>Torque wrench ({kbd("2")}) on the plug: hold left mouse to undo it. The oil runs into the tub.</li>
      <li>When it stops, put the plug back (left mouse with it in hand) with a new copper washer and do it up to 25 Nm.</li>
      <li>Oil filler cap off; pour fresh engine oil (5 litre cans) until the dipstick reads full.</li></ol>
      <h4>Flushing the coolant</h4><ol class="steps"><li>Drain tub under the brass tap at the bottom of the radiator, low on the left.</li>
      <li>Empty hands, left mouse on the tap: it opens. Click again to shut it once it is empty.</li><li>Cap off and fill with water until it is up in the neck.</li></ol>
      <h4>The waste</h4><p>Tip a full tub into a waste oil drum (hold left mouse at its funnel). Stand the drum on the yellow delivery spot: the parts van empties it when it calls.</p>''')

    # ---------------------------------------------------------------- chapters
    def remove_first(j):
        """The "Remove first" panel: everything that has to come off (or open, or be jacked) before this part
        can, in the game's own order (Sim/Manuals/Removal.h via manual_data.py)."""
        rows = []
        for g in j['removeFirst']:
            n = len(g['parts'])
            if g['how'] == 'tip':
                rows.append('Tip the cab forward: left click it.')
            elif g['how'] == 'open':
                rows.append(f'Open the {E(g["label"].lower())}: left click it.')
            elif g['how'] == 'jack':
                under = f'the {E(g["label"].lower())}' if n == 1 else ', '.join(E(x.lower()) for x in g['labels'])
                rows.append(f'Jack up the {"corner" if n == 1 else str(n) + " corners"} under {under} (jack {kbd("4")}, then {kbd("E")} at the axle end).')
            else:
                tool = {'spanner': 'torque wrench', 'screwdriver': 'screwdriver'}.get(g['tool'], 'by hand')
                count = f' &times;{n}' if n > 1 else ''
                crane = ', on the engine crane' if g['crane'] else ''
                # (a part with a job of its own links to it; a body panel or lamp is named)
                name = jref(g['job']) if g['job'] and g['job'] != j['id'] else E(g['label'])
                rows.append(f'{name}{count} <i>({tool}{crane})</i>')
        if not rows:
            return '<div class="first none"><p class="lbl">Remove first</p><p>Nothing: it can come straight off.</p></div>'
        return (f'<div class="first{" long" if len(rows) > 6 else ""}"><p class="lbl">Remove first, in this order</p><ol>'
                + ''.join(f'<li>{r}</li>' for r in rows) + '</ol></div>')

    def removal_steps(j):
        s = []
        if j['removeFirst']:
            s.append(f'Work down the <b>Remove first</b> list above, in its order: {len(j["removeSteps"])} '
                     f'{"thing" if len(j["removeSteps"]) == 1 else "things"} before this part is free.')
        many = len(j['parts']) > 1
        where = ' Lie down or use the creeper to reach it.' if not j['bonnet'] and not j['jack'] and j['id'] not in ('wheels',) else ''
        if j['fixing'] == 'bolts':
            nb = j['bolts']
            s.append(f'Torque wrench ({kbd("2")}) in hand: hold left mouse on each green ring to undo its {nb} '
                     f'{"bolt" if nb == 1 else "bolts"}{" (each nut)" if j["id"] == "wheels" else ""}. Each takes about 1.5 s, '
                     f'2 s on a wreck, and drops to the floor when it\'s out.{where}')
        elif j['fixing'] == 'screws':
            nb = j['bolts']
            s.append(f'Screwdriver ({kbd("3")}): hold left mouse on each of its {nb} {"screw" if nb == 1 else "screws"}.{where}')
        else:
            s.append(f'It comes off by hand: no tool.{where}')
        if j['crane']:
            s.append(f'At {j["mass"]:g} kg it is a crane job: hook the engine crane to the lifting eye on top, pump it up and wheel it clear.')
        else:
            s.append(f'Left click it to lift it off{" (both hands)" if j["twoHands"] else ""}; the next left click puts it down at the orange square.'
                     + (' It has a lifting eye on top if you would rather take it on the engine crane.' if j.get('eye') else ''))
        if many:
            s.append('The same at each: ' + ', '.join(E(l) for l in j['labels']) + '.')
        return s

    def refit_steps(j):
        s = ['Carry the part to the truck: its place glows green when you are close. Left click to set it on. It goes on loose, every bolt out.']
        if j['crane']:
            s = ['Hang it on the crane, wheel it in and let it down onto its mounts.']
        if j['supply']:
            s.append(f'Have a <b>{E(j["supply"]).lower()}</b> with you: it goes on with it.')
        if j['fixing'] == 'bolts':
            short = round(j['torque'] * 0.9)
            s.append(f'Set the wrench to <span class="nm">{j["torque"]} Nm</span> with the mouse wheel and hold right mouse on each '
                     f'amber ring until it beeps. Under {short} Nm a bolt stays slack and shows red: hold right mouse on it for a moment to pull it up.')
        elif j['fixing'] == 'screws':
            s.append(f'Screwdriver ({kbd("3")}): hold right mouse on each amber ring.')
        if j['before'] or j['jack']:
            s.append('Put back what came off first, the other way round.')
        return s

    for ch in chapters:
        cid = ch['id']
        add(cid, f'''<div class="ch-open"><span class="ch-no">{ch["number"]}</span><h2>{E(ch["title"])}</h2>
          <p>{E(ch["blurb"])}</p></div>''', brk=True, anchor='ch-' + cid)
        add(cid, figure('ch_' + cid, f'{E(ch["title"])}: where they sit, the bonnet off.', 'wide'))
        add(cid, '<ul class="ch-jobs">' + ''.join(f'<li>{jref(x)}</li>' for x in ch['jobs']) + '</ul>')
        calls = [(p, pt) for p, pt in callouts.get(cid, {}).items()]
        own = [c for c in calls if any(c[0] in jobs[x]['parts'] for x in ch['jobs'])]
        if own:
            key = []
            for n_, (pid, _) in enumerate(own, start=1):
                jid = next(x for x in ch['jobs'] if pid in jobs[x]['parts'])
                key.append(f'<li><b>{n_}</b> {E(labels.get(pid, pid))} <span>{jobs[jid]["number"]}</span></li>')
            add(cid, '<div class="drawing">' + figure('ex_' + cid, f'Fig. {ch["number"]}.0 &nbsp;{E(ch["title"])}, drawn apart.', 'wide', own)
                + '<ol class="key">' + ''.join(key) + '</ol></div>', brk=True)
        for jid in ch['jobs']:
            j = jobs[jid]
            badges = []
            if j['bonnet']:
                badges.append('<span class="badge">Bonnet</span>')
            if j['jack']:
                badges.append('<span class="badge">Jack</span>')
            if j['crane']:
                badges.append('<span class="badge hot">Crane</span>')
            elif j['twoHands']:
                badges.append('<span class="badge">2 hands</span>')
            tool = f'{E(j["toolName"])} {kbd(j["toolKey"])}'
            fix = {'bolts': 'bolts', 'screws': 'screws'}.get(j['fixing'], 'by hand')
            nfix = f'{j["bolts"]} {fix[:-1] if j["bolts"] == 1 else fix}' if j['fixing'] in ('bolts', 'screws') else 'By hand'
            each = f' each, &times;{len(j["parts"])}' if len(j['parts']) > 1 else ''
            add(cid, f'''<header class="job-h"><span class="job-no">Job {j["number"]}</span><h3>{E(j["title"])}</h3>
              <div class="badges">{"".join(badges)}</div></header>
              <dl class="strip"><div><dt>Tool</dt><dd>{tool}</dd></div><div><dt>Fixings</dt><dd>{nfix}{each}</dd></div>
              <div><dt>Torque</dt><dd class="nm">{str(j["torque"]) + " Nm" if j["torque"] else "&ndash;"}</dd></div>
              <div><dt>Weight</dt><dd>{j["mass"]:g} kg</dd></div></dl>''',
                brk=True, anchor='job-' + jid, keep=True)
            pins = (callouts.get('job_' + jid) or {}).get('pins') or []
            nb = j['bolts']
            what = 'screw' if j['fixing'] == 'screws' else 'bolt'
            if pins and j['fixing'] in ('bolts', 'screws'):
                cap = (f'Fig. {j["number"]} &nbsp;Where it sits. '
                       + (f'Its fixing {what} is ringed' if nb == 1 else f'Its {nb} fixing {what}s are ringed')
                       + (' (dashed: on the far side)' if any(not s for _, _, s in pins) else '') + '.')
            else:
                cap = f'Fig. {j["number"]} &nbsp;Where it sits.' + (' It has no fixings: it lifts off by hand.' if j['fixing'] == 'hand' else '')
            add(cid, figure('job_' + jid, cap, 'loc', pins=pins))
            add(cid, remove_first(j))
            if j['about']:
                add(cid, f'<p class="about">{E(j["about"])}</p>')
            add(cid, '<h4>Taking it off</h4>', keep=True)
            add(cid, '<ol class="steps">' + ''.join(f'<li>{x}</li>' for x in removal_steps(j)) + '</ol>')
            add(cid, '<h4>Putting it back</h4>', keep=True)
            add(cid, '<ol class="steps">' + ''.join(f'<li>{x}</li>' for x in refit_steps(j)) + '</ol>')
            if j['faults']:
                add(cid, f'<h4 class="faults-h">What goes wrong here <span>{len(j["faults"])}</span></h4>', keep=True)
            for f in j['faults']:
                tests = ''.join(
                    f'<li>{E(t["ask"])}{(" <i>" + E(t["tool"]) + "</i>") if t["tool"] else ""}<br><b>Points here:</b> {E(t["answer"])}</li>'
                    for t in f['tests'][:3])
                add(cid, f'''<div class="fault"><h5>{E(f["name"])}</h5><p class="does">{E(f["symptom"])}</p>
                  {('<p class="lbl">On the board</p><ul class="tests">' + tests + '</ul>') if tests else ''}
                  <p class="lbl">Putting it right</p><ol class="fix">{"".join(f"<li>{E(x)}</li>" for x in f["steps"])}</ol></div>''', anchor='fault-' + f['id'])

    # ---------------------------------------------------------------- fault finding
    nch = len(chapters) + 1
    add('faults', f'''<div class="ch-open"><span class="ch-no">{nch}</span><h2>Fault finding</h2>
      <p>Start from what the truck does. The tests are the fault-finding board's, in the order it asks them; the likely culprits
      each lead to the job that puts them right.</p></div>''', brk=True, anchor='ch-faults')
    for s in data['faultFinding']:
        add('faults', f'<h3 class="sym">{E(s["title"])}</h3><p class="does">{E(s["say"])}</p>', keep=True)
        rows = ''.join(f'<tr><td>{i}</td><td>{E(c["ask"])}</td><td>{E(c["tool"]) or "&ndash;"}</td></tr>'
                       for i, c in enumerate(s['checks'][:10], start=1))
        add('faults', f'<table class="checks"><tr><th></th><th>Test</th><th>Tool</th></tr>{rows}</table>')
        sus = ''.join(f'<li>{E(x["name"])} &rarr; {jref(x["job"]) if x["job"] in jobs else ""}</li>' for x in s['suspects'])
        add('faults', f'<p class="lbl">Likely culprits</p><ul class="culprits">{sus}</ul>')

    if data.get('otherFaults'):
        add('faults', '<h3 class="sym">Put right where they are</h3><p>Faults that need no part off: found by their signs and mended in place.</p>', brk=True, keep=True)
        for f in data['otherFaults']:
            add('faults', f'''<div class="fault"><h5>{E(f["name"])}</h5><p class="does">{E(f["symptom"])}</p>
              <p class="lbl">Putting it right</p><ol class="fix">{"".join(f"<li>{E(x)}</li>" for x in f["steps"])}</ol></div>''', anchor='fault-' + f['id'])

    # ---------------------------------------------------------------- upgrades
    nch += 1
    add('upgrades', f'''<div class="ch-open"><span class="ch-no">{nch}</span><h2>Upgrades</h2>
      <p>{len(data["upgrades"])} upgrades fit it, ordered from the parts book. Each is a real part that bolts to a fitting point and
      changes how the truck drives or works while it is on. It carries {data["allowance"]} kg of them at most; two of the same
      kind (two sets of tyres) never go on at once.</p></div>''', brk=True, anchor='ch-upgrades')
    add('upgrades', '''<h4>Fitting an upgrade</h4><ol class="steps"><li>Order it from the parts book; it comes on the van to the delivery spot.</li>
      <li>Carry it to the truck. Its fitting point glows green when you are close: left click to set it on.</li>
      <li>Do its bolts up with the torque wrench to the figure in the table. It works the moment the last one is tight.</li>
      <li>Taking one off is the same as any part: undo its bolts and lift it clear.</li></ol>''')
    fam_names = {f['id']: f['name'] for f in data['families']}
    by = {}
    for u in data['upgrades']:
        by.setdefault(u['family'], []).append(u)
    for fam, us in by.items():
        calls = list(callouts.get('upg_' + fam, {}).items())
        idx = {pid: i for i, (pid, _) in enumerate(calls, start=1)}
        add('upgrades', f'<h3 class="sym">{E(fam_names.get(fam, fam))}</h3>', brk=True, keep=True)
        add('upgrades', figure('upg_' + fam, f'{E(fam_names.get(fam, fam))}: one of each kind fitted.', 'wide', calls))
        for u in us:
            num = f'<b class="n">{idx[u["id"]]}</b>' if u['id'] in idx else ''
            add('upgrades', f'''<div class="upg"><h5>{num}{E(u["label"])}<span>Tier {u["tier"]} &middot; {u["mass"]:g} kg</span></h5>
              <p>{E(u["about"])}</p><p class="small">Fits at the {E(u["point"])}{(" &middot; " + str(u["bolts"]) + " bolts at " + str(u["torque"]) + " Nm") if u["torque"] else ""}</p></div>''')

    if data.get('upgradeFaults'):
        add('upgrades', '<h3 class="sym">When fitted kit goes wrong</h3><p>Winches, cranes, the power take-off and other fitted kit have faults of their own.</p>', brk=True, keep=True)
        for f in data['upgradeFaults']:
            add('upgrades', f'''<div class="fault"><h5>{E(f["name"])}</h5><p class="does">{E(f["symptom"])}</p>
              <p class="lbl">Putting it right</p><ol class="fix">{"".join(f"<li>{E(x)}</li>" for x in f["steps"])}</ol></div>''', anchor='fault-' + f['id'])

    # ---------------------------------------------------------------- diesel
    if data['diesel']:
        nch += 1
        add('diesel', f'''<div class="ch-open"><span class="ch-no">{nch}</span><h2>Diesel conversion</h2>
          <p>The Scout's bay takes the diesel four it was first built with. Swap the engine and the parts that go with each fuel,
          and it pulls like a diesel. Any time, on any Scout you own; a contract pays for doing it.</p></div>''', brk=True, anchor='ch-diesel')
        rows = ''.join(f'<tr><td>{E(d["label"])}</td><td>{E(", ".join(d["instead"]))}</td><td>{d["bolts"]}</td><td class="nm">{d["torque"]}</td><td class="kg">{d["mass"]:g}</td></tr>'
                       for d in data['diesel'])
        add('diesel', f'<table class="manifest"><tr><th>Diesel part</th><th>In place of</th><th>Bolts</th><th>Nm</th><th>kg</th></tr>{rows}</table>')
        add('diesel', f'''<h4>The order of work</h4><ol class="steps"><li>Take the petrol engine out ({jref("engine")}).</li>
          <li>Crane the diesel in and bolt it down at 120 Nm.</li><li>Fit the injection pump where the carburettor went, a glow plug in each hole, and the diesel lift pump and filter.</li>
          <li>Put back the fittings both engines share: dynamo, fan, belt, water pump, hoses, sump and filter.</li>
          <li>Fill the tank with diesel and bleed the fuel system (see Air in the fuel line, {jref("fuelFilter")}).</li></ol>
          <p class="small">A part for the other fuel won't go on: a spark plug won't go in the diesel, nor the carburettor on it.</p>''')

    # ---------------------------------------------------------------- parts manifest
    man = data.get('manifest', [])
    add('', '<h2 class="ch-h">Parts manifest</h2>', brk=True, anchor='manifest', keep=True)
    add('', f'''<p class="lede">Every part the {E(name)} is built from, with what it weighs, its size and how it is held on.
      Sizes are its length front to back, width and height, in millimetres. Torque is what its bolts are done up to.</p>''')
    order = [c['title'] for c in chapters] + ['Body and cab', 'Frame and fittings', 'Diesel conversion', 'Upgrades']
    secs = {}
    for m in man:
        secs.setdefault(m['section'], []).append(m)
    head = '<tr><th>Part</th><th>Specification</th><th>Size, mm</th><th>Fixing</th><th>Nm</th><th>kg</th></tr>'
    for sec in sorted(secs, key=lambda x: order.index(x) if x in order else 99):
        rows = secs[sec]
        tot = sum(r['mass'] for r in rows)
        add('', f'<h4 class="man-h">{E(sec)}<span>{len(rows)} parts &middot; {tot:,.1f} kg</span></h4>', keep=True)
        cells = []
        for r in rows:
            spec = r['spec'] or ('Body panel' if sec == 'Body and cab' else 'To pattern')
            cells.append(f'<tr><td>{E(r["label"])}</td><td>{E(spec)}<i>{E(r["finish"])}</i></td>'
                         f'<td class="sz">{r["size"][0]}&thinsp;&times;&thinsp;{r["size"][1]}&thinsp;&times;&thinsp;{r["size"][2]}</td>'
                         f'<td>{E(r["fixing"])}</td><td class="nm">{r["torque"] or "&ndash;"}</td><td class="kg">{r["mass"]:g}</td></tr>')
        for i in range(0, len(cells), 12):
            add('', '<table class="manifest">' + head + ''.join(cells[i:i + 12]) + '</table>')
    allkg = sum(m['mass'] for m in man if m['section'] not in ('Diesel conversion', 'Upgrades'))
    add('', f'<p class="small">{sum(1 for m in man if m["section"] not in ("Diesel conversion", "Upgrades"))} parts as built, '
            f'{allkg:,.0f} kg between them; the rest of the {data["mass"]:,} kg is the frame and shell they hang on.</p>')

    # ---------------------------------------------------------------- index
    add('', '<h2 class="ch-h">Parts index</h2>', brk=True, anchor='index', keep=True)
    items = sorted(((lab, pid) for pid, lab in labels.items() if not pid.startswith('upg_')), key=lambda x: x[0].lower())
    rows = []
    for lab, pid in items:
        jid = next((x for x, j in jobs.items() if pid in j['parts']), None)
        if jid:
            rows.append(f'<li>{E(lab)}<span>{jobs[jid]["number"]}</span></li>')
    for i in range(0, len(rows), 16):
        add('', '<ul class="index">' + ''.join(rows[i:i + 16]) + '</ul>')
    add('', '<p class="colophon">Written from Data/Vehicles/scout and the fault charts of Dead Iron UE. Pictures drawn in Blender from the truck&rsquo;s own part models.</p>', brk=False)

    chapter_tabs = {ch['id']: ch['number'] for ch in chapters}
    chapter_tabs.update({'faults': len(chapters) + 1, 'upgrades': len(chapters) + 2, 'diesel': len(chapters) + 3})
    chapter_titles = {ch['id']: ch['title'] for ch in chapters}
    chapter_titles.update({'faults': 'Fault finding', 'upgrades': 'Upgrades', 'diesel': 'Diesel conversion'})

    for b in blocks:
        b['html'] = it_not_her(b['html'])
    chapter_titles = {k: it_not_her(v) for k, v in chapter_titles.items()}
    tpl = open(os.path.join(os.path.dirname(__file__), 'book_template.html')).read()
    page = (tpl.replace('/*BLOCKS*/[]', json.dumps(blocks))
            .replace('/*TABS*/{}', json.dumps(chapter_tabs))
            .replace('/*TITLES*/{}', json.dumps(chapter_titles))
            .replace('{{NAME}}', E(name))
            .replace('{{CODE}}', E(code))
            .replace('{{COVER}}', cover['src'] if cover else ''))
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write(page)
    print(os.path.join(out, 'index.html'), len(blocks), 'blocks', len(pics), 'pictures')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'build/manual/scout')
