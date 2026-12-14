import pathlib, re, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
class SourceTests(unittest.TestCase):
    def test_commands(self):
        source = (ROOT / 'moremem.c').read_text()
        self.assertEqual(set(re.findall(r'grub_register_command\s*\("([^\"]+)"', source)), {'avail','allocavail','lspockets','pockets','allocpocket'})
    def test_target(self):
        self.assertIn('enable = x86_64_efi;', (ROOT / 'Makefile.core.def.fragment').read_text())
    def test_version(self):
        self.assertRegex((ROOT / 'VERSION').read_text().strip(), r'^\d+\.\d+\.\d+$')
