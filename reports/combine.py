"""
combine.py - merge loop_order.pdf and tiling.pdf into combined.pdf (for the 554 submission),
keeping the clickable citations working.

Run from the reports folder, after building both reports:
    ../.venv/bin/python combine.py
"""
import pymupdf

out = pymupdf.open()
for name in ["loop_order.pdf", "tiling.pdf"]:
    doc = pymupdf.open(name)
    offset = len(out)
    targets = doc.resolve_names()  # LaTeX links point to named targets, e.g. "cite.b1"
    out.insert_pdf(doc, links=False)
    for i, page in enumerate(doc):
        new_page = out[offset + i]
        for link in page.get_links():
            if link["kind"] == pymupdf.LINK_URI:  # web links (GitHub)
                new_page.insert_link({"kind": pymupdf.LINK_URI, "from": link["from"], "uri": link["uri"]})
            elif link.get("nameddest") in targets:  # citations, figures, tables, sections
                t = targets[link["nameddest"]]
                x, y = t["to"]  # PDF coordinates (from the bottom); insert_link wants them from the top
                height = doc[t["page"]].rect.height
                new_page.insert_link({"kind": pymupdf.LINK_GOTO, "from": link["from"],
                                      "page": offset + t["page"], "to": pymupdf.Point(x, height - y), "zoom": 0})
out.save("combined.pdf")
print("combined.pdf:", len(out), "pages")
