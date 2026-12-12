"""Index vanilla place mentions by FormID, without shipping localized text."""

import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path
import re
import struct
import unicodedata
import zlib

from interior_anchors import subs
from site_ids import canonical_site_id
from walk_routes import read_json


REVIEWED = {
    0x000B13D8: [('quincy_ruins', 1, '', 0x00019FD9)],
    0x000B13ED: [('quincy_ruins', 1, 'gunners', 0x00019FD9)],
    0x000B13F3: [('quincy_ruins', 1, '', 0x00019FD9)],
    0x0001DC8A: [('quincy_ruins', 1, '', 0x00019FD9), ('lexington', 1, 'ghouls', 0x00019FD9)],
    0x0011CDAC: [('mass_pike_interchange', 2, 'gunners', 0x0002740E)],
}

# A longer landmark match wins over a shorter name inside it. Ambiguous aliases
# have context checks, kept here with the names so they can be reviewed together.
ALIASES = {
    'quincy_ruins': ('Quincy', 'Quincy Massacre'),
    'cambridge_police_station': ('Cambridge PD',),
    'national_guard_training_yard': ('National Guard Training Center',),
    'museum_of_freedom': ('Concord Museum',),
    'the_castle': ('Fort Independence',),
    'four_leaf_fishpacking_plant': ('Four Leaf Fishpacking',),
}

AMBIGUOUS = {'bank', 'bunker', 'cave', 'church', 'factory', 'hospital', 'park', 'ruins', 'shack', 'station', 'vault'}
CONTEXT = {
    'the castle': r'\b(?:Minutemen|Radio Freedom|independence|armory|the General|Ronnie Shaw)\b',
    'salem': r'\b(?:mirelurks?|witchcraft|Militia|Barney|Rook|coastal town|town of Salem|Salem village)\b',
}
QUINCY_OTHER = re.compile(r'\bQuincy\s+(?:Bay|Killmeisters?|Police Station|Quarries|Quarry)\b', re.I)
DIRECTIONS = re.compile(r'\b(?:head (?:over )?to|meet (?:me|us) at|travel to|marked .*map|go to|located (?:at|in))\b', re.I)


def text_key(text):
    return unicodedata.normalize('NFKC', text).replace('\u2019', "'")


def tables(directory):
    out = {}
    for extension in ('STRINGS', 'DLSTRINGS', 'ILSTRINGS'):
        blob = (directory / f'Fallout4_en.{extension}').read_bytes()
        count = struct.unpack_from('<I', blob)[0]
        base = 8 + count * 8
        table = {}
        for key, offset in struct.iter_unpack('<II', blob[8:base]):
            start = base + offset
            if extension == 'STRINGS':
                end = blob.index(b'\0', start)
            else:
                size = struct.unpack_from('<I', blob, start)[0]
                start += 4
                end = start + max(0, size - 1)
            table[key] = text_key(blob[start:end].decode('utf8', 'replace'))
        out[extension] = table
    return out


def esm_records(path):
    data = path.read_bytes()
    top_groups = {b'QUST', b'DIAL', b'SCEN', b'BOOK', b'TERM', b'NOTE'}
    types = top_groups | {b'INFO'}

    def walk(start, end, quest, topic):
        while start < end:
            sig, size, flags, fid = struct.unpack_from('<4sIII', data, start)
            if sig == b'GRUP':
                group_type = fid
                if group_type or data[start + 8:start + 12] in top_groups:
                    yield from walk(start + 24, start + size, flags if group_type == 10 else quest,
                                    flags if group_type == 7 else topic)
                start += size
                continue
            if sig in types:
                fields = data[start + 24:start + 24 + size]
                if flags & 0x40000:
                    fields = zlib.decompress(fields[4:])
                yield sig, fid, quest, topic, list(subs(fields))
            start += size + 24

    return walk(0, len(data), 0, 0)


def names_for(sites):
    names = defaultdict(set)
    for site in sites:
        for name in (site['name'], *ALIASES.get(site['id'], ())):
            name = text_key(name)
            if len(name) >= 4 and name.casefold() not in AMBIGUOUS:
                names[name].add(site['id'])
    # Identical names can mean different places. Leave those for a reviewed record.
    names = {name: next(iter(ids)) for name, ids in names.items() if len(ids) == 1}
    alternatives = (re.escape(name) for name in sorted(names, key=len, reverse=True))
    regex = re.compile(r'(?<!\w)(?:' + '|'.join(alternatives) + r')(?!\w)', re.I)
    return regex, {name.casefold(): site for name, site in names.items()}


def identify(text, regex, names):
    hits = {}
    for match in regex.finditer(text):
        name = match[0].casefold()
        context = text[max(0, match.start() - 145):match.end() + 145]
        if name == 'quincy' and QUINCY_OTHER.match(text, match.start()):
            continue
        if name in CONTEXT and not re.search(CONTEXT[name], context, re.I):
            continue
        if ' ' not in name and match[0][0].islower():
            continue
        sentence = re.split(r'[.!?\n]', text[max(0, match.start() - 85):match.start()])[-1]
        level = 2 if DIRECTIONS.search(sentence) else 1
        site = names[name]
        if site not in hits or hits[site][0] < level:
            hits[site] = (level, match[0])
    return hits


def form_text(fields, tags, strings, fallback=None):
    return '\n'.join(strings.get(key, (fallback or {}).get(key, '')) for tag, payload in fields
                     if tag in tags and len(payload) == 4 for key in [struct.unpack('<I', payload)[0]])


def term_entries(fields):
    item = []
    item_id = 0
    for tag, value in fields:
        if tag == b'ITXT':
            if item:
                yield item_id, item
            item_id, item = 0, []
        elif tag == b'ITID' and len(value) == 2:
            item_id = struct.unpack('<H', value)[0]
        if tag in (b'BTXT', b'ITXT', b'UNAM', b'WNAM'):
            item.append((tag, value))
    if item:
        yield item_id, item


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('esm', type=Path)
    parser.add_argument('strings', type=Path)
    parser.add_argument('sites', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--review', type=Path)
    args = parser.parse_args()

    sites = [dict(site, id=canonical_site_id(site['id'])) for site in read_json(args.sites)['sites']]
    regex, names = names_for(sites)
    strings = tables(args.strings)
    il, dl, short = (strings[k] for k in ('ILSTRINGS', 'DLSTRINGS', 'STRINGS'))
    records = list(esm_records(args.esm))
    editor_ids = {form: next((value.rstrip(b'\0').decode('ascii', 'replace') for tag, value in fields if tag == b'EDID'), '')
                  for _, form, _, _, fields in records}
    topic_lines = defaultdict(list)
    scenes = {}
    for kind, form, _, topic, fields in records:
        if kind == b'INFO':
            topic_lines[topic].append(form_text(fields, {b'NAM1'}, il))
        if kind == b'SCEN':
            scenes[form] = [struct.unpack('<I', value)[0] for tag, value in fields if tag == b'DATA' and len(value) == 4]
    result = {kind: {} for kind in ('INFO', 'BOOK', 'NOTE', 'TERM')}
    review = []
    found_reviewed = set()

    def add(form_type, form, text, editor, item=None):
        hits = identify(text, regex, names)
        claims = {site: (level, alias, '', 0) for site, (level, alias) in hits.items()}
        if form_type == 'INFO' and form in REVIEWED:
            found_reviewed.add(form)
            for site, level, holder, speaker in REVIEWED[form]:
                claims[site] = (level, hits.get(site, (1, 'Reviewed context'))[1], holder, speaker)
        if not claims:
            return
        if form_type != 'INFO' or 'radio' not in editor.lower():
            radio = False
        else:
            radio = True
        key = f'{form:08X}' if item is None else f'{form:08X}:{item}'
        entries = []
        for site, (level, alias, holder, speaker) in sorted(claims.items()):
            entry = dict(site=site, level=level)
            if holder:
                entry['holder'] = holder
            if speaker:
                entry['speaker'] = f'{speaker:08X}'
            if radio:
                entry['radio'] = True
            entries.append(entry)
            review.append((form_type, key, site, level, holder, entry.get('speaker', ''), alias, editor, radio))
        result[form_type][key] = entries

    for kind, form, quest, _, fields in records:
        editor = editor_ids.get(quest if kind == b'INFO' else form, '')
        if kind == b'INFO':
            add('INFO', form, form_text(fields, {b'NAM1'}, il), editor)
        elif kind == b'BOOK':
            add('BOOK', form, form_text(fields, {b'FULL'}, short) + '\n' + form_text(fields, {b'DESC'}, dl, il), editor)
        elif kind == b'NOTE':
            title = form_text(fields, {b'FULL'}, short)
            note_type = next((value[0] for tag, value in fields if tag == b'DNAM' and value), -1)
            target = next((struct.unpack('<I', value)[0] for tag, value in fields if tag == b'SNAM' and len(value) == 4), 0)
            transcript = '\n'.join(line for topic in scenes.get(target, ()) for line in topic_lines[topic]) if note_type == 1 else ''
            add('NOTE', form, title + '\n' + transcript, editor)
        elif kind == b'TERM':
            for item, contents in term_entries(fields):
                body = form_text(contents, {b'BTXT', b'ITXT', b'UNAM', b'WNAM'}, short)
                add('TERM', form, body, editor, item)

    if found_reviewed != set(REVIEWED):
        parser.error('Missing reviewed INFO FormIDs')
    for form_type, entries in result.items():
        print(f'{form_type}: {len(entries)} records')
    formatted = ['{']
    for i, (form_type, entries) in enumerate(result.items()):
        formatted.append(f'  "{form_type}": {{')
        formatted.append(',\n'.join(f'    "{key}": {json.dumps(value, ensure_ascii=True)}' for key, value in sorted(entries.items())))
        formatted.append('  }' + (',' if i < len(result) - 1 else ''))
    formatted.append('}')
    args.output.write_text('\n'.join(formatted) + '\n', encoding='utf8')
    if args.review:
        with args.review.open('w', encoding='utf-8-sig', newline='') as handle:
            writer = csv.writer(handle, delimiter='\t')
            writer.writerow(('type', 'form or form:item', 'site', 'level', 'holder', 'speaker form', 'matched alias', 'editor ID', 'radio'))
            writer.writerows(sorted(review))
            writer.writerow(())
            writer.writerow(('site', 'reviewed alias'))
            writer.writerows((site, alias) for site, aliases in sorted(ALIASES.items()) for alias in aliases)


if __name__ == '__main__':
    main()
