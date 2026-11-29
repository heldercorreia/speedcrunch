# -*- coding: utf-8 -*-

"""
HTML changes for the manual that is bundled with SpeedCrunch.

QTextBrowser only gives padding, backgrounds and borders to table cells. This
extension puts examples, notes and function signatures in one-cell tables, so
the stylesheet can draw them as boxes.
"""

from docutils import nodes
from sphinx import addnodes
from sphinx.builders.html import StandaloneHTMLBuilder

from sc_manual_indexes import write_indexes


class BundledManualBuilder(StandaloneHTMLBuilder):
    name = 'scmanual'
    embedded = True
    search = False
    copysource = False
    add_permalinks = False
    supported_image_types = ['image/svg+xml', 'image/png', 'image/gif', 'image/jpeg']


def _open_box(self, kind, extra=''):
    self.body.append('<table class="sc-box sc-%s %s" width="100%%" '
                     'cellspacing="0"><tbody><tr>'
                     '<td class="sc-box-td sc-%s-td">' % (kind, extra, kind))


def _close_box(self):
    self.body.append('</td></tr></tbody></table>')


def _drop_last_newline(self):
    # QTextBrowser shows the newline before </pre> as an empty line.
    for i in range(len(self.body) - 1, -1, -1):
        if '\n</pre>' in self.body[i]:
            self.body[i] = self.body[i].replace('\n</pre>', '</pre>')
            return


def visit_literal_block(self, node):
    _open_box(self, 'example')
    try:
        type(self).visit_literal_block(self, node)
    except nodes.SkipNode:
        _drop_last_newline(self)
        _close_box(self)
        raise


def depart_literal_block(self, node):
    type(self).depart_literal_block(self, node)
    _drop_last_newline(self)
    _close_box(self)


def visit_admonition(self, node, name=''):
    _open_box(self, 'note', 'sc-note-%s' % (name or 'generic'))
    type(self).visit_admonition(self, node, name)


def depart_admonition(self, node=None):
    type(self).depart_admonition(self, node)
    _close_box(self)


def visit_topic(self, node):
    _open_box(self, 'note', 'sc-note-topic')
    type(self).visit_topic(self, node)


def depart_topic(self, node):
    type(self).depart_topic(self, node)
    _close_box(self)


def visit_desc_signature(self, node):
    # QTextBrowser moves a <dt> out of a table, so the box goes inside it.
    type(self).visit_desc_signature(self, node)
    _open_box(self, 'signature')


def depart_desc_signature(self, node):
    _close_box(self)
    type(self).depart_desc_signature(self, node)


OVERRIDES = [
    (nodes.literal_block, (visit_literal_block, depart_literal_block)),
    (nodes.admonition, (visit_admonition, depart_admonition)),
    (nodes.topic, (visit_topic, depart_topic)),
    (addnodes.desc_signature, (visit_desc_signature, depart_desc_signature)),
]


def setup_html_visitors(app):
    for node_class, visitors in OVERRIDES:
        app.add_node(node_class, override=True, **{app.builder.name: visitors})


def setup(app):
    app.add_builder(BundledManualBuilder)
    app.connect('builder-inited', setup_html_visitors)
    app.connect('build-finished', write_indexes)
    return {
        'version': '0.1',
        'parallel_read_safe': True,
    }
