// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PDFSESSIONEXPORT_H
#define GUI_PDFSESSIONEXPORT_H

#include <QList>
#include <QPageSize>
#include <QString>

// The paper sizes and resolutions of PDF exports, as the settings store them.
namespace PdfExport {

// The paper sizes that the settings offer.
QList<QPageSize::PageSizeId> paperSizes();
// The name of a paper size with its width and height, as in "A4 (210 × 297 mm)".
QString paperSizeName(QPageSize::PageSizeId);
// The paper size that a setting names. An empty or unknown setting gives the
// usual paper size of the system locale: Letter where the locale uses US
// units, and A4 elsewhere.
QPageSize::PageSizeId paperSize(const QString& setting);
// The setting that names a paper size.
QString paperSizeSetting(QPageSize::PageSizeId);

// The resolutions that the settings offer, in dots per inch.
QList<int> resolutions();
// The resolution of a setting, or the default when the settings do not offer it.
int resolution(int setting);

} // namespace PdfExport

#endif
