#!/usr/bin/env python3
"""
Sample Player '94  -  map generator
====================================
Scans the Samples94 library (the 1994 Digidesign SampleCell CD content, converted to
RIFF/WAVE) and writes  Samples94_map.json  describing every instrument:

  * categories -> instruments -> articulations -> zones
  * root key / fine tune of every sample (file names + 'smpl' chunk + pitch detection)
  * velocity layers (f / mf / p ... and A/B/C variants)
  * sustain loops (and release loops / tails) read from the WAVE 'smpl' chunk
  * key-by-key layouts for percussion
  * left/right mono pairs that must be played together as a stereo sound

Usage:
    python3 generate_map.py  <path-to-Samples94-folder>  [output.json]  [--no-detect]

Requires Python 3.8+ and numpy (numpy is only needed for pitch detection).
The result is deterministic, so you can re-run it after editing the rules below.
"""
import os, re, sys, json, struct, math, collections, statistics

try:
    import numpy as np
    from s94_pitch import load_pcm, detect_midi
    HAVE_NUMPY = True
except Exception:                                   # pragma: no cover
    HAVE_NUMPY = False

# --------------------------------------------------------------------------------------
# 1.  Static knowledge about the library layout
# --------------------------------------------------------------------------------------
CATEGORY_NAMES = {
    'BASS': 'Bass', 'BRASS': 'Brass', 'GUITARS': 'Guitars', 'KEYBOARD': 'Keyboards',
    'PERC': 'Percussion', 'STRINGS': 'Strings', 'SYNTHS': 'Synths', 'VOICES': 'Voices',
    'WOODWIND': 'Woodwinds'}
CATEGORY_ORDER = ['KEYBOARD', 'GUITARS', 'BASS', 'STRINGS', 'BRASS', 'WOODWIND',
                  'VOICES', 'PERC', 'SYNTHS']

# Folders that only group instruments (their children are the instruments).
CONTAINERS = {
    'GUITARS/ACOUSTIC', 'GUITARS/ELECTRIC', 'KEYBOARD/ORGAN', 'KEYBOARD/PIANO',
    'PERC/PITCHED', 'PERC/UNPITCHD', 'PERC/UNPITCHD/DRUMS', 'PERC/UNPITCHD/PNOFX',
    'STRINGS/CELLO', 'STRINGS/ORCHHITS', 'SYNTHS/MOOGS', 'SYNTHS/STRINGS', 'SYNTHS/VARIOUS'}

# Menu sub-group for instruments (shown as a sub-menu in the instrument list)
GROUP_NAMES = {
    'GUITARS/ACOUSTIC': 'Acoustic', 'GUITARS/ELECTRIC': 'Electric', 'KEYBOARD/ORGAN': 'Organs',
    'KEYBOARD/PIANO': 'Pianos', 'PERC/PITCHED': 'Tuned', 'PERC/UNPITCHD': 'Untuned',
    'PERC/UNPITCHD/DRUMS': 'Drum Kits', 'PERC/UNPITCHD/PNOFX': 'Piano FX',
    'STRINGS/CELLO': 'Cello', 'STRINGS/ORCHHITS': 'Orchestra Hits',
    'SYNTHS/MOOGS': 'Moogs', 'SYNTHS/STRINGS': 'Synth Strings', 'SYNTHS/VARIOUS': 'Various'}

# Pretty names for instrument folders (anything missing is title-cased automatically)
INSTR_NAMES = {
 'BASS/ELECBASS': 'Electric Bass', 'BASS/PICKED': 'Picked Bass', 'BASS/SMACK': 'Smack Bass',
 'BASS/UPRIGHT': 'Upright Bass',
 'BRASS/LRGBRSEN': 'Large Brass Ensemble', 'BRASS/RNRHORNS': 'Rock & Roll Horns',
 'BRASS/SYNTSTAB': 'Synth Brass Stab', 'BRASS/TRUMPET': 'Trumpet',
 'GUITARS/ACOUSTIC/12STRING': '12-String Guitar', 'GUITARS/ACOUSTIC/6STRING': '6-String Guitar',
 'GUITARS/ELECTRIC/335': 'Gibson 335', 'GUITARS/ELECTRIC/LESPAUL': 'Les Paul',
 'GUITARS/ELECTRIC/METAL': 'Metal Guitar', 'GUITARS/ELECTRIC/STRAT': 'Stratocaster',
 'KEYBOARD/CLAVINET': 'Clavinet', 'KEYBOARD/ORGAN/B3': 'Hammond B3',
 'KEYBOARD/ORGAN/ELECTRON': 'Elektron Organ', 'KEYBOARD/ORGAN/FLANGED': 'Flanged Organ',
 'KEYBOARD/ORGAN/ORGANR': 'Rock Organ 6', 'KEYBOARD/ORGAN/ROCK': 'Rock Organ',
 'KEYBOARD/PIANO/BOSENDRF': 'Bosendorfer Grand', 'KEYBOARD/PIANO/YAMC5': 'Yamaha C5 Grand',
 'KEYBOARD/PIANO/YAMCF3': 'Yamaha CF3 Grand',
 'PERC/PITCHED/CELESTE': 'Celeste', 'PERC/PITCHED/GLOCKSPL': 'Glockenspiel',
 'PERC/PITCHED/JAPNBLOK': 'Japanese Block', 'PERC/PITCHED/MARIMBA': 'Marimba',
 'PERC/PITCHED/TEMPLBLK': 'Temple Blocks', 'PERC/PITCHED/TIMPANI': 'Timpani',
 'PERC/PITCHED/TUBBELLS': 'Tubular Bells', 'PERC/PITCHED/TUNEDDRM': 'Tuned Drums',
 'PERC/UNPITCHD/BATA': 'Bata', 'PERC/UNPITCHD/BELLTREE': 'Bell Tree',
 'PERC/UNPITCHD/BONGO': 'Bongos', 'PERC/UNPITCHD/CABASA': 'Cabasa',
 'PERC/UNPITCHD/CASTANET': 'Castanets', 'PERC/UNPITCHD/CONGA': 'Congas',
 'PERC/UNPITCHD/COWBELL': 'Cowbell', 'PERC/UNPITCHD/CYMBALS': 'Cymbals & Hi-Hats',
 'PERC/UNPITCHD/DUMBECK': 'Dumbek', 'PERC/UNPITCHD/EERIESC': 'Eerie Scrapes',
 'PERC/UNPITCHD/FLEXTONE': 'Flexatone', 'PERC/UNPITCHD/GONG': 'Gongs',
 'PERC/UNPITCHD/JUNGLBEL': 'Jungle Bell', 'PERC/UNPITCHD/MEDALE': 'Metal Pipes',
 'PERC/UNPITCHD/ORCH': 'Orchestral Percussion', 'PERC/UNPITCHD/RATCHET': 'Ratchet',
 'PERC/UNPITCHD/ROTOTOM': 'Roto-Toms', 'PERC/UNPITCHD/RX5': 'Yamaha RX5 Rim',
 'PERC/UNPITCHD/SHAKERS': 'Shakers', 'PERC/UNPITCHD/SLAPSTIK': 'Slapstick',
 'PERC/UNPITCHD/SLEIBELL': 'Sleigh Bells', 'PERC/UNPITCHD/TABLA': 'Tabla',
 'PERC/UNPITCHD/TAMBRINE': 'Tambourine', 'PERC/UNPITCHD/TRIANGLE': 'Triangle',
 'PERC/UNPITCHD/VIBRSLAP': 'Vibraslap',
 'PERC/UNPITCHD/DRUMS/LUDWIG': 'Ludwig Kit', 'PERC/UNPITCHD/DRUMS/N_CSNARE': 'N+C Piccolo Snare',
 'PERC/UNPITCHD/DRUMS/PEARLTOM': 'Pearl Toms', 'PERC/UNPITCHD/DRUMS/POP': 'Pop Kit',
 'PERC/UNPITCHD/DRUMS/RAP': 'Rap / Drum Machines', 'PERC/UNPITCHD/DRUMS/TAMA': 'Tama Kit',
 'PERC/UNPITCHD/DRUMS/TITEROOM': 'Tite Room Kit',
 'PERC/UNPITCHD/PNOFX/BIGBAD': 'Big Bad Drums', 'PERC/UNPITCHD/PNOFX/LOGDRUM': 'Log Drums',
 'PERC/UNPITCHD/PNOFX/MECHHARP': 'Mechanical Harp', 'PERC/UNPITCHD/PNOFX/PNOCHIME': 'Piano Chimes',
 'PERC/UNPITCHD/PNOFX/STOPPNO': 'Stopped Piano',
 'STRINGS/CELLO/SECTION': 'Cello Section', 'STRINGS/CELLO/SOLO': 'Cello Solo',
 'STRINGS/CHAMBORC': 'Chamber Orchestra', 'STRINGS/ORCHHITS/ORCHHIT1': 'Orchestra Hit 1',
 'STRINGS/ORCHHITS/ORCHHIT2': 'Orchestra Hit 2', 'STRINGS/ORCHHITS/ORCHHIT3': 'Orchestra Hit 3',
 'STRINGS/STORCH': 'String Orchestra', 'STRINGS/SYNSTR': 'Synth Strings', 'STRINGS/VIOLINS': 'Violins',
 'SYNTHS/MOOGS/DX_MINI': 'DX Mini Moog', 'SYNTHS/MOOGS/MEMMOOG': 'Memory Moog',
 'SYNTHS/MOOGS/MINIMOOG': 'Minimoog', 'SYNTHS/MOOGS/MOOGBASS': 'Moog Bass',
 'SYNTHS/STRINGS/ANALGFAT': 'Analog Fat Strings', 'SYNTHS/STRINGS/BEAUTY': 'Beauty Strings',
 'SYNTHS/STRINGS/BOMBER': 'Bomber Strings', 'SYNTHS/STRINGS/OMINOUS': 'Ominous Strings',
 'SYNTHS/STRINGS/PROPHET': 'Prophet Strings',
 'SYNTHS/AIRJHADA': 'Air Jhada', 'SYNTHS/BOILERRM': 'Boiler Room Voices', 'SYNTHS/BREATH': 'Breath',
 'SYNTHS/CHORBELL': 'Choir Bells', 'SYNTHS/CRISPBAS': 'Crisp Bass', 'SYNTHS/DEVILBEL': 'Devil Bells',
 'SYNTHS/DIGI': 'Digital', 'SYNTHS/DLMBASS': 'DLM Bass', 'SYNTHS/D_50': 'Roland D-50',
 'SYNTHS/FANTASIA': 'Fantasia', 'SYNTHS/FLUTE': 'Synth Flutes', 'SYNTHS/FOSTER': 'Foster Piano Pad',
 'SYNTHS/GAMELON': 'Gamelan', 'SYNTHS/GHOSTVOX': 'Ghost Voices', 'SYNTHS/GOLAN': 'Golan',
 'SYNTHS/GUITAR': 'Synth Guitar', 'SYNTHS/HRPELCTC': 'Electric Harp', 'SYNTHS/JUICYBEL': 'Juicy Bells',
 'SYNTHS/JUPITER': 'Jupiter', 'SYNTHS/JX': 'Roland JX', 'SYNTHS/KORGDSM': 'Korg DSM',
 'SYNTHS/KRYPTON': 'Krypton', 'SYNTHS/KURTZEXP': 'Kurzweil Expander', 'SYNTHS/METLGIRL': 'Metal Girls',
 'SYNTHS/MILKYWAY': 'Milky Way', 'SYNTHS/NOISE': 'Noise', 'SYNTHS/ORCHPAD': 'Orchestral Pad',
 'SYNTHS/PADDING': 'Padding', 'SYNTHS/PERCO': 'Perco', 'SYNTHS/PNOEFECT': 'Piano Effect',
 'SYNTHS/PNOSTRNG': 'Piano & Strings', 'SYNTHS/PROT8BEL': 'Proteus Bells', 'SYNTHS/PROTEUS': 'Proteus Piano Pad',
 'SYNTHS/SANDMAN': 'Sandman', 'SYNTHS/SHAKUHAC': 'Shakuhachi', 'SYNTHS/SKA': 'Ska Synth',
 'SYNTHS/SLOROTOR': 'Slow Rotor', 'SYNTHS/SPACE': 'Space', 'SYNTHS/TINEPNO': 'Tine Piano',
 'SYNTHS/WAVE': 'Wave', 'SYNTHS/WOODNTOY': 'Wood & Toy',
 'VOICES/CHOIRSYN': 'Synth Choir', 'VOICES/FEMALE': 'Female Voice', 'VOICES/VOCALFX': 'Vocal FX',
 'VOICES/VOXREALM': 'Vox Realm', 'VOICES/VOXSYNTH': 'Vox Synth',
 'WOODWIND/ALTOFLUT': 'Alto Flute (Short)', 'WOODWIND/ALTOSAX': 'Alto Sax', 'WOODWIND/BASSOON': 'Bassoon',
 'WOODWIND/ENGHORN': 'English Horn', 'WOODWIND/FLUTE': 'Flute', 'WOODWIND/OBOE': 'Oboe',
}

WORDS = {   # articulation / folder word dictionary
 'SUS': 'Sustain', 'STAC': 'Staccato', 'PIZZ': 'Pizzicato', 'MARC': 'Marcato', 'MARCATO': 'Marcato',
 'MUTE': 'Muted', 'SHORT': 'Short', 'SHT': 'Short', 'SWELL': 'Swell', 'FX': 'FX', 'SINGLE': 'Single Notes',
 'ROLLS': 'Rolls', 'ROLL': 'Roll', 'FALLS': 'Falls', 'FALL': 'Fall', 'RIPS': 'Rips', 'RIP': 'Rip',
 'SHTSTAB': 'Short Stabs', 'STAB': 'Stab', 'STABS': 'Stabs', 'LONGFALL': 'Long Fall',
 'LONGRIP': 'Long Rip', 'SHSWELL': 'Short Swell', 'FPOPEN': 'FP Open', 'LONG': 'Long',
 'FINGER': 'Finger', 'PICKED': 'Picked', 'POPNPULL': 'Pop & Pull', 'POP': 'Pop', 'PULL': 'Pull',
 'MONO': 'Mono', 'STEREO': 'Stereo', 'SECTION': 'Section', 'SOLO': 'Solo', 'ALTO': 'Alto',
 'OBOEAMOR': "Oboe d'Amore", 'SPICATO': 'Spicato', 'ALTOFLUT': 'Alto Flute',
 'HARDMAL': 'Hard Mallet', 'MEDMAL': 'Medium Mallet', 'SOFTMAL': 'Soft Mallet', 'MISC': 'Misc',
 'HEAVY': 'Heavy', 'LESLI': 'Leslie', 'ORGAN': 'Organ', 'PRC': 'Percussive', 'LP': 'Looped',
 'REGGAE': 'Reggae', '5THMUTE': 'Fifth Mute', 'EXTPYRO': 'Extended Pyro', 'SCRAPE': 'Scrape',
 'TRIAD': 'Power Triads', 'TWOMORE': 'Two More', 'WHAMMY': 'Whammy', 'POWER': 'Power Chord',
 'CHUNK': 'Chunk', 'NYLON': 'Nylon', 'STEEL': 'Steel', 'SNGL': 'Single', 'BASS1': 'Bass 1',
 'BASS2': 'Bass 2', 'BASS3': 'Bass 3', 'BASS4': 'Bass 4', 'LEAD': 'Lead', 'BASS': 'Bass',
 'BASPLK': 'Plucked Bass', 'SPCSWR': 'Space Sweep', 'SYNPNO': 'Synth Piano', 'S_H': 'Sample & Hold',
 'JLEAD': 'J-Lead', 'TRIP': 'Trip', 'PROPH1': 'Prophet 1', 'PROPH2': 'Prophet 2', 'BDGPIK': 'Bridge Pick',
 'FLTPIK': 'Flat Pick', 'PULCHR': 'Pull Chord', 'RNDWND': 'Round Wound', 'UPRITE': 'Upright',
 'HEAVYA': 'Heavy', 'CLAV': 'Clav', 'DOWN': 'Down', 'PYRO': 'Pyro', 'PWR': 'Power', 'HIT3': 'Hit 3',
 'THIT3': 'Hit 3 (T)', 'HIT2': 'Hit 2', 'HIT1': 'Hit 1', 'OCT': 'Octaves', 'OPEN': 'Open',
 'FP': 'FP', 'CRESST': 'Cresc. Short', 'CRESLG': 'Cresc. Long', 'ROLLF': 'Roll f', 'ROLLP': 'Roll p',
 'SOFT': 'Soft', 'HARD': 'Hard', 'METAL': 'Metal', 'CHOKE': 'Choke', 'LNG': 'Long', 'FFF': 'fff',
 'HIHATS': 'Hi-Hats', 'CLOSED': 'Closed', 'KICK': 'Kick', 'SNARE': 'Snare', 'TOMS': 'Toms',
}
DYN_ORDER = {'PP': 0, 'P': 1, 'MP': 2, 'M': 3, 'MF': 4, 'F': 5, 'H': 5.5, 'FF': 6,
             'A': 10, 'B': 11, 'C': 12}                  # A/B/C variants rank in alphabetical order
DYN_LABEL = {'PP': 'pp', 'P': 'p', 'MP': 'mp', 'M': 'm', 'MF': 'mf', 'F': 'f', 'FF': 'ff',
             'A': 'A', 'B': 'B', 'C': 'C', 'H': 'hard'}

NOTE = {'C': 0, 'CS': 1, 'D': 2, 'DS': 3, 'E': 4, 'F': 5, 'FS': 6, 'G': 7, 'GS': 8, 'A': 9, 'AS': 10, 'B': 11}
NOTE_RE = re.compile(r'(CS|DS|FS|GS|AS|C|D|E|F|G|A|B)(\d)')
NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']

# Per-file corrections where the library itself has a typo.   (path relative to Samples94)
FILE_FIXES = {
    'KEYBOARD/CLAVINET/CLAVH5MR.WAV': {'name': 'CLAVG5MR'},   # typo for G5, completes the G5 stereo pair
}

# --------------------------------------------------------------------------------------
# 2.  WAVE reading (only headers; no audio is decoded here except by the pitch detector)
# --------------------------------------------------------------------------------------
def read_wav_info(path):
    d = open(path, 'rb').read()
    if d[:4] != b'RIFF' or d[8:12] != b'WAVE':
        return None
    info = {'inam': '', 'unity': None, 'loops': []}
    pos = 12
    while pos + 8 <= len(d):
        cid = d[pos:pos + 4]
        sz = struct.unpack('<I', d[pos + 4:pos + 8])[0]
        body = d[pos + 8:pos + 8 + sz]
        if cid == b'fmt ':
            tag, ch, sr, _, _, bits = struct.unpack('<HHIIHH', body[:16])
            info.update(ch=ch, sr=sr, bits=bits, tag=tag)
        elif cid == b'data':
            info['frames'] = sz // (info['ch'] * info['bits'] // 8)
        elif cid == b'smpl' and len(body) >= 36:
            (man, prod, per, note, frac, sf, so, nl, sd) = struct.unpack('<9I', body[:36])
            info['unity'] = note
            for i in range(min(nl, 4)):
                if len(body) >= 36 + 24 * (i + 1):
                    _, typ, st, en, fr, pc = struct.unpack('<6I', body[36 + 24 * i:60 + 24 * i])
                    info['loops'].append((typ, st, en, pc))
        elif cid == b'LIST' and body[:4] == b'INFO':
            q = 4
            while q + 8 <= len(body):
                sid = body[q:q + 4]
                ssz = struct.unpack('<I', body[q + 4:q + 8])[0]
                if sid == b'INAM':
                    info['inam'] = body[q + 8:q + 8 + ssz].split(b'\0')[0].decode('latin1').strip()
                q += 8 + ssz + (ssz & 1)
        pos += 8 + sz + (sz & 1)
    return info

# --------------------------------------------------------------------------------------
# 3.  Name parsing
# --------------------------------------------------------------------------------------
def prettify_word(w):
    if w in WORDS:
        return WORDS[w]
    return w.replace('_', ' ').title()

def natural_key(s):
    return [int(t) if t.isdigit() else t for t in re.split(r'(\d+)', s)]

SUFFIX_RE = re.compile(r'^(?P<var>[A-Z]*?)(?P<dyn>PP|MP|MF|FF|P|F|M)?$')

def parse_suffix(sfx):
    """Return dict(var, dyn, side, stereo_flag, loopflag)"""
    s = sfx
    r = {'var': '', 'dyn': '', 'side': '', 'st': False, 'lp': False}
    if s.endswith('ST') and len(s) > 2:
        r['st'] = True; s = s[:-2]
    elif s == 'ST':
        r['st'] = True; s = ''
    if s.endswith('LP'):
        r['lp'] = True; s = s[:-2]
    if s in ('HL', 'HR', 'ML', 'MR'):                 # clavinet: Hard/Medium + Left/Right
        r['dyn'] = 'H' if s[0] == 'H' else 'M'; r['side'] = s[1]; return r
    if s in ('A', 'B', 'C', 'H'):
        r['dyn'] = s; return r
    if s in ('L', 'R'):
        r['side'] = s; return r
    m = SUFFIX_RE.match(s)
    if m:
        r['var'] = m.group('var') or ''
        r['dyn'] = m.group('dyn') or ''
    else:
        r['var'] = s
    return r

class F:      # one WAV file
    pass

def build_files(root, detect, cache):
    files = []
    for dp, dn, fn in os.walk(root):
        dn.sort()
        for f in sorted(fn):
            if not f.upper().endswith(('.WAV', '.WAS')):
                continue
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, root).replace('\\', '/')
            info = read_wav_info(full)
            if not info or info.get('tag') != 1 or info.get('bits') != 16:
                print('  skipping (not 16-bit PCM):', rel); continue
            x = F()
            x.rel = rel
            x.dir = rel.rsplit('/', 1)[0] if '/' in rel else ''
            x.name = rel.rsplit('/', 1)[-1].rsplit('.', 1)[0]
            if rel in FILE_FIXES and 'name' in FILE_FIXES[rel]:
                x.name = FILE_FIXES[rel]['name']
            x.info = info
            x.det = None; x.conf = 1.0
            if detect and HAVE_NUMPY:
                if rel in cache:
                    x.det, x.conf = cache[rel]
                else:
                    try:
                        a, sr = load_pcm(full)
                        x.det, x.conf = detect_midi(a, sr)
                    except Exception:
                        x.det, x.conf = None, 1.0
                    cache[rel] = (x.det, x.conf)
            x.det_ok = (x.det is not None and x.conf <= 0.20)
            files.append(x)
    return files

# --------------------------------------------------------------------------------------
# 4.  Instrument grouping
# --------------------------------------------------------------------------------------
def instrument_id(rel_dir):
    """path of the instrument folder for a file folder"""
    parts = rel_dir.split('/')
    # the category folder itself is always a container
    n = 1
    while n < len(parts) and ('/'.join(parts[:n]) in CONTAINERS or n == 1):
        n += 1
    if n > len(parts):
        n = len(parts)
    return '/'.join(parts[:n]), '/'.join(parts[n:])

PER_FILE_CONTAINERS = {'SYNTHS/VARIOUS'}      # every WAV in these folders is an instrument of its own

# stereo-pair detection ---------------------------------------------------------------
PAIR_SUBS = [('LEFT', 'RITE'), ('LEFT', 'RIGHT')]
def pair_key(name):
    """(stem, side) if the file name looks like half of an L/R pair, else (name, '')"""
    for a, b in PAIR_SUBS:
        if a in name: return name.replace(a, '#'), 'L'
        if b in name: return name.replace(b, '#'), 'R'
    if len(name) > 2 and name[-1] in 'LR':
        return name[:-1] + '#', name[-1]
    return name, ''

def merge_pairs(fl):
    """merge L/R mono pairs; returns list of (primary F, secondary F or None)"""
    byk = collections.defaultdict(dict)
    for f in fl:
        stem, side = pair_key(f.name)
        if side and f.info['ch'] == 1:
            byk[(f.dir, stem)][side] = f
    paired = set(); out = []
    for k, d in byk.items():
        if 'L' in d and 'R' in d:
            paired.add(id(d['L'])); paired.add(id(d['R']))
    for f in fl:
        if id(f) in paired:
            stem, side = pair_key(f.name)
            if side == 'L':
                out.append((f, byk[(f.dir, stem)]['R']))
        else:
            out.append((f, None))
    return out

# --------------------------------------------------------------------------------------
# 5.  Main analysis
# --------------------------------------------------------------------------------------
def analyse(root, detect, cache):
    files = build_files(root, detect, cache)
    groups = collections.OrderedDict()
    pair_seen = {}
    for f in files:
        iid, rel = instrument_id(f.dir)
        if iid in PER_FILE_CONTAINERS:
            stem, side = pair_key(f.name)
            iid = iid + '/' + (stem.replace('#', '') if side else f.name)
        f.iid, f.relfolder = iid, rel
        groups.setdefault(iid, []).append(f)
    instruments = []
    report = []
    for iid, fl in groups.items():
        inst = build_instrument(iid, fl, report)
        instruments.append(inst)
    return instruments, report

def modes(votes):
    c = collections.Counter(votes)
    return c.most_common()

def build_instrument(iid, fl, report):
    cat = iid.split('/')[0]
    parent = iid.rsplit('/', 1)[0] if '/' in iid else ''
    # ---- parse names ----------------------------------------------------------------
    pairs = merge_pairs(fl)
    entries = []
    for prim, sec in pairs:
        stem = prim.name
        if sec is not None:                                  # strip the L / R marker from the stem
            stem, _ = pair_key(prim.name)
            stem = stem.replace('#', '')
        ms = list(NOTE_RE.finditer(stem))
        e = {'f': prim, 'f2': sec, 'stem': stem, 'tok': None}
        if ms:
            m = ms[-1]
            e['tok'] = NOTE[m.group(1)] + 12 * (int(m.group(2)) + 1)           # C4 = 60 scientific
            e['prefix'] = stem[:m.start()]
            e['sfx'] = parse_suffix(stem[m.end():])
        else:
            e['prefix'] = stem; e['sfx'] = parse_suffix('')
        e['relfolder'] = prim.relfolder
        entries.append(e)

    # ---- is a folder/family pitch-named?  vote the octave offset k --------------------
    def family_key(e):
        return (e['relfolder'], e['prefix'])
    fams = collections.defaultdict(list)
    for e in entries:
        if e['tok'] is not None:
            fams[family_key(e)].append(e)
    fam_info = {}
    inst_votes = []
    for key, el in fams.items():
        votes = []; ninl = 0
        for e in el:
            f = e['f']
            if f.det_ok:
                res = f.det - e['tok']; k = round(res / 12.0)
                if abs(res - 12 * k) <= 0.75 and abs(k) <= 4:
                    votes.append(k)
            u = f.info.get('unity')
            if u is not None and u != 60:
                res = u - e['tok']
                if res % 12 == 0:
                    votes.append(res // 12)
        cnt = modes(votes)
        distinct = len(set(e['tok'] % 12 for e in el))
        fam_info[key] = {'votes': votes, 'n': len(el), 'distinct': distinct}
        if cnt:
            fam_info[key]['k'] = cnt[0][0]
            fam_info[key]['kn'] = cnt[0][1]
            inst_votes += [cnt[0][0]] * min(cnt[0][1], 6)
    inst_k = modes(inst_votes)[0][0] if inst_votes else 0

    def family_valid(key):
        fi = fam_info[key]; n = fi['n']
        if 'k' in fi and fi['kn'] >= max(2, int(0.5 * n + 0.5)):
            return True
        if 'k' in fi and n <= 2 and fi['kn'] >= 1 and fi['distinct'] >= 1 and len(fi['votes']) >= 1:
            return True
        if fi['distinct'] >= 4 and n >= 4:          # names spread over >=4 pitch classes: very unlikely by chance
            return True
        return False
    for key in fam_info:
        fam_info[key]['valid'] = family_valid(key)
    # prefer family k, else instrument k
    for key, fi in fam_info.items():
        fi['kuse'] = fi['k'] if ('k' in fi and fi['kn'] >= 2) else inst_k

    # ---- pitched vs keyed per folder -------------------------------------------------
    for e in entries:
        key = family_key(e)
        e['pitched'] = False
        if e['tok'] is not None and fam_info[key]['valid']:
            e['pitched'] = True
    # folders with a mix: tokens only valid if the family is valid, otherwise sound-set
    by_folder = collections.defaultdict(list)
    for e in entries:
        by_folder[e['relfolder']].append(e)

    artics = []
    inst_has_pitched = any(e['pitched'] for e in entries)
    # ---- build articulations ----------------------------------------------------------
    for folder in sorted(by_folder, key=natural_key):
        el = by_folder[folder]
        pitched_el = [e for e in el if e['pitched']]
        other_el = [e for e in el if not e['pitched']]
        if pitched_el:
            artics += build_pitched_artics(iid, folder, pitched_el, fam_info, report)
        if other_el:
            artics += build_other_artics(iid, folder, other_el, fam_info, inst_has_pitched, report, cat, parent)
    return finish_instrument(iid, fl, artics, report)

def short_art_name(iid, folder, prefix, var, multi_prefix):
    parts = []
    if folder:
        parts += [prettify_word(p) for p in folder.split('/')]
    pn = prettify_word(prefix) if prefix else ''
    if multi_prefix and pn and not (folder and prefix and (folder.split('/')[-1].startswith(prefix) or prefix.startswith(folder.split('/')[-1]))):
        parts.append(pn)
    if var:
        parts.append(prettify_word(var))
    if not parts:
        parts = ['Main']
    # collapse duplicates ("Sustain Sustain")
    out = []
    for p in parts:
        if not out or out[-1].lower() != p.lower():
            out.append(p)
    return ' / '.join(out)

def make_zone(e, root, tune, dyn, role='sustain'):
    f = e['f']
    info = f.info
    z = {'f': f.rel, 'n': info.get('inam') or f.name, 'root': int(root)}
    if e['f2'] is not None:
        z['f2'] = e['f2'].rel
    if tune: z['tune'] = int(tune)
    if dyn: z['dyn'] = dyn
    z['len'] = info['frames']; z['sr'] = info['sr']; z['ch'] = info['ch'] if e['f2'] is None else 2
    loops = [l for l in info['loops'] if l[2] > l[1] and l[2] < info['frames']]
    if loops:
        l0 = loops[0]
        z['loop'] = [l0[1], l0[2]]
        for l in loops[1:]:
            if (l[1], l[2]) != (l0[1], l0[2]):
                z['rloop'] = [l[1], l[2]]; break
    if role != 'sustain': z['role'] = role
    return z

REL_RE = re.compile(r'(^|[^A-Z])(REL|RLS|RELEASE|NOTEOFF|RTRIG|OFFTRIG)([^A-Z]|$)')
def is_release(e):
    return bool(REL_RE.search(e['stem'])) or ('release' in (e['f'].info.get('inam') or '').lower())

def build_pitched_artics(iid, folder, el, fam_info, report):
    # group by (prefix, variant) -> articulation
    groups = collections.OrderedDict()
    prefixes = set(e['prefix'] for e in el)
    # demote dyn-less members when the same pitch exists with a dynamic label (e.g. B3 'PRC...LP' vs 'PRC...M')
    gp = collections.defaultdict(list)
    for e in el:
        gp[(e['prefix'], e['sfx']['var'])].append(e)
    for key, ml in gp.items():
        dyns = set(e['sfx']['dyn'] for e in ml)
        if len(dyns) > 1 and '' in dyns:
            for e in ml:
                if e['sfx']['dyn'] == '':
                    e['sfx']['var'] = e['sfx']['var'] or ('LP' if e['sfx']['lp'] else 'PLAIN')
    for e in el:
        groups.setdefault((e['prefix'], e['sfx']['var']), []).append(e)
    arts = []
    for (prefix, var), ml in groups.items():
        key = (folder, prefix)
        k = fam_info[key]['kuse']
        # sides (left/right) of clavinet are already merged; leftovers just play centre
        zones = []; rel_z = []
        for e in ml:
            root = e['tok'] + 12 * k
            f = e['f']
            if f.det_ok:
                res = f.det - root
                if abs(res) > 0.8:
                    d12 = res - 12 * round(res / 12.0)
                    if abs(d12) > 0.8:
                        report.append(('SUSPECT', e['f'].rel, 'name says %s (root %d) but detector says %.1f' % (e['stem'], root, f.det)))
            dyn = e['sfx']['dyn']
            role = 'release' if is_release(e) else 'sustain'
            z = make_zone(e, root, 0, DYN_LABEL.get(dyn, ''), role)
            # fine tune: positive 'tune' = play the sample back sharper.  A sample whose measured pitch
            # is above its nominal root must be played back *lower*, so tune = -(det-root)*100 cents.
            if f.det_ok and abs(f.det - root) <= 0.5 and f.conf <= 0.10:
                c = int(round((root - f.det) * 100.0))
                z['tune'] = max(-45, min(45, c))
                if z['tune'] == 0: z.pop('tune')
            z['_ord'] = DYN_ORDER.get(dyn, 5 if dyn == '' else 6)
            (rel_z if role == 'release' else zones).append(z)
        art = {'name': short_art_name(iid, folder, prefix, var, len(prefixes) > 1),
               'kind': 'pitched', 'zones': zones, 'release': rel_z, '_ml': ml}
        arts.append(art)
    return arts

def build_other_artics(iid, folder, el, fam_info, folder_has_pitched, report, cat, parent):
    """un-pitched / sound-set files of one folder.
       * categories PERC (and any unpitched folder) -> keyed (one sound per key)
       * 'sound sets' (synth pads etc.)  -> pitched articulation(s) rooted from the detector / smpl unity"""
    arts = []
    # keyed layout (one sound per key) for percussion, and for FX-style folders that sit inside a pitched instrument
    keyed = cat == 'PERC' or folder_has_pitched
    if keyed:
        zones = []
        for e in sorted(el, key=lambda e: natural_key(e['stem'])):
            z = make_zone(e, 60, 0, '')
            z['_stem'] = e['stem']
            z['_e'] = e
            zones.append(z)
        arts.append({'name': short_art_name(iid, folder, '', '', False) if folder else 'All Sounds',
                     'kind': 'keyed', 'zones': zones, 'release': [], '_folder': folder})
        return arts
    # synth style sound sets: group register splits (LO/MED/HI) into one multisample
    reg_re = re.compile(r'^(?P<base>.*?)(?P<reg>LOW|LO|MED|HIGH|HI)(?P<num>\d?)$')
    groups = collections.OrderedDict()
    for e in sorted(el, key=lambda e: natural_key(e['stem'])):
        m = reg_re.match(e['stem'])
        base = m.group('base') if m and (m.group('base') or True) else e['stem']
        groups.setdefault(base if m else e['stem'], []).append((e, m))
    # a group with only a single member is just a sound
    for base, members in groups.items():
        zones = []
        for e, m in members:
            f = e['f']
            root = None; tune = 0
            cand = [x for x in (e['f'], e['f2']) if x is not None and x.det is not None]
            cand = [x for x in cand if x.conf <= 0.2 or (x.conf <= 0.3 and abs(x.det - round(x.det)) <= 0.2)]
            if cand:
                x = min(cand, key=lambda q: q.conf)
                root = int(round(x.det))
                if abs(x.det - root) <= 0.5 and x.conf <= 0.10:
                    tune = int(round((root - x.det) * 100.0))
            if root is None:
                u = f.info.get('unity')
                root = u if u is not None else 60
            z = make_zone(e, root, 0, '')
            if tune: z['tune'] = max(-45, min(45, tune))
            zones.append(z)
        nm = None
        if len(members) == 1:
            nm = members[0][0]['f'].info.get('inam') or members[0][0]['stem']
            nm = re.sub(r'\s+[LR]$', '', nm).strip()
        else:
            nm = re.sub(r'\s*\((Lo|Hi|Low|High)\)', '', members[0][0]['f'].info.get('inam') or '').strip()
            nm = re.sub(r'\s+(L|R|Lo|Hi|Low|High|Med|Left|Rite|Right)\b.*$', '', nm).strip() or (prettify_word(base) if base else 'Multisample')
        arts.append({'name': nm, 'kind': 'pitched', 'zones': zones, 'release': [], 'soundset': True})
    return arts

# --------------------------------------------------------------------------------------
# 6.  Finish: key ranges, velocity layer ranks, names, JSON assembly
# --------------------------------------------------------------------------------------
def finish_instrument(iid, fl, artics, report):
    cat = iid.split('/')[0]
    parent = iid.rsplit('/', 1)[0] if '/' in iid else ''
    # drop empties
    artics = [a for a in artics if a['zones']]
    # ---------- keyed layout -----------------------------------------------------------
    total_keyed = sum(len(a['zones']) for a in artics if a['kind'] == 'keyed')
    # a keyed articulation in an instrument whose other articulations are pitched stays a separate articulation;
    # in a pure percussion instrument everything goes on one keyboard layout
    pure_perc = all(a['kind'] == 'keyed' for a in artics)
    if pure_perc:
        merged = []
        for a in artics:
            for z in a['zones']:
                z['_sub'] = a.get('_folder', '')
                merged.append(z)
        merged_sorted = sorted(merged, key=lambda z: (natural_key(z['_sub']), natural_key(z['_stem'])))
        start = 36 if len(merged_sorted) <= 92 else max(0, 128 - len(merged_sorted))
        for i, z in enumerate(merged_sorted):
            z['key'] = start + i
            z['root'] = z['key']
            sub = z['_sub'].lower()
            if re.search(r'hihats/(closed|open)$|(^|/)hat$', sub):
                z['choke'] = 1
        artics = [{'name': 'All Sounds', 'kind': 'keyed', 'zones': merged_sorted, 'release': []}]
    else:
        for a in artics:
            if a['kind'] == 'keyed':
                zs = sorted(a['zones'], key=lambda z: natural_key(z['_stem']))
                start = 36
                for i, z in enumerate(zs):
                    z['key'] = start + i; z['root'] = z['key']
    # ---------- pitched: octave normalisation + key ranges + layer ranks -----------------
    pitched = [a for a in artics if a['kind'] == 'pitched']
    allroots = [z['root'] for a in pitched for z in a['zones']]
    shift = 0
    if len(set(allroots)) >= 3:
        med = statistics.median(allroots)
        while med + shift > 78: shift -= 12
        while med + shift < 30: shift += 12
        if shift:
            for a in pitched:
                for z in a['zones'] + a['release']:
                    z['root'] += shift
            report.append(('OCTAVE', iid, 'roots shifted by %+d semitones to bring the instrument into the playable range' % shift))
    for a in pitched:
        assign_ranges(a)
    # ---------- finalise articulations -----------------------------------------------
    # unique names
    seen = collections.Counter()
    for a in artics:
        seen[a['name']] += 1
    cnt = collections.Counter()
    for a in artics:
        if seen[a['name']] > 1:
            cnt[a['name']] += 1
            a['name'] += ' %d' % cnt[a['name']]
    # sort articulations: sustain-like first
    def art_rank(a):
        n = a['name'].lower()
        for i, w in enumerate(['sustain', 'sus', 'main', 'single', 'mono', 'solo']):
            if w in n: return (i, n)
        return (50, n)
    if not pure_perc:
        artics.sort(key=art_rank)
    # nlayers
    nl = 1
    for a in artics:
        nl = max(nl, a.get('nlayers', 1))
    name = INSTR_NAMES.get(iid)
    if not name:
        last = iid.split('/')[-1]
        zs = artics[0]['zones']
        if len(artics) == 1 and len(zs) == 1:
            name = zs[0]['n']; name = re.sub(r'\s+[LR]$', '', name).strip() or prettify_word(last)
        else:
            name = prettify_word(last)
    group = ''
    # nearest known container
    p = iid
    while '/' in p:
        p = p.rsplit('/', 1)[0]
        if p in GROUP_NAMES:
            group = GROUP_NAMES[p]; break
    if len(artics) == 1 and len(artics[0]['zones']) == 1 and iid.startswith('SYNTHS/VARIOUS/'):
        pass
    nsamples = sum(len(a['zones']) + len(a['release']) for a in artics)
    nfiles = sum((2 if z.get('f2') else 1) for a in artics for z in a['zones'] + a['release'])
    kind = 'keyed' if pure_perc else 'pitched'
    allz = [z for a in artics for z in a['zones']]
    inst = {'id': iid, 'cat': cat, 'name': name, 'group': group, 'kind': kind,
            'nsamples': nsamples, 'nlayers': nl, 'xfade': 16, 'oneshot': kind == 'keyed',
            'artics': []}
    if kind == 'keyed':
        inst['keylo'] = min(z['key'] for z in allz); inst['keyhi'] = max(z['key'] for z in allz)
    else:
        pz = [z for z in allz if 'klo' in z]
        if pz:
            inst['keylo'] = min(z['klo'] for z in pz); inst['keyhi'] = max(z['khi'] for z in pz)
            inst['rootlo'] = min(z['root'] for z in pz); inst['roothi'] = max(z['root'] for z in pz)
    if shift: inst['octshift'] = shift
    for a in artics:
        zs = a['zones']
        for z in zs + a['release']:
            for k in [k for k in z if k.startswith('_')]:
                z.pop(k)
        out = {'name': a['name'], 'kind': a['kind'], 'zones': zs}
        if a['release']: out['release'] = a['release']
        out['nlayers'] = a.get('nlayers', 1)
        inst['artics'].append(out)
    # keyed 'choke' / name fix for pure single-sample SYNTHS/VARIOUS style: name from INAM
    return inst

def assign_ranges(a):
    """key ranges (nearest sample, per velocity layer) + layer ranks"""
    zs = a['zones']
    layers = sorted(set(z.get('_ord', 5) for z in zs))
    rank = {o: i for i, o in enumerate(layers)}
    a['nlayers'] = len(layers)
    for z in zs:
        z['layer'] = rank[z.get('_ord', 5)]
    # per layer, split keys between neighbours at the midpoint
    for lay in range(len(layers)):
        lz = sorted([z for z in zs if z['layer'] == lay], key=lambda z: (z['root'], z['f']))
        # merge equal roots (same layer, same root -> alternates), they share a range
        roots = sorted(set(z['root'] for z in lz))
        n = len(roots)
        ext = 7 if n >= 3 else (14 if n == 2 else 36)
        bounds = {}
        for i, r in enumerate(roots):
            lo = 0 if False else (r - ext if i == 0 else (roots[i - 1] + r + 1) // 2 + (0 if (roots[i - 1] + r) % 2 == 0 else 0))
            hi = (r + ext) if i == n - 1 else (r + roots[i + 1]) // 2
            if i > 0:
                lo = (roots[i - 1] + r) // 2 + 1
            bounds[r] = (max(0, lo), min(127, hi))
        for z in lz:
            z['klo'], z['khi'] = bounds[z['root']]
    # strip internal helpers handled later

def pretty_cat(c): return CATEGORY_NAMES.get(c, c.title())

def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    flags = [a for a in sys.argv[1:] if a.startswith('--')]
    if not args:
        print(__doc__); sys.exit(1)
    root = args[0]
    out = args[1] if len(args) > 1 else 'Samples94_map.json'
    detect = '--no-detect' not in flags
    if detect and not HAVE_NUMPY:
        print('numpy not available: continuing WITHOUT pitch detection (file names / smpl chunk only)')
        detect = False
    cache_path = os.path.join(os.path.dirname(os.path.abspath(out)), '.s94_detect_cache.json')
    cache = {}
    if detect and os.path.exists(cache_path):
        try: cache = {k: tuple(v) for k, v in json.load(open(cache_path)).items()}
        except Exception: cache = {}
    insts, report = analyse(root, detect, cache)
    if detect:
        json.dump(cache, open(cache_path, 'w'))
    cats = collections.OrderedDict((c, []) for c in CATEGORY_ORDER)
    for i in insts:
        cats.setdefault(i['cat'], []).append(i)
    doc = {'format': 'samples94-map', 'version': 1, 'root': 'Samples94', 'categories': []}
    for c, lst in cats.items():
        if not lst: continue
        lst.sort(key=lambda i: (i['group'] or '', natural_key(i['name'])))
        doc['categories'].append({'id': c, 'name': pretty_cat(c), 'instruments': lst})
    with open(out, 'w') as fh:
        json.dump(doc, fh, separators=(',', ':'), ensure_ascii=False)
    n_i = len(insts); n_s = sum(i['nsamples'] for i in insts)
    print('instruments: %d   samples mapped: %d   -> %s (%.0f KB)' % (n_i, n_s, out, os.path.getsize(out) / 1024))
    with open(os.path.splitext(out)[0] + '_report.txt', 'w') as fh:
        for r in report: fh.write('\t'.join(map(str, r)) + '\n')
    print('report: %d notes' % len(report))

if __name__ == '__main__':
    main()
