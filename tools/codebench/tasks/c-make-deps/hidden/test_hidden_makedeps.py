import os, re, subprocess, time, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def sh(*cmd):
    return subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=120)


def path(*p):
    return os.path.join(HERE, *p)


def edit(rel, old, new):
    with open(path(rel)) as f:
        s = f.read()
    assert old in s, (rel, old)
    time.sleep(1.1)                      # mtime com resolucao de segundo em alguns sistemas
    with open(path(rel), "w") as f:
        f.write(s.replace(old, new))


def find_obj(stem):
    for root, _, files in os.walk(HERE):
        for f in files:
            if f == stem + ".o":
                return os.path.join(root, f)
    return None


class T(unittest.TestCase):
    def test_all(self):
        sh("make", "clean")
        p = sh("make")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(sh("./greet").stdout, "hello, world\n" * 2)
        self.assertEqual(sh("make", "test").returncode, 0, "make test should pass on the untouched project")

        main_o = find_obj("main")
        self.assertIsNotNone(main_o)
        t_main = os.path.getmtime(main_o)

        edit("src/config.h", "#define REPEAT 2", "#define REPEAT 3")
        p = sh("make")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(sh("./greet").stdout, "hello, world\n" * 3, "header change did not rebuild")
        self.assertEqual(os.path.getmtime(main_o), t_main, "main.o does not include config.h and should not be rebuilt")

        self.assertNotEqual(sh("make", "test").returncode, 0, "make test must fail when the output differs")
        with open(path("tests/expected.txt"), "w") as f:
            f.write("hello, world\n" * 3)
        self.assertEqual(sh("make", "test").returncode, 0)

        edit("src/config.h", '"hello"', '"oi"')
        self.assertEqual(sh("make").returncode, 0)
        self.assertEqual(sh("./greet", "ana").stdout, "oi, ana\n" * 3)

        # cabecalho novo e depois removido: o build continua funcionando
        with open(path("src/extra.h"), "w") as f:
            f.write("#define EXTRA 1\n")
        edit("src/greet.c", '#include "greet.h"\n', '#include "greet.h"\n#include "extra.h"\n')
        self.assertEqual(sh("make").returncode, 0)
        edit("src/greet.c", '#include "extra.h"\n', "")
        os.remove(path("src/extra.h"))
        p = sh("make")
        self.assertEqual(p.returncode, 0, "removed header broke the build: " + p.stderr)
        self.assertEqual(sh("./greet").stdout, "oi, world\n" * 3)

    def test_no_hand_list(self):
        with open(path("Makefile")) as f:
            mk = f.read()
        self.assertNotRegex(mk, r"config\.h|greet\.h", "header dependencies must be generated, not listed by hand")


if __name__ == "__main__":
    unittest.main()
