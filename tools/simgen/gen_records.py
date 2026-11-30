"""Generates a record of src/sim and its field map from the table of its fields (docs/behaviour/<record>-fields.tsv).

  py -I tools/simgen/gen_records.py <repository root> car|race|words|spec|model [--check | --fold]
  py -I tools/simgen/gen_records.py <repository root> --selftest

writes src/sim/car_record.h (the struct, without a single guest offset) and tests/v1/thunks/car_map.h (the field map, which holds the
offsets), both marked as generated. The table is the one place a field is named, typed, classed and placed; rename a field there and run this
again. `--check` writes nothing and exits 1 when a generated file differs from what the table gives (a ctest); `--selftest` shows that it does.

The table is the base (docs/behaviour/<record>-fields.tsv) plus the fragments in docs/behaviour/<record>-fields.d/*.tsv (their order does not
matter: their rows never overlap). A conversion's pull request edits only its own fragment (the same columns and header line, the first four
columns required; a row that gives no more keeps the source, hints, reads and writes of the row it replaces), so that two pull requests never
edit the same lines of the base. A fragment row is keyed by its offset: it replaces the base row there (a rename, a retype, a new source) or,
with no base row there, adds a field. It also takes in the `unknown<OFFSET>` placeholder rows it covers (an array made of six unnamed words),
and only those; a split of a named row is a fragment row at its offset and more after it. Every row it takes must be covered whole by fragment
rows (no byte leaves the map by a retype to something narrower). Two fragment rows that cover the same bytes are refused, whichever files
they are in: two pull requests never rename the same row. `--fold` moves the fragments into the base table and deletes them (the lead does
it between waves; it writes nothing unless the folded table generates the same files).

Table columns: offset (hex), type, name, class, source, hints, reads, writes.
  type: u8 s8 u16 s16 u32 s32 float vec4 mat4, `ref` (a u32 that holds a guest pointer: an index once the loader turns it into one), with an
        optional [count] for an array (`vec4[4]`), or the name of a sub-record kind listed in SUBRECORDS (its own map, repeated `count` times
        at `stride`; a row inside its range is an error: the sub-record's map owns those bytes).
  class: State, Output, External (read by the tree, never written by the ported code) or Data (constants of the loader). The original's work
         record (the scratchpad) is not a record of the port and has no table here (register rows D19 and D33; behaviour/scratch-census.md).
  A record with a `body` entry in RECORDS (the car) keeps its rows of class Data out of the record: they are written as a record of their own
  (src/sim/car_body_record.h, tests/v1/thunks/car_body_map.h, `sim::CarBody` and `kCarBodyMap`) over the same block of the game, so that no byte is
  in both maps. A Data row is what the set-up wrote once and no function of the tree writes (register row D18, simstate.md 7.14). The `Wheels` row stays
  State; the body holds the wheels' constants beside it as `wheels` (`sim::WheelBodies`, BODY_OF), with the hand-written map of the wheel's body repeated.
Every error names the line of the table.
"""
import os
import re
import sys

TYPES = {
    'u8': ('std::uint8_t', 1, 1), 's8': ('std::int8_t', 1, 1), 'u16': ('std::uint16_t', 2, 2), 's16': ('std::int16_t', 2, 2),
    'u32': ('std::uint32_t', 4, 4), 's32': ('std::int32_t', 4, 4), 'float': ('float', 4, 4), 'ref': ('std::uint32_t', 4, 4),
    'vec4': ('core::Vec4', 16, 16), 'mat4': ('core::Mat4', 64, 16),
}  # C++ type, bytes, alignment of the offset in the game's block
CLASSES = ('State', 'Output', 'External', 'Data')
KEYWORDS = set('''alignas alignof and asm auto bool break case catch char class const constexpr continue decltype default delete do double else
enum errno explicit export extern false float for friend goto if inline int long main mutable namespace new noexcept not nullptr operator or
private protected public register return short signed sizeof static struct switch template this throw true try typedef typeid typename union
unsigned using virtual void volatile while xor
and_eq bitand bitor compl not_eq or_eq xor_eq concept requires co_await co_return co_yield consteval constinit char8_t char16_t char32_t wchar_t
static_assert thread_local const_cast dynamic_cast reinterpret_cast static_cast'''.split())

# Sub-record kinds: C++ type, header, the map's name and header, how many, the stride in the game's block and the extent of one.
# `absolute`: the sub-record's map already holds offsets in the parent's block.
SUBRECORDS = {
    'Wheels': dict(cpp='sim::Wheels', include='sim/wheel_record.h', map='kWheelMap', map_include='wheel_map.h', count=4, stride=0x1E0, bytes=1392),
    # the body half of the wheels (D18, simstate.md 7.14): not a row of any table; a record with a `body` gets one beside its `Wheels` row (BODY_OF)
    'WheelBodies': dict(cpp='sim::WheelBodies', include='sim/wheel_body_record.h', map='kWheelBodyMap', map_include='wheel_body_map.h', count=4, stride=0x1E0,
                        bytes=160),
    'CarWheelCounts': dict(cpp='sim::CarWheelCounts', include='sim/wheel_record.h', map='kCarWheelCountsMap', map_include='wheel_map.h', count=1,
                           stride=8, absolute=True, at=0xC40, bytes=8),
}

# A sub-record whose constants are the body's: the body of a record that has one holds `BODY_OF[kind]` at the same offset (the sub-record keeps its state half).
BODY_OF = {'Wheels': 'WheelBodies'}

RECORDS = {
    # the rows of class Data are the car's body (D18, simstate.md 7.14): a record of their own over the same block, `SimData`'s, that no stage writes
    'car': dict(struct='Car', block=0xEE0, header='car_record.h', map_header='car_map.h', map_name='kCarMap', table='car-fields.tsv',
                body=dict(struct='CarBody', header='car_body_record.h', map_header='car_body_map.h', map_name='kCarBodyMap',
                          lead='the fields the set-up makes once and the update tree only reads (`SimData`, simstate.md 7.14)')),
    # the race: the course record (the hub, from 0x01DBFCE0) and the world record that follows it (from 0x01DC0130), 0xF1C bytes touched (simstate.md 7.6)
    'race': dict(struct='Race', block=0xF20, header='race_record.h', map_header='race_map.h', map_name='kRaceMap', table='race-fields.tsv', notes=False),
    # SimData (simstate.md 3, 9): a car's specification record (15 of 0x114 bytes) and the model block its geometry is built from (0x70 bytes)
    'spec': dict(struct='CarSpec', block=0x114, header='car_spec_record.h', map_header='car_spec_map.h', map_name='kCarSpecMap', table='car-spec-fields.tsv',
                 notes=False),
    'model': dict(struct='CarModel', block=0x70, header='car_model_record.h', map_header='car_model_map.h', map_name='kCarModelMap',
                  table='car-model-fields.tsv', notes=False),
    # the words of the data section the tree writes or the state needs, read from the global pointer (block from gp - 0x5BF0, 0x3D4 bytes)
    'words': dict(struct='GlobalWords', block=0x3D4, header='global_words_record.h', map_header='global_words_map.h', map_name='kGlobalWordsMap',
                  table='global-words-fields.tsv', notes=False, below_gp=0x5BF0),
}


class TableError(Exception):
    pass


def parse_type(text, where):
    m = re.fullmatch(r'(\w+)(?:\[(\d+)\])?', text)
    if not m or (m.group(1) not in TYPES and m.group(1) not in SUBRECORDS):
        raise TableError('%s: unknown type "%s"' % (where, text))
    return m.group(1), int(m.group(2)) if m.group(2) else None


def read_table(path):
    with open(path, encoding='utf-8') as table:
        return parse_rows(table.read().splitlines(), os.path.basename(path))


def parse_rows(lines, label):
    """The rows of one table file (the base or a fragment) given as its lines; `where` names the file and line in every error about a row."""
    rows = []
    if not lines or not lines[0].startswith('offset\t'):
        raise TableError('%s line 1: the header line (offset, type, name, class, ...) is missing' % label)
    for number, text in enumerate(lines, 1):
        if number == 1 or not text.strip():
            continue
        where = '%s line %d' % (label, number)
        cells = text.split('\t')
        if len(cells) < 4:
            raise TableError('%s: fewer than four columns' % where)
        try:
            offset = int(cells[0], 16)
        except ValueError:
            raise TableError('%s: "%s" is not a hexadecimal offset' % (where, cells[0]))
        base, count = parse_type(cells[1], where)
        name, kind = cells[2], cells[3]
        if not re.fullmatch(r'[a-z][A-Za-z0-9]*', name) or name in KEYWORDS:
            raise TableError('%s: "%s" is not an identifier for a member' % (where, name))
        if kind not in CLASSES:
            raise TableError('%s: unknown class "%s"' % (where, kind))
        if base in TYPES and offset % TYPES[base][2]:
            raise TableError('%s: %s at 0x%X is not aligned to %d' % (where, base, offset, TYPES[base][2]))
        if count == 0 or (base in SUBRECORDS and count):
            raise TableError('%s: a count of 0, or on a sub-record, is not allowed' % where)
        if base in SUBRECORDS and SUBRECORDS[base].get('at', offset) != offset:
            raise TableError('%s: %s is at 0x%X in its map' % (where, base, SUBRECORDS[base]['at']))
        width = TYPES[base][1] * (count or 1) if base in TYPES else SUBRECORDS[base]['count'] * SUBRECORDS[base]['stride']
        rows.append(dict(where=where, offset=offset, base=base, count=count, name=name, kind=kind, source=cells[4] if len(cells) > 4 else '',
                         width=width, align=min(TYPES[base][2], 4) if base in TYPES else 4, cells=cells))
    return rows


def fragments_dir(root, spec):
    return os.path.join(root, 'docs/behaviour', spec['table'][:-len('.tsv')] + '.d')


def read_fragments(directory):
    """The fragments of a table as (file name, rows), in file-name order; no directory is no fragments."""
    if not os.path.isdir(directory):
        return []
    return [(name, read_table(os.path.join(directory, name))) for name in sorted(os.listdir(directory)) if name.endswith('.tsv')]


def apply_fragments(base_rows, fragments):
    """The base rows with the fragments' rows put in, sorted by offset (the order of the fragments does not matter: their rows are disjoint).
    A fragment row replaces the base row at its offset and takes in the `unknown<OFFSET>` placeholders it covers. A base row it takes must be
    covered whole by fragment rows (no byte leaves the map: say what the rest is with `unknown<OFFSET>` rows of the fragment), and a named
    row that does not start where a fragment row starts is never taken. No two fragment rows may cover the same byte."""
    claims = sorted((r for _, rows in fragments for r in rows), key=lambda r: (r['offset'], r['width']))
    for a, b in zip(claims, claims[1:]):
        if b['offset'] < a['offset'] + a['width']:
            raise TableError('%s (%s at 0x%X) and %s (%s at 0x%X) cover the same bytes: two pull requests must not rename the same row' % (
                a['where'], a['name'], a['offset'], b['where'], b['name'], b['offset']))
    starts = {f['offset'] for f in claims}
    kept = []
    for b in base_rows:
        end = b['offset'] + b['width']
        over = [f for f in claims if f['offset'] < end and f['offset'] + f['width'] > b['offset']]
        if not over:
            kept.append(b)
            continue
        if b['offset'] not in starts and b['name'] != 'unknown%X' % b['offset']:
            raise TableError('%s (%s at 0x%X) covers %s (%s at 0x%X), a named field: only a placeholder row `unknown<OFFSET>` can be taken in' % (
                over[0]['where'], over[0]['name'], over[0]['offset'], b['where'], b['name'], b['offset']))
        covered = sum(min(end, f['offset'] + f['width']) - max(b['offset'], f['offset']) for f in over)
        if covered != b['width']:
            raise TableError('%s (%s at 0x%X) takes %s (%s at 0x%X, %d bytes) and leaves %d of its bytes unmapped: add `unknown<OFFSET>` rows for them' % (
                over[0]['where'], over[0]['name'], over[0]['offset'], b['where'], b['name'], b['offset'], b['width'], b['width'] - covered))
    for f in claims:
        old = next((b for b in base_rows if b['offset'] == f['offset']), None)
        if old is not None and len(f['cells']) < len(old['cells']):
            f['cells'] = f['cells'] + old['cells'][len(f['cells']):]  # the hints, reads and writes the fragment leaves out
        f['source'] = f['cells'][4] if len(f['cells']) > 4 else ''  # the source the row will have, in the generated header and once folded
    return sorted(kept + claims, key=lambda r: r['offset'])


def read_record_rows(root, spec):
    """The record's rows: the base table with the fragments put in."""
    base = read_table(os.path.join(root, 'docs/behaviour', spec['table']))
    return apply_fragments(base, read_fragments(fragments_dir(root, spec)))


def validate(rows, block):
    names = {}
    for r in rows:
        if r['name'] in names:
            raise TableError('%s: "%s" is also %s' % (r['where'], r['name'], names[r['name']]))
        names[r['name']] = r['where']
    ordered = sorted(rows, key=lambda r: r['offset'])
    for a, b in zip(ordered, ordered[1:]):
        if b['offset'] < a['offset'] + a['width']:
            raise TableError('%s (%s at 0x%X) overlaps %s (%s)' % (b['where'], b['name'], b['offset'], a['where'], a['name']))
    for r in ordered:
        if r['offset'] + r['width'] > block:
            raise TableError('%s: %s ends beyond the block of 0x%X bytes' % (r['where'], r['name'], block))


def layout(rows):
    """The members of the struct, widest alignment first so that nothing but its tail is padding, and its size."""
    members = sorted(rows, key=lambda r: (-r['align'], r['offset']))
    return members, sum(r['width'] for r in members if r['base'] in TYPES)


def human_name(struct):
    """`GlobalWords` -> `global words`."""
    return re.sub(r'(?<=[a-z0-9])(?=[A-Z])', ' ', struct).lower()


def render_struct(spec, members, size, trailer=()):
    subs = [r for r in members if r['base'] in SUBRECORDS]
    total = size + sum(SUBRECORDS[r['base']]['bytes'] for r in subs)
    pad = -total % 4
    uses_vectors = any(r['base'] in ('vec4', 'mat4') for r in members)
    includes = {'<cstdint>'} | ({'"core/vec4.h"'} if uses_vectors else set()) | ({'<cstring>'} if trailer else set())
    lines = []
    for r in members:
        if r['base'] in SUBRECORDS:
            includes.add('"%s"' % SUBRECORDS[r['base']]['include'])
            lines.append('  %s %s;' % (SUBRECORDS[r['base']]['cpp'], r['name']))
        else:
            decl = '%s %s%s;' % (TYPES[r['base']][0], r['name'], '[%d]' % r['count'] if r['count'] else '')
            note = r['kind'] + ('; ref: 0 none, else index + 1 once the loader has walked it (simstate.md 3.4), a guest pointer until then' if r['base'] == 'ref' else '')
            if spec.get('notes', True) and r['source'] not in ('generated', ''):
                note += '; ' + r['source']
            lines.append('  %-28s // %s' % (decl, note))
    if pad:
        lines.append('  %-28s // not a field: the %d bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them' % (
            'std::uint8_t tailPadding[%d];' % pad, pad))
    asserts = ['static_assert(sizeof(%s) == %d, "%s is not the size the generator counted");' % (SUBRECORDS[r['base']]['cpp'], SUBRECORDS[r['base']]['bytes'],
                                                                                           SUBRECORDS[r['base']]['cpp']) for r in subs]
    return ['#pragma once',
            '// GENERATED by tools/simgen/gen_records.py from docs/behaviour/%s: do not edit; rename or retype a field in the table and generate again.' % spec['table'],
            "// The %s record as %s. Where each sits in the game's block is the field map in" % (human_name(spec['struct']), spec.get('lead', "the update tree keeps it: the fields the tree touches and nothing else")),
            "// tests/v1/thunks/%s; the names are the document's, or `unknown<offset>` for a field the code reads or writes whose role is not known yet." % spec['map_header'],
            '', *['#include %s' % i for i in sorted(includes, key=lambda x: (x.startswith('"'), x))], '',
            'namespace kamata::sim {', '', 'struct %s {' % spec['struct'], *lines, '};', '',
            *(['static_assert(alignof(core::Vec4) == 4 && alignof(core::Mat4) == 4, "the record has no padding if a vector is 4-aligned");'] if uses_vectors else []),
            *asserts,
            'static_assert(sizeof(%s) == %d, "the record is its fields and nothing else: no padding, so a comparison by bytes is a comparison of the fields");' % (
                spec['struct'], total + pad),
            '', *trailer, '}  // namespace kamata::sim', '']


def render_map(spec, rows):
    plain = [r for r in rows if r['base'] not in SUBRECORDS]
    subs = [r for r in rows if r['base'] in SUBRECORDS]
    entries = []
    for r in plain:
        step = TYPES[r['base']][1]
        for i in range(r['count'] or 1):
            member = '%s[%d]' % (r['name'], i) if r['count'] else r['name']
            macro = 'KAMATA_REF' if r['base'] == 'ref' else 'KAMATA_FIELD'
            entries.append('    %s(sim::%s, %s, 0x%X, %s),' % (macro, spec['struct'], member, r['offset'] + i * step, r['kind']))
    repeats = []
    for r in subs:
        s = SUBRECORDS[r['base']]
        repeats.append('    repeatMap<%d>(%s, 0x%X, 0x%X, offsetof(sim::%s, %s), sizeof(%s) / %d, "%s")' % (
            s['count'], s['map'], 0 if s.get('absolute') else r['offset'], s['stride'], spec['struct'], r['name'], s['cpp'], s['count'], r['name']))
    includes = sorted({'"%s"' % SUBRECORDS[r['base']]['map_include'] for r in subs} | {'"field_map.h"', '"sim/%s"' % spec['header']})
    out = ['#pragma once',
           '// GENERATED by tools/simgen/gen_records.py from docs/behaviour/%s: do not edit. The field map of a %s (simstate.md 4 and 7): where each' % (spec['table'], human_name(spec['struct'])),
           '// member of sim::%s sits in the game\'s block of 0x%X bytes. The classes are the table\'s.' % (spec['struct'], spec['block']),
           '#include <array>', '', *['#include %s' % i for i in includes], '', 'namespace kamata::v1 {', '',
           'inline constexpr std::uint32_t k%sBlockBytes = 0x%X;' % (spec['struct'], spec['block']),
           *(['inline constexpr std::uint32_t k%sBelowGp = 0x%X;  // the block starts this many bytes below the global pointer' % (spec['struct'], spec['below_gp'])] if 'below_gp' in spec else []), '',
           'inline constexpr auto %sFields = std::to_array<FieldEntry>({' % spec['map_name'], *entries, '});', '']
    if repeats:
        out += ['inline constexpr auto %s = concatMaps(%sFields,' % (spec['map_name'], spec['map_name']), ',\n'.join(repeats), ');', '']
    else:
        out += ['inline constexpr auto %s = %sFields;' % (spec['map_name'], spec['map_name']), '']
    out += ['static_assert(validMap<k%sBlockBytes>(%s, sizeof(sim::%s), alignof(sim::%s)));' % (spec['struct'], spec['map_name'], spec['struct'], spec['struct']),
            '', '}  // namespace kamata::v1', '']
    return out


def render_files(root, spec, rows):
    """The generated files of a record, as {path: text}, from its rows: the record and its map, and, for a record with a `body`, the body's (the rows of
    class Data) in a record and a map of their own over the same block, so that no byte is in both maps."""
    validate(rows, spec['block'])
    body = spec.get('body')
    moved = [r for r in rows if body and r['kind'] == 'Data']
    for r in moved:
        if r['base'] in SUBRECORDS:
            raise TableError('%s: %s is Data, and a sub-record cannot move to the body' % (r['where'], r['name']))
    if body and not moved:
        raise TableError('%s has a body but no row of class Data: give it a Data row, or remove the body entry of RECORDS' % spec['table'])
    kept = [r for r in rows if r not in moved]
    # a sub-record with a body half (the wheels' constants) has its body beside the state half: a member of the body at the same offset
    body_rows = moved + [dict(r, base=BODY_OF[r['base']], kind='Data') for r in rows if body and r['base'] in BODY_OF]
    members, size = layout(kept)
    join = '\n'.join
    files = {os.path.join(root, 'src/sim', spec['header']): join(render_struct(spec, members, size)),
             os.path.join(root, 'tests/v1/thunks', spec['map_header']): join(render_map(spec, kept))}
    if body:
        body_spec = dict(spec, **body)
        body_members, body_size = layout(body_rows)
        files[os.path.join(root, 'src/sim', body['header'])] = join(render_struct(body_spec, body_members, body_size))
        files[os.path.join(root, 'tests/v1/thunks', body['map_header'])] = join(render_map(body_spec, body_rows))
    return files


def generate(root, which):
    spec = RECORDS[which]
    rows = read_record_rows(root, spec)
    return render_files(root, spec, rows), len(rows)


def write_all(files):
    for path, text in files.items():
        with open(path, 'w', newline='\n', encoding='utf-8') as out:
            out.write(text)


def stale_files(files):
    return [p for p, text in files.items() if not os.path.exists(p) or open(p, encoding='utf-8', newline='').read() != text]


def folded_lines(root, spec):
    """The lines of the base table with the fragments folded in: the header, then every row sorted by offset with all its columns."""
    with open(os.path.join(root, 'docs/behaviour', spec['table']), encoding='utf-8') as table:
        header = table.readline().rstrip('\n')
    width = len(header.split('\t'))
    return [header] + ['\t'.join(r['cells'] + [''] * (width - len(r['cells']))) for r in read_record_rows(root, spec)]


def fold(root, which):
    """Moves the fragments into the base table (the rows sorted by offset, every row with all its columns) and deletes them. The folded
    table is read back and must generate what the table and the fragments generate; only then is anything written or deleted."""
    spec = RECORDS[which]
    path = os.path.join(root, 'docs/behaviour', spec['table'])
    directory = fragments_dir(root, spec)
    fragments = read_fragments(directory)
    before = render_files(root, spec, read_record_rows(root, spec))
    lines = folded_lines(root, spec)
    if render_files(root, spec, parse_rows(lines, spec['table'])) != before:
        raise TableError('folding would change what the table generates; nothing was written')
    with open(path, 'w', newline='\n', encoding='utf-8') as out:
        out.write('\n'.join(lines) + '\n')
    for name, _ in fragments:
        os.remove(os.path.join(directory, name))
    return len(fragments)


def selftest(root):
    """A generated file that differs from the table's must be reported, and a table with a duplicate name must be refused.
    (The fragments are tested by tools/simgen/test_gen_records.py.)"""
    files, _ = generate(root, 'car')
    path = next(iter(files))
    changed = dict(files)
    changed[path] = files[path] + '// edited by hand\n'
    ok = not stale_files(files) and stale_files(changed) == [path]
    refused = False
    try:
        validate([dict(where='x line 2', name='a', offset=0, width=4), dict(where='x line 3', name='a', offset=4, width=4)], 16)
    except TableError:
        refused = True
    print('selftest:', 'ok' if ok and refused else 'FAILED')
    return 0 if ok and refused else 1


def main(argv):
    if '--selftest' in argv:
        return selftest(argv[1])
    root, which = argv[1], argv[2]
    try:
        if '--fold' in argv:
            if '--check' in argv:
                print('error: --fold and --check do not go together')
                return 1
            print('%s: %d fragments folded into the table; the generated files are unchanged' % (which, fold(root, which)))
            return 0
        files, count = generate(root, which)
    except TableError as error:
        print('error: ' + str(error))
        return 1
    if '--check' in argv:
        stale = stale_files(files)
        if stale:
            print('stale (run tools/simgen/gen_records.py): ' + ', '.join(stale))
            return 1
        return 0
    write_all(files)
    print('%s: %d rows' % (which, count))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
