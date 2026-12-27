import unittest

from tools.analyze_native_deps import _symbol_groups, parse_readelf


READELF_SAMPLE = """\
Dynamic section at offset 0x100 contains 2 entries:
  0 (NEEDED) Shared library: [liblog.so]
  1 (NEEDED) Shared library: [libc.so]

Symbol table '.dynsym' contains 3 entries:
   Num:    Value          Size Type    Bind   Vis      Ndx Name
     0: 0000000000000000     0 NOTYPE  LOCAL  DEFAULT  UND
     1: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND __android_log_print
     2: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND eglChooseConfig

Relocation section '.rela.dyn' at offset 0x200 contains 2 entries:
Relocation section '.rela.plt' at offset 0x300 contains 1 entry:
"""


class ReadelfParserTests(unittest.TestCase):
    def test_parses_dependencies_imports_and_relocation_counts(self):
        result = parse_readelf(READELF_SAMPLE)
        self.assertEqual(result["needed_libraries"], ["libc.so", "liblog.so"])
        self.assertEqual(result["undefined_symbols"], ["__android_log_print", "eglChooseConfig"])
        self.assertEqual(result["relocation_sections"], {".rela.dyn": 2, ".rela.plt": 1})

    def test_symbol_groups_include_expected_native_interfaces(self):
        groups = _symbol_groups(["Java_example_Main_init", "ANativeWindow_lock", "eglSwapBuffers"])
        self.assertIn("jni", groups)
        self.assertIn("android_native", groups)
        self.assertIn("graphics", groups)
        self.assertEqual(groups["jni"], ["Java_example_Main_init"])

    def test_firebase_cpp_names_are_not_misclassified_as_platform_apis(self):
        groups = _symbol_groups([
            "_ZN8firebase4auth18GoogleAuthProvider13GetCredentialEPKcS3_",
            "_ZN8firebase8database20DisconnectionHandler11RemoveValueEv",
            "socket@LIBC",
        ])
        self.assertEqual(groups["network"], ["socket@LIBC"])
        self.assertNotIn("graphics", groups)

    def test_empty_readelf_output_is_empty_inventory(self):
        self.assertEqual(parse_readelf(""), {
            "needed_libraries": [],
            "undefined_symbols": [],
            "relocation_sections": {},
        })


if __name__ == "__main__":
    unittest.main()
