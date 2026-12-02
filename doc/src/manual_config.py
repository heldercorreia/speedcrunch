"""Sphinx settings shared by the bundled manual and the website."""

import re
import sys
from pathlib import Path


DOC_ROOT = Path(__file__).resolve().parent
LANGUAGES = {'en_US': 'English'}


def manual_settings():
    cmake_file = DOC_ROOT.parents[1] / 'CMakeLists.txt'
    version_match = re.search(
        r'^set\(SPEEDCRUNCH_VERSION\s+"([0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?)"\s*\)',
        cmake_file.read_text(encoding='utf-8'), re.MULTILINE)
    if version_match is None:
        raise RuntimeError(f'Cannot read the SpeedCrunch version from {cmake_file}')
    release = version_match.group(1)

    sys.path.insert(0, str(DOC_ROOT / 'extensions'))
    return {
        'author': 'The SpeedCrunch Developers',
        'copyright': '2026, The SpeedCrunch Developers',
        # The units reference includes the table.
        'exclude_patterns': ['_build', 'extensions/**', 'reference/units_table.rst'],
        'extensions': ['speedcrunch_domain', 'sc_lexer'],
        'gettext_additional_targets': ['index'],
        'gettext_compact': True,
        'highlight_language': 'speedcrunch',
        'locale_dirs': ['locale'],
        'master_doc': 'contents',
        'needs_sphinx': '7.3',
        'primary_domain': 'sc',
        'project': 'SpeedCrunch',
        'release': release,
        'source_suffix': '.rst',
        'todo_include_todos': True,
        'version': '.'.join(release.split('.')[:2]),
    }
