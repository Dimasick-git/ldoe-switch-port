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

READELF_VERSION_SAMPLE = """\
Version symbols section '.gnu.version' contains 3 entries:
  000:   0 (*local*)       3 (LIBC)          4 (LIBC_N)
Version needs section '.gnu.version_r' contains 1 entry:
 Addr: 0x0000000000000200  Offset: 0x00000200  Link: 4 (.dynstr)
  000000: Version: 1  File: libc.so  Cnt: 2
  0x0030:   Name: LIBC  Flags: none  Version: 3
  0x0040:   Name: LIBC_N  Flags: none  Version: 4
Symbol table '.dynsym' contains 3 entries:
   Num:    Value          Size Type    Bind   Vis      Ndx Name
     1: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND memcpy@LIBC (3)
     2: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND getentropy@LIBC_N (4)
"""


class ReadelfParserTests(unittest.TestCase):
    def test_parses_dependencies_imports_and_relocation_counts(self):
        result = parse_readelf(READELF_SAMPLE)
        self.assertEqual(result["needed_libraries"], ["libc.so", "liblog.so"])
        self.assertEqual(result["undefined_symbols"], ["__android_log_print", "eglChooseConfig"])
        self.assertEqual(result["relocation_sections"], {".rela.dyn": 2, ".rela.plt": 1})

    def test_associates_versioned_imports_with_required_soname(self):
        result = parse_readelf(READELF_VERSION_SAMPLE)
        self.assertEqual(result["version_requirements"], [{
            "library": "libc.so",
            "versions": [
                {"name": "LIBC", "index": 3, "flags": "none"},
                {"name": "LIBC_N", "index": 4, "flags": "none"},
            ],
        }])
        self.assertEqual(result["versioned_undefined_symbols"], [
            {"symbol": "getentropy", "version": "LIBC_N", "version_index": 4,
             "library": "libc.so"},
            {"symbol": "memcpy", "version": "LIBC", "version_index": 3,
             "library": "libc.so"},
        ])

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
            "version_requirements": [],
            "versioned_undefined_symbols": [],
        })


if __name__ == "__main__":
    unittest.main()
