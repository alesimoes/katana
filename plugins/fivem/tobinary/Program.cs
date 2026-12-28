// XML do CodeWalker (.yft.xml, .ytd.xml) para o binario do jogo, no Linux ou no Windows, pela biblioteca CodeWalker.Core.
// Ela nao vem com o katana: README.md da pasta de cima. AINDA NAO FOI COMPILADO: falta o SDK do .NET nesta maquina.
using System;
using System.IO;
using System.Xml;
using CodeWalker.GameFiles;

static class Program {
    static int Main(string[] a) {
        if (a.Length < 2) { Console.Error.WriteLine("use: tobinary <out folder> <file.yft.xml | file.ytd.xml>..."); return 2; }
        Directory.CreateDirectory(a[0]);
        int bad = 0;
        for (int i = 1; i < a.Length; i++) {
            string file = Path.GetFileNameWithoutExtension(a[i]), ext = Path.GetExtension(file).ToLowerInvariant();
            string dir = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(a[i])), Path.GetFileNameWithoutExtension(file));      // os .dds ficam na pasta com o nome do arquivo
            try {
                var doc = new XmlDocument();
                doc.Load(a[i]);
                byte[] b = ext == ".yft" ? XmlMeta.GetYftData(doc, dir) : ext == ".ytd" ? XmlMeta.GetYtdData(doc, dir) : null;
                if (b == null || b.Length < 16) throw new Exception("nothing came out (only .yft.xml and .ytd.xml are accepted)");
                File.WriteAllBytes(Path.Combine(a[0], file), b);
                Console.WriteLine(file + ": " + b.Length + " bytes");
            } catch (Exception e) { Console.Error.WriteLine("error: " + a[i] + ": " + e.Message); bad++; }
        }
        return bad == 0 ? 0 : 1;
    }
}
