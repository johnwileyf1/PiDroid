import subprocess, sys
from docx import Document
from docx.shared import Pt, RGBColor, Inches
from docx.oxml.ns import qn
from docx.oxml import OxmlElement

# 1. reference doc with styling
subprocess.run("pandoc -o ref_raw.docx --print-default-data-file reference.docx", shell=True, check=True)
d = Document("ref_raw.docx")
def font(style, name="Arial", size=None, bold=None, color=None):
    m = [x for x in d.styles if x.name.lower() == style.lower()]
    if not m: raise KeyError(style)
    s = m[0]; s.font.name = name
    s.element.get_or_add_rPr().get_or_add_rFonts().set(qn("w:eastAsia"), name)
    if size: s.font.size = Pt(size)
    if bold is not None: s.font.bold = bold
    if color: s.font.color.rgb = RGBColor(*color)
for st, sz, col in [("Title",26,(0x0B,0x3C,0x49)),("Subtitle",13,(0x55,0x55,0x55)),("Heading 1",18,(0x0B,0x3C,0x49)),
                    ("Heading 2",14,(0x0F,0x76,0x6E)),("Heading 3",12,(0x0F,0x76,0x6E))]:
    font(st, size=sz, bold=True if "Head" in st or st=="Title" else False, color=col)
for st in ["Normal","Body Text","First Paragraph","Compact","Block Text","Table"]:
    try: font(st, size=11)
    except KeyError: pass
try: font("Source Code", "Courier New", 10)
except KeyError: pass
for sec in d.sections:
    sec.page_width, sec.page_height = Inches(8.5), Inches(11)
    for a in ("left_margin","right_margin","top_margin","bottom_margin"): setattr(sec, a, Inches(1))
d.save("reference.docx")

def build(md, out, title):
    subprocess.run(["pandoc", md, "-o", out, "--reference-doc=reference.docx", "--resource-path=.",
                    "-f", "markdown+pipe_tables"] if "Users" in md
                   else ["pandoc", md, "-o", out, "--reference-doc=reference.docx", "--resource-path=.", "-f", "markdown+pipe_tables"], check=True)
    doc = Document(out)
    sec = doc.sections[0]
    sec.page_width, sec.page_height = Inches(8.5), Inches(11)
    # header / footer
    hp = sec.header.paragraphs[0]; hp.text = title; hp.runs[0].font.size = Pt(9); hp.runs[0].font.color.rgb = RGBColor(0x66,0x66,0x66)
    fp = sec.footer.paragraphs[0]; fp.alignment = 1
    r = fp.add_run("Page "); r.font.size = Pt(9)
    run = fp.add_run(); run.font.size = Pt(9)
    for t, txt in (("begin",None),(None,"PAGE"),("end",None)):
        if t:
            e = OxmlElement("w:fldChar"); e.set(qn("w:fldCharType"), t)
        else:
            e = OxmlElement("w:instrText"); e.set(qn("xml:space"),"preserve"); e.text = txt
        run._r.append(e)
    # tables: borders, header shading, widths, no row splitting
    for tbl in doc.tables:
        tblPr = tbl._tbl.tblPr
        b = OxmlElement("w:tblBorders")
        for edge in ("top","left","bottom","right","insideH","insideV"):
            e = OxmlElement(f"w:{edge}"); e.set(qn("w:val"),"single"); e.set(qn("w:sz"),"4"); e.set(qn("w:color"),"999999"); b.append(e)
        tblPr.append(b)
        tbl.autofit = False
        hdr0 = tbl.rows[0].cells[0].text.strip()
        total = 6.5; ncol = len(tbl.columns)
        if hdr0 in ("#", "Chapter"): ws = [0.55] + [(total-0.55)/(ncol-1)]*(ncol-1)
        elif ncol == 3: ws = [1.3, 1.0, total-2.3]
        else: ws = [2.0, total-2.0]
        if hdr0 in ("#",) and ncol == 3: ws = [0.45, 1.6, total-2.05]
        for row in tbl.rows:
            for c, w in zip(row.cells, ws): c.width = Inches(w)
        grid = tbl._tbl.tblGrid
        for gc, w in zip(grid.findall(qn("w:gridCol")), ws): gc.set(qn("w:w"), str(int(w*1440)))
        for i, row in enumerate(tbl.rows):
            trPr = row._tr.get_or_add_trPr(); cs = OxmlElement("w:cantSplit"); trPr.append(cs)
            for c in row.cells:
                for p in c.paragraphs:
                    p.paragraph_format.space_after = Pt(2); p.paragraph_format.space_before = Pt(2)
                    for rr in p.runs: rr.font.size = Pt(10)
                if i == 0:
                    tcPr = c._tc.get_or_add_tcPr(); sh = OxmlElement("w:shd")
                    sh.set(qn("w:val"),"clear"); sh.set(qn("w:fill"),"D9EEF0"); tcPr.append(sh)
                    for p in c.paragraphs:
                        for rr in p.runs: rr.font.bold = True
        if i == 0 or True:
            hdr = tbl.rows[0]._tr.get_or_add_trPr(); th = OxmlElement("w:tblHeader"); hdr.append(th)
    # headings stay with the text that follows them
    for p in doc.paragraphs:
        if p.style.name.startswith("Heading"):
            p.paragraph_format.keep_with_next = True
    # keep images with captions; center images
    for p in doc.paragraphs:
        if p._p.xpath(".//w:drawing"):
            p.alignment = 1; p.paragraph_format.keep_with_next = True
    # block quotes: shaded notice
    for p in doc.paragraphs:
        if p.style.name == "Block Text":
            pPr = p._p.get_or_add_pPr(); sh = OxmlElement("w:shd"); sh.set(qn("w:val"),"clear"); sh.set(qn("w:fill"),"FFF4D6"); pPr.append(sh)
    doc.save(out)
    print("built", out)

build("QuickStart.md", "PiDroid_Quick_Start_Guide_v3.0.2.docx", "PiDroid v3.0.2 — Quick Start Guide")
build("UsersManual.md", "PiDroid_Users_Manual_v3.0.2.docx", "PiDroid v3.0.2 — Users Manual")
