# SPDX-FileCopyrightText: 2026 SpeedCrunch developers
# SPDX-License-Identifier: GPL-2.0-or-later

import json
import sys
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import quote


class PageAnchors(HTMLParser):
    def __init__(self):
        super().__init__()
        self.anchors = set()

    def handle_starttag(self, tag, attrs):
        self.anchors.update(value for name, value in attrs if value and
                            (name == 'id' or (tag == 'a' and name == 'name')))


class ManualTargets:
    def __init__(self, output):
        self.output = output
        self.pages = {}

    def require(self, page, anchor=''):
        from sphinx.errors import SphinxError

        target = page + ('#' + quote(anchor) if anchor else '')
        if page not in self.pages:
            try:
                html = (self.output / page).read_text(encoding='utf-8')
            except FileNotFoundError:
                raise SphinxError(f'Manual target {target}: missing page {page}') from None
            parser = PageAnchors()
            parser.feed(html)
            parser.close()
            self.pages[page] = parser.anchors
        if anchor and anchor not in self.pages[page]:
            raise SphinxError(f'Manual target {target}: missing anchor {anchor}')
        return target


def index_sections(node, page, page_title, targets, entries, title='', anchor=''):
    from docutils import nodes
    from sphinx import addnodes

    subsections = []
    paragraphs = []
    for child in node.children:
        if isinstance(child, nodes.section):
            subsections.append(child)
        elif isinstance(child, addnodes.desc) and child['domain'] == 'sc':
            description = child[-1].astext()
            for signature in child.children[:-1]:
                if signature['ids']:
                    entries.append({
                        'target': targets.require(page, signature['ids'][0]),
                        'title': signature.astext(),
                        'page': page_title,
                        'text': ' '.join(description.split()),
                    })
        elif not isinstance(child, (nodes.title, nodes.Invisible, addnodes.index)):
            paragraphs.append(child.astext())

    text = ' '.join(' '.join(paragraphs).split())
    if title or text:
        entries.append({
            'target': targets.require(page, anchor),
            'title': title or page_title,
            'page': page_title,
            'text': text,
        })
    for section in subsections:
        index_sections(section, page, page_title, targets, entries,
                       section[0].astext(), section['ids'][0])


def write_indexes(app, exception):
    if exception or app.builder.name != 'scmanual':
        return

    from sphinx.locale import _

    output = Path(app.outdir)
    targets = ManualTargets(output)
    targets.require('introduction.html', 'index-0')
    targets.require('faq.html')
    targets.require('userguide/interface.html', 'settings')

    identifiers = {
        f'{kind}.{name}': targets.require(app.builder.get_target_uri(docname), anchor)
        for name, _, kind, docname, anchor, _ in app.env.get_domain('sc').get_objects()
    }
    entries = []
    for docname in sorted(app.env.found_docs):
        if docname not in app.env.titles:
            continue
        page = app.builder.get_target_uri(docname)
        page_title = app.env.titles[docname].astext()
        tree = app.env.get_and_resolve_doctree(docname, app.builder)
        index_sections(tree, page, page_title, targets, entries)
    indexes = [('genindex', _('Index'))]
    indexes += [(name, index.localname) for name, index, _, _ in app.builder.domain_indices]
    for name, title in indexes:
        page = app.builder.get_target_uri(name)
        entries.append({'target': targets.require(page), 'title': str(title),
                        'page': str(title), 'text': ''})

    with (output / 'identifiers.json').open('w', encoding='utf-8', newline='\n') as index:
        json.dump(identifiers, index, ensure_ascii=False, indent=2, sort_keys=True)
        index.write('\n')
    with (output / 'search.json').open('w', encoding='utf-8', newline='\n') as index:
        index.write('[\n')
        index.write(',\n'.join(json.dumps(entry, ensure_ascii=False) for entry in entries))
        index.write('\n]\n')


def write_resource_list(output, languages):
    rcc = ET.Element('RCC')
    resources = ET.SubElement(rcc, 'qresource', prefix='/manual')
    for language in sorted(languages):
        directory = output / language
        # Sphinx writes these files for browser features the manual does not use.
        for path in [directory / '.buildinfo', directory / 'objects.inv',
                     *directory.glob('_static/*.js')]:
            if path.exists():
                path.unlink()
        for path in sorted(directory.rglob('*')):
            if path.is_file():
                ET.SubElement(resources, 'file').text = path.relative_to(output).as_posix()
    ET.indent(rcc, space='  ')
    (output / 'manual.qrc').write_text(ET.tostring(rcc, encoding='unicode') + '\n',
                                      encoding='utf-8')


if __name__ == '__main__':
    write_resource_list(Path(sys.argv[1]), sys.argv[2:])
