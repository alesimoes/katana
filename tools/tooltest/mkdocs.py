#!/usr/bin/env python3
# Gera, so com a biblioteca padrao, um documento de cada formato binario que a busca le (tools/tooltest/docs.sh).
import sys, zipfile, zlib

def zipped(path, files):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, body in files.items():
            z.writestr(name, '<?xml version="1.0" encoding="UTF-8"?>' + body)

def docx(path):
    p = lambda t, s=None: "<w:p>%s<w:r><w:t>%s</w:t></w:r></w:p>" % ('<w:pPr><w:pStyle w:val="%s"/></w:pPr>' % s if s else "", t)
    cell = lambda t: "<w:tc>%s</w:tc>" % p(t)
    body = (p("Parking policy", "Heading1") + p("Visitors may park in the north garage for at most three hours &amp; must register the license plate at reception.")
            + "<w:tbl><w:tr>" + cell("Spot") + cell("Owner") + "</w:tr><w:tr>" + cell("B12") + cell("Finance team") + "</w:tr></w:tbl>")
    zipped(path, {"word/document.xml": '<w:document xmlns:w="w"><w:body>%s</w:body></w:document>' % body})

def xlsx(path):
    strings = ["Item", "Monthly price", "Parking badge", "Cafeteria voucher"]
    s = lambda ref, i: '<c r="%s" t="s"><v>%d</v></c>' % (ref, i)
    rows = ('<row r="1">' + s("A1", 0) + s("B1", 1) + "</row>"
            '<row r="2">' + s("A2", 2) + '<c r="B2"><v>45</v></c></row>'
            '<row r="3">' + s("A3", 3) + '<c r="B3"><v>120</v></c></row>')
    zipped(path, {
        "xl/workbook.xml": '<workbook xmlns:r="r"><sheets><sheet name="Fees" sheetId="1" r:id="rId1"/></sheets></workbook>',
        "xl/_rels/workbook.xml.rels": '<Relationships><Relationship Id="rId1" Type="worksheet" Target="worksheets/sheet1.xml"/></Relationships>',
        "xl/sharedStrings.xml": "<sst>%s</sst>" % "".join("<si><t>%s</t></si>" % t for t in strings),
        "xl/worksheets/sheet1.xml": "<worksheet><sheetData>%s</sheetData></worksheet>" % rows})

def pptx(path):
    slide = lambda *t: '<p:sld xmlns:a="a" xmlns:p="p">%s</p:sld>' % "".join("<a:p><a:r><a:t>%s</a:t></a:r></a:p>" % x for x in t)
    rel = '<Relationships><Relationship Id="rId%d" Type="slide" Target="slides/slide%d.xml"/></Relationships>'
    zipped(path, {
        "ppt/presentation.xml": '<p:presentation xmlns:p="p" xmlns:r="r"><p:sldIdLst><p:sldId id="256" r:id="rId1"/><p:sldId id="257" r:id="rId2"/></p:sldIdLst></p:presentation>',
        "ppt/_rels/presentation.xml.rels": "<Relationships>%s</Relationships>" % "".join((rel % (i, i))[15:-16] for i in (1, 2)),
        "ppt/slides/slide1.xml": slide("Roadmap", "The warehouse moves to Recife in March."),
        "ppt/slides/slide2.xml": slide("Budget", "The forklift purchase was approved by the board.")})

def odt(path):
    body = ('<text:h text:outline-level="1">Visitor rules</text:h>'
            '<text:p>Photography is <text:span>forbidden</text:span> inside the laboratory without written consent.</text:p>')
    zipped(path, {"content.xml": '<office:document-content xmlns:office="o" xmlns:text="t"><office:body><office:text>%s</office:text></office:body></office:document-content>' % body})

def pdf(path):
    def stream(data):
        z = zlib.compress(data)
        return b"<</Length %d/Filter/FlateDecode>>\nstream\n" % len(z) + z + b"\nendstream"
    page = lambda c: b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents %d 0 R/Resources<</Font<</F1 7 0 R>>>>>>" % c
    objs = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Kids[3 0 R 4 0 R]/Count 2>>", page(5), page(6),
            stream(b"BT /F1 12 Tf 72 700 Td (Fire safety manual) Tj 0 -40 Td [(The assembly point is the)-300(fountain in front of building C.)] TJ ET"),
            stream(b"BT /F1 12 Tf 72 700 Td (Extinguishers are inspected every six months.) Tj ET"),
            b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>"]
    out, off = b"%PDF-1.5\n", []
    for i, body in enumerate(objs):
        off.append(len(out)); out += b"%d 0 obj\n" % (i + 1) + body + b"\nendobj\n"
    xr = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % o for o in off)
    out += b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xr)
    open(path, "wb").write(out)

d = sys.argv[1]
docx(d + "/parking.docx"); xlsx(d + "/fees.xlsx"); pptx(d + "/plan.pptx"); odt(d + "/visitors.odt"); pdf(d + "/safety.pdf")
