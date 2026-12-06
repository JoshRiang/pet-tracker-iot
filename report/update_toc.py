#!/usr/bin/env python3
"""Refresh the cached page numbers inside the template's TOC field."""

from pathlib import Path

from docx import Document
from docx.oxml.ns import qn

DOCX = Path(__file__).resolve().parent / "WhereIsMyDoggie_Report.docx"

PAGES = {
    "CHAPTER 1": "4",
    "INTRODUCTION": "4",
    "1.1": "4",
    "1.3": "5",
    "1.4": "5",
    "1.5": "5",
    "CHAPTER 2": "7",
    "IMPLEMENTATION": "7",
    "2.1": "7",
    "2.2": "8",
    "2.3": "9",
    "CHAPTER 3": "10",
    "TESTING AND EVALUATION": "10",
    "3.1": "10",
    "3.2": "11",
    "3.3": "11",
    "CHAPTER 4": "12",
    "CONCLUSION": "12",
}

doc = Document(DOCX)
updated = 0

for sdt in doc.element.body.iter(qn("w:sdt")):
    gallery = sdt.find(".//" + qn("w:docPartGallery"))
    if gallery is None or "Table of Contents" not in (gallery.get(qn("w:val")) or ""):
        continue

    for paragraph in sdt.iter(qn("w:p")):
        texts = [t for t in paragraph.iter(qn("w:t"))]
        if len(texts) < 2:
            continue
        label = (texts[0].text or "").strip()
        page = PAGES.get(label)
        if page:
            texts[-1].text = page
            updated += 1

doc.save(DOCX)
print(f"updated {updated} TOC entries")
