"""Tests of the fragments of gen_records.py (docs/behaviour/<record>-fields.d/*.tsv), on a copy of the real car table in a temporary directory.

  py -I tools/simgen/test_gen_records.py            (a step of the ctest `simgen_selftest`, tests/simgen_checks.cmake)

The proof that a fragment changes nothing it should not: a table whose named rows are put back to placeholders, plus fragments that name them
again, generates byte for byte what the real table generates.
"""
import importlib.util
import os
import shutil
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
spec = importlib.util.spec_from_file_location('gen_records', os.path.join(ROOT, 'tools/simgen/gen_records.py'))
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)

REAL_TABLE = os.path.join(ROOT, 'docs/behaviour/car-fields.tsv')
NAMED = ('carsAhead', 'aheadGaps', 'largePush', 'along', 'segmentChanged')  # an array of refs, an array of words, and plain words


def lines_of(path):
    with open(path, encoding='utf-8', newline='') as f:
        return f.read().split('\n')[:-1]


def effective_table():
    """The real table as the generator sees it: the base table with the fragments of the real repository folded in (the lead folds them into the
    file between waves, so until then the base alone is not what the generated files come from)."""
    return gen.folded_lines(ROOT, gen.RECORDS['car'])


def split_off(lines, names):
    """The table without the named rows (they become placeholders `unknown<OFFSET>`, one per word of an array) and the named rows' own lines."""
    base, named = [lines[0]], []
    for line in lines[1:]:
        cells = line.split('\t')
        if cells[2] not in names:
            base.append(line)
            continue
        named.append(line)
        kind = cells[1].split('[')[0]
        count = int(cells[1].split('[')[1].rstrip(']')) if '[' in cells[1] else 1
        offset = int(cells[0], 16)
        for i in range(count):
            at = offset + 4 * i
            base.append('\t'.join(['0x%X' % at, kind, 'unknown%X' % at, cells[3], 'generated', '', '10', '20']))
    base.sort(key=lambda l: int(l.split('\t')[0], 16) if l is not lines[0] else -1)
    return base, named


class FragmentTest(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix='simgen_test_')
        self.addCleanup(shutil.rmtree, self.root)
        os.makedirs(self.behaviour())
        self.real = effective_table()

    def behaviour(self):
        return os.path.join(self.root, 'docs/behaviour')

    def put(self, name, lines):
        path = os.path.join(self.behaviour(), name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8', newline='') as f:
            f.write('\n'.join(lines) + '\n')

    @staticmethod
    def texts(files):
        """The generated texts, the car's record first and its map second (the tests read them by place), the body's two files after them."""
        return [text for _, text in sorted(files.items(), key=lambda item: ('car_body' in item[0], item[0]))]

    def generate(self):
        files, _ = gen.generate(self.root, 'car')
        return self.texts(files)

    def real_output(self):
        files, _ = gen.generate(ROOT, 'car')
        return self.texts(files)

    def split(self, *fragment_names):
        """Writes the table without the named rows and the named rows spread over fragment files (a row is cut to its first five columns in
        the first file, whole in the others); returns the real lines of the rows."""
        base, named = split_off(self.real, NAMED)
        self.put('car-fields.tsv', base)
        shutil.rmtree(os.path.join(self.behaviour(), 'car-fields.d'), ignore_errors=True)
        header = self.real[0]
        for i, name in enumerate(fragment_names):
            mine = named[i::len(fragment_names)]
            self.put('car-fields.d/' + name, [header] + [('\t'.join(l.split('\t')[:5]) if i == 0 else l) for l in mine])
        return named

    def test_fragments_give_what_the_whole_table_gives(self):
        self.split('a-first.tsv', 'b-second.tsv')
        self.assertEqual(self.generate(), self.real_output())

    def test_one_fragment_or_five_give_the_same(self):
        self.split('only.tsv')
        one = self.generate()
        self.split(*('f%d.tsv' % i for i in range(5)))
        self.assertEqual(one, self.generate())

    def test_the_order_of_the_fragments_changes_nothing(self):
        self.split('a.tsv', 'b.tsv', 'c.tsv')
        forward = self.generate()
        self.split('c.tsv', 'b.tsv', 'a.tsv')  # the same rows under the other file names
        self.assertEqual(self.generate(), forward)

    def test_a_row_alone_in_a_gap_is_a_new_field(self):
        base, named = split_off(self.real, ('segmentChanged',))
        base = [l for l in base if not l.split('\t')[2].startswith('unknown1C4')]
        self.put('car-fields.tsv', base)
        self.put('car-fields.d/new.tsv', [self.real[0], named[0]])
        self.assertEqual(self.generate(), self.real_output())

    def test_two_fragments_that_name_the_same_row_are_refused(self):
        self.split('a.tsv', 'b.tsv')
        line = '0x1C4\tu32\tother\tState\tsomeone else'
        self.put('car-fields.d/c-clash.tsv', [self.real[0], line])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        message = str(caught.exception)
        self.assertIn('c-clash.tsv line 2', message)
        self.assertTrue('a.tsv' in message or 'b.tsv' in message, message)
        self.assertIn('same row', message)

    def test_two_fragments_that_overlap_are_refused_wherever_they_start(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/a.tsv', [self.real[0], '0xD98\tref[7]\tfirstList\tState\ta'])
        self.put('car-fields.d/b.tsv', [self.real[0], '0xDA0\tref\tinsideIt\tState\tb'])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('cover the same bytes', str(caught.exception))

    def test_a_fragment_does_not_swallow_a_named_field(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/wide.tsv', [self.real[0], '0xD98\tref[8]\twider\tState\tx'])  # reaches aheadGaps at 0xDB4
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('named field', str(caught.exception))
        self.assertIn('aheadGaps', str(caught.exception))

    def test_a_mistake_in_a_fragment_names_its_file_and_line(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/bad.tsv', [self.real[0], '', '0x4\tu32\tnot an identifier\tState\tx'])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('bad.tsv line 3', str(caught.exception))

    def test_a_name_used_twice_is_refused_naming_both_places(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/dup.tsv', [self.real[0], '0x1C4\tu32\talong\tState\tx'])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('dup.tsv line 2', str(caught.exception))
        self.assertIn('car-fields.tsv line', str(caught.exception))

    def test_fold_keeps_the_output_and_removes_the_fragments(self):
        self.split('a.tsv', 'b.tsv')
        before = self.generate()
        self.assertEqual(gen.fold(self.root, 'car'), 2)
        self.assertFalse(os.listdir(os.path.join(self.behaviour(), 'car-fields.d')))
        self.assertEqual(self.generate(), before)
        folded = lines_of(os.path.join(self.behaviour(), 'car-fields.tsv'))
        self.assertEqual([l.split('\t')[0] for l in folded[1:]], [l.split('\t')[0] for l in self.real[1:]])
        self.assertTrue(all(len(l.split('\t')) == 8 for l in folded))
        # the rows given whole in the second fragment come back as the real table has them
        self.assertTrue(set(l for l in self.real if l.split('\t')[2] in ('along', 'carsAhead')) <= set(folded))

    def test_no_fragment_directory_is_no_fragments(self):
        self.put('car-fields.tsv', self.real)
        self.assertEqual(self.generate(), self.real_output())

    def test_a_row_that_gives_four_columns_keeps_the_source_of_the_row_it_replaces(self):
        self.put('car-fields.tsv', self.real)
        old = next(l for l in self.real if l.split('\t')[2] == 'segmentChanged')
        self.put('car-fields.d/rename.tsv', [self.real[0], '0x1C4\tu32\tsegmentMoved\tState'])
        struct = self.generate()[0]
        line = next(l for l in struct.split('\n') if 'segmentMoved' in l)
        self.assertIn(old.split('\t')[4], line)
        gen.fold(self.root, 'car')
        self.assertEqual(self.generate()[0], struct)

    def test_a_fragment_without_its_header_is_refused(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/nohead.tsv', ['0x1C4\tu32\tsegmentMoved\tState\tx'])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('nohead.tsv line 1', str(caught.exception))

    def test_no_byte_leaves_the_map(self):
        # the vec4 at 0x0 was a placeholder (unknown0) until a conversion named it: put it back, so that a row over it can leave bytes unmapped
        table = [self.real[0]] + [('0x0\tvec4\tunknown0\tState\tgenerated' if row.split('\t')[0] == '0x0' else row) for row in self.real[1:]]
        self.put('car-fields.tsv', table)
        for line in ('0x0\tfloat\tnarrow\tState\tx',  # over the vec4 unknown0, leaving twelve bytes
                     '0x2\tu16\tinside\tState\tx'):  # starting inside it
            self.put('car-fields.d/lossy.tsv', [self.real[0], line])
            with self.assertRaises(gen.TableError) as caught:
                self.generate()
            self.assertIn('unmapped', str(caught.exception))

    def test_a_named_row_can_be_split_by_a_fragment(self):
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/split.tsv', [self.real[0]] + ['0x%X\tfloat\tposition%s\tState\tsplit' % (0x10 + 4 * i, 'XYZW'[i]) for i in range(4)])
        files = self.generate()
        self.assertTrue(all('position%s' % c in files[0] for c in 'XYZW'))
        self.assertNotIn(' carPosition;', files[0])

    def test_the_rows_of_class_data_are_the_body_and_leave_the_car(self):
        # a row that is Data moves to the body's record and map (the real table's own Data rows are there too: the mass and its family); turning it back to State
        # puts it in the car again
        self.put('car-fields.tsv', self.real)
        self.put('car-fields.d/body.tsv', [self.real[0], '0x1C4\tu32\tsegmentChanged\tData\tx'])
        record, car_map, body_record, body_map = self.generate()
        self.assertNotIn(' segmentChanged;', record)
        self.assertNotIn('segmentChanged', car_map)
        self.assertIn(' segmentChanged;', body_record)
        self.assertIn('KAMATA_FIELD(sim::CarBody, segmentChanged, 0x1C4, Data)', body_map)
        self.put('car-fields.d/body.tsv', [self.real[0], '0x1C4\tu32\tsegmentChanged\tState\tx'])
        record, _, body_record, _ = self.generate()
        self.assertIn(' segmentChanged;', record)
        self.assertNotIn('segmentChanged', body_record)

    def test_a_body_with_no_data_row_is_refused(self):
        # every Data row put back to State: the record has a body entry and nothing to put in it
        self.put('car-fields.tsv', [self.real[0]] + [row.replace('	Data	', '	State	') for row in self.real[1:]])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('no row of class Data', str(caught.exception))

    def test_a_sub_record_cannot_be_the_body(self):
        self.put('car-fields.tsv', self.real)
        wheels = next(l for l in self.real if l.split('\t')[1] == 'Wheels').split('\t')
        wheels[3] = 'Data'
        self.put('car-fields.d/body.tsv', [self.real[0], '\t'.join(wheels)])
        with self.assertRaises(gen.TableError) as caught:
            self.generate()
        self.assertIn('sub-record', str(caught.exception))

    def test_the_wheels_row_stays_state_and_the_body_holds_the_wheels_constants_beside_it(self):
        # the car keeps its Wheels row (the wheel's state); the body gets `wheels` (four WheelBodies) at the same offset, with the wheel body's map repeated over it
        self.put('car-fields.tsv', self.real)
        record, car_map, body_record, body_map = self.generate()
        self.assertIn('sim::Wheels wheels;', record)
        self.assertIn('repeatMap<4>(kWheelMap, 0x4C0, 0x1E0, offsetof(sim::Car, wheels)', car_map)
        self.assertIn('sim::WheelBodies wheels;', body_record)
        self.assertIn('sizeof(sim::WheelBodies) == 160', body_record)
        self.assertIn('repeatMap<4>(kWheelBodyMap, 0x4C0, 0x1E0, offsetof(sim::CarBody, wheels), sizeof(sim::WheelBodies) / 4, "wheels")', body_map)
        self.assertIn('#include "wheel_body_map.h"', body_map)

    def test_main_folds_and_refuses_fold_with_check(self):
        self.split('a.tsv')
        self.assertEqual(gen.main(['', self.root, 'car', '--fold', '--check']), 1)
        self.assertTrue(os.listdir(os.path.join(self.behaviour(), 'car-fields.d')))  # nothing was done
        self.assertEqual(gen.main(['', self.root, 'car', '--fold']), 0)
        self.assertFalse(os.listdir(os.path.join(self.behaviour(), 'car-fields.d')))

    def test_the_work_class_is_gone(self):
        real = lines_of(os.path.join(ROOT, 'docs/behaviour/race-fields.tsv'))
        cells = real[1].split('\t')
        cells[3] = 'Work'
        self.put('race-fields.tsv', [real[0], '\t'.join(cells)] + real[2:])
        with self.assertRaises(gen.TableError) as caught:
            gen.generate(self.root, 'race')
        self.assertIn("unknown class", str(caught.exception))


if __name__ == '__main__':
    sys.exit(0 if unittest.main(exit=False, verbosity=1).result.wasSuccessful() else 1)
