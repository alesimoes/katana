import os, sys, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from level import LevelError, parse


class T(unittest.TestCase):
    def test_files(self):
        with open(os.path.join(HERE, "levels", "cellar.txt")) as f:
            a = parse(f.read())
        self.assertEqual((a["title"], a["light"], a["width"], a["height"]), ("The cellar", 0.5, 7, 4))
        self.assertEqual(a["rows"], ["#######", "#....D#", "#.....E", "#######"])
        self.assertEqual((tuple(a["player"]), tuple(a["exit"])), ((1, 1), (6, 2)))
        self.assertEqual(([tuple(k) for k in a["keys"]], [tuple(k) for k in a["sparks"]]), ([(3, 1)], [(3, 2)]))
        with open(os.path.join(HERE, "levels", "attic.txt")) as f:
            b = parse(f.read())
        self.assertEqual((b["light"], b["rows"]), (1.0, ["#####", "#..##", "#..E#", "#####"]))

    def fails(self, text, start):
        with self.assertRaises(LevelError) as c:
            parse(text)
        self.assertTrue(str(c.exception).startswith(start), (text, str(c.exception)))
        self.assertIsInstance(c.exception, ValueError)

    def test_errors(self):
        t = "title: a\n"
        self.fails(t + "speed: 3\n@E\n", "line 2:")
        self.fails(t + "title: b\n@E\n", "line 2:")
        self.fails(t + "light: 1.5\n@E\n", "line 2:")
        self.fails(t + "light: bright\n@E\n", "line 2:")
        self.fails(t + "light: nan\n@E\n", "line 2:")
        self.fails(t + "hello\n@E\n", "line 2:")
        self.fails(t + "\n@.E\n.x.\n", "line 4:")
        self.fails(t + "@.E\n\n...\n", "line 3:")
        self.fails(t + "@.E\n.@.\n", "line 3:")
        self.fails(t + "@.E\n..E\n", "line 3:")
        self.fails("@.E\n", "level:")
        self.fails(t, "level:")
        self.fails("", "level:")
        self.fails(t + "..E\n", "level:")
        self.fails(t + "@..\n", "level:")
        self.fails(t + "@DE\n", "level:")
        self.fails(t + "@#E\n", "level:")
        self.fails(t + "@#\n#E\n", "level:")

    def test_fine_points(self):
        a = parse("# note\n\ntitle:  Two: words  \n#\n@\nE\n\n\n")
        self.assertEqual((a["title"], a["rows"], tuple(a["exit"])), ("Two: words", ["#", ".", "E"], (0, 2)))
        self.assertEqual(parse("title: a\r\n@kDE\r\n")["rows"], ["..DE"])


if __name__ == "__main__":
    unittest.main()
