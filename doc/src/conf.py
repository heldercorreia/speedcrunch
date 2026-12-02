"""Sphinx configuration for the manual bundled with SpeedCrunch."""

import sys
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parent))
from manual_config import manual_settings

globals().update(manual_settings())

if tags.has('sc_bundled_docs'):
    extensions.append('sc_manual_html')

html_theme_path = ['themes']
html_theme = 'speedcrunch'
html_short_title = 'SpeedCrunch Manual'
html_permalinks = False
htmlhelp_basename = 'SpeedCrunchdoc'

latex_elements = {}
latex_documents = [
    (master_doc, 'SpeedCrunch.tex', 'SpeedCrunch Manual', author, 'manual', True),
]
man_pages = [
    (master_doc, 'speedcrunch', 'SpeedCrunch Documentation', [author], 1),
]
texinfo_documents = [
    (master_doc, 'SpeedCrunch', 'SpeedCrunch Documentation', author, 'SpeedCrunch',
     'One line description of project.', 'Miscellaneous'),
]
