"""ROM-free synthetic tests for the typed special-move exporter."""
from pathlib import Path
import sys
import unittest
repo=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(repo/'tools'))
from export_shot_content import read_special_move_content
import export_shot_content as exporter

class SpecialMoveExportTests(unittest.TestCase):
    def fixture(self):
        s=bytearray(65536);m=bytearray(65536)
        def word(a,v):s[a:a+2]=v.to_bytes(2,'little')
        for t in range(118):word(0x8e1b+2*t,0x9000)
        for a,op,v in ((0x8ccf,0xc9,9),(0x8d10,0xc9,71),(0x8d2d,0xc9,6),(0x8d34,0xc9,23),
                       (0x8cd9,0xc9,255),(0x8cff,0xc9,255),(0x8c06,0xe0,4),(0x8c0f,0xe0,2),
                       (0x8d65,0xe0,3),(0x8d6e,0xe0,2),(0x8d79,0x69,4),(0x8da6,0xe0,0)):
            s[a:a+2]=bytes((op,v))
        for a,b in ((0x8d21,bytes((0x2c,0x49,4,0x10))),
                    (0x8d38,bytes((0xad,0x48,4,0xd0))),
                    (0x8d41,bytes((0xad,0x4e,4,0xd0)))):s[a:a+len(b)]=b
        for a,op,v in ((0xd2dc,0xc9,3),(0xd2e7,0xc9,17),(0xd2eb,0xa9,3),(0xd2ac,0xa9,0)):
            m[a:a+2]=bytes((op,v))
        word(0x8e1b+2,0x9020);word(0x9020,0x9400)
        handlers=(0x8cc7,0x8ccc,0x8cd4,0x8cfa,0x8d21,0x8d2a)
        for i,h in enumerate(handlers):word(0x8c87+2*i,h)
        s[0x9400:0x940a]=bytes((12,16,20,201,24,255,28,201,32,3))
        word(0x8e1b+4,0x9040);word(0x9040,7)
        return s,m
    def test_typed_ordered_export(self):
        s,m=self.fixture();data=read_special_move_content(s,m)
        self.assertEqual(data[:6],bytes((9,71,128,6,23,255)))
        self.assertEqual(data[6:15],bytes((0,1,2,3,4,5,6,65,0)))
        self.assertEqual(data[15:17],bytes((3,0)))
        self.assertEqual(data[17+17],1)
        pos=135
        self.assertEqual(data[pos:pos+9],bytes(9));pos+=9
        self.assertEqual(data[pos:pos+3],bytes((1,0,6)));pos+=3
        self.assertEqual(data[pos:pos+24],bytes((3,0,0,255,4,0,1,255,5,0,2,201,6,0,3,255,7,0,4,201,8,0,5,255)))
        pos+=24+6
        self.assertEqual(data[pos:pos+9],bytes((2,7,0,0,0,0,0,0,0)))
    def home_profiles(self, rows=17):
        stats=bytearray(65536)
        expected=bytes((kind*7+3)%rows for kind in range(1,121))
        for kind,value in enumerate(expected,1):
            profile=0x9662+12*((kind-35)&255)
            stats[profile+7]=(value+1)%rows
            stats[profile+9]=value
        return stats,expected
    def test_home_area_context2_uses_distinct_profile9_all120(self):
        stats,expected=self.home_profiles()
        before=bytes(stats)
        actual=exporter.read_home_area_defense_profile_rows(stats,17)
        self.assertEqual(actual,expected)
        self.assertEqual(len(actual),120)
        self.assertEqual(bytes(stats),before)
        self.assertNotEqual(actual[0],stats[0x9662+12*((1-35)&255)+7])
    def test_home_area_context2_checks_shared_row_bounds(self):
        for kind in (1,34,35,118,120):
            stats,_=self.home_profiles()
            stats[0x9662+12*((kind-35)&255)+9]=17
            with self.assertRaises(ValueError):
                exporter.read_home_area_defense_profile_rows(stats,17)
    def test_home_area_context2_rejects_invalid_row_table(self):
        stats,_=self.home_profiles()
        for rows in (0,40,65):
            with self.assertRaises(ValueError):
                exporter.read_home_area_defense_profile_rows(stats,rows)
    def clearance(self):
        fixed=bytearray(65536)
        pairs=bytes(value for i in range(8) for value in (48+19*i,80+11*i))
        fixed[0xe6cf:0xe6df]=pairs;fixed[0xe6c8]=213
        return fixed,pairs+bytes((213,))
    def test_capture_clearance_owning_pairs_then_distance(self):
        fixed,expected=self.clearance();before=bytes(fixed)
        self.assertEqual(exporter.read_capture_clearance_content(fixed),expected)
        self.assertEqual(bytes(fixed),before)
    def test_capture_clearance_rejects_outside_field_pairs(self):
        for pair in (0,7):
            for axis,value in ((0,47),(0,208),(1,79),(1,176)):
                fixed,_=self.clearance();fixed[0xe6cf+2*pair+axis]=value
                with self.assertRaises(ValueError):exporter.read_capture_clearance_content(fixed)
    def test_capture_clearance_truncated_and_boundary_data(self):
        fixed,_=self.clearance()
        with self.assertRaises(ValueError):exporter.read_capture_clearance_content(fixed[:0xe6de])
        fixed[0xe6cf:0xe6d3]=bytes((48,80,207,175));fixed[0xe6c8]=0
        result=exporter.read_capture_clearance_content(fixed)
        self.assertEqual(result[:4],bytes((48,80,207,175)))
        self.assertEqual(len(result),17);self.assertEqual(result[-1],0)
    def test_rejects_unknown_handler(self):
        s,m=self.fixture();s[0x8c87:0x8c89]=bytes(2)
        with self.assertRaises(ValueError):read_special_move_content(s,m)
    def stunned(self):
        gameplay=bytearray(65536)
        gameplay[0x8905:0x8908]=bytes((0xd9,0x28,0x89))
        gameplay[0x8928:0x892a]=bytes((91,0))
        return gameplay
    def test_stunned_keeper_reads_owning_thresholds_without_fixed_first_value(self):
        self.assertTrue(hasattr(exporter,'read_stunned_keeper_thresholds'),'Missing owning stunned threshold exporter')
        for first in range(256):
            gameplay=self.stunned();gameplay[0x8928]=first;before=bytes(gameplay)
            self.assertEqual(exporter.read_stunned_keeper_thresholds(gameplay),bytes((first,0)))
            self.assertEqual(bytes(gameplay),before)
    def test_stunned_keeper_rejects_nonterminating_or_changed_owning_table(self):
        self.assertTrue(hasattr(exporter,'read_stunned_keeper_thresholds'),'Missing owning stunned threshold exporter')
        for last in range(1,256):
            gameplay=self.stunned();gameplay[0x8929]=last
            with self.assertRaises(ValueError):exporter.read_stunned_keeper_thresholds(gameplay)
        for address in range(0x8905,0x8908):
            gameplay=self.stunned();gameplay[address]^=1
            with self.assertRaises(ValueError):exporter.read_stunned_keeper_thresholds(gameplay)
    def test_stunned_keeper_rejects_truncated_source(self):
        self.assertTrue(hasattr(exporter,'read_stunned_keeper_thresholds'),'Missing owning stunned threshold exporter')
        for length in (0,0x8907,0x8928,0x8929):
            with self.assertRaises(ValueError):exporter.read_stunned_keeper_thresholds(self.stunned()[:length])
    def test_rejects_ambiguous_scalar_and_bad_pointers(self):
        for value in (64,0x7fff,0xffff):
            s,m=self.fixture();s[0x9040:0x9042]=value.to_bytes(2,'little')
            with self.assertRaises(ValueError):read_special_move_content(s,m)
    def test_rejects_changed_owning_semantics(self):
        for address in (0x8ccf,0x8d21,0x8d38,0x8d41):
            s,m=self.fixture();s[address]=0
            with self.assertRaises(ValueError):read_special_move_content(s,m)

if __name__=='__main__':unittest.main()
