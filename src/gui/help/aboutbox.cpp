// SPDX-FileCopyrightText: 2006, 2008-2010, 2013-2019, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/help/aboutbox.h"
#include "buildversion.h"

#include <QBoxLayout>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QSysInfo>
#include <QUrl>

namespace {
constexpr int sectionSpacing = 12;
constexpr int columnSpacing = 24;
constexpr int nameSpacing = 3;

class AboutLabel : public QLabel {
public:
    AboutLabel(const QString& text, QWidget* parent)
        : QLabel(parent)
    {
        setTextFormat(Qt::PlainText);
        setText(text);
        setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        updateAlignment();
    }

    void useSecondaryColor()
    {
        m_secondary = true;
        setForegroundRole(QPalette::Text);
        updateSecondaryColor();
    }

protected:
    void changeEvent(QEvent* event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::LayoutDirectionChange)
            updateAlignment();
        if (m_secondary && event->type() == QEvent::PaletteChange)
            updateSecondaryColor();
    }

private:
    void updateAlignment()
    {
        setAlignment(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeading | Qt::AlignTop));
    }

    void updateSecondaryColor()
    {
        QPalette colors;
        for (const auto group : {QPalette::Active, QPalette::Inactive}) {
            QColor color = palette().color(group, QPalette::WindowText);
            color.setAlphaF(color.alphaF() * 0.8);
            colors.setColor(group, QPalette::Text, color);
        }
        setPalette(colors);
    }

    bool m_secondary = false;
};

void resizeLabelFont(QLabel* label, qreal scale, QFont::Weight weight = QFont::Normal)
{
    QFont font;
    const QFont inherited = label->font();
    if (inherited.pointSizeF() > 0)
        font.setPointSizeF(inherited.pointSizeF() * scale);
    else
        font.setPixelSize(qMax(1, qRound(inherited.pixelSize() * scale)));
    font.setWeight(weight);
    label->setFont(font);
}

class AboutDivider : public QWidget {
public:
    explicit AboutDivider(QWidget* parent)
        : QWidget(parent)
    {
        setFixedHeight(1);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setOpacity(0.35);
        painter.fillRect(rect(), palette().brush(QPalette::WindowText));
    }
};

QLabel* creditHeading(const QString& text, QWidget* parent)
{
    auto* heading = new AboutLabel(text, parent);
    QFont font;
    font.setWeight(QFont::DemiBold);
    heading->setFont(font);
    return heading;
}

struct DatedCredit {
    QString name;
    QString years;
};

void addDatedSection(QGridLayout* grid, const QString& title, const QList<DatedCredit>& credits)
{
    QWidget* parent = grid->parentWidget();
    int row = 0;
    if (grid->count() > 0) {
        row = grid->rowCount();
        grid->setRowMinimumHeight(row++, sectionSpacing);
    }
    grid->addWidget(creditHeading(title, parent), row++, 0, 1, 4, Qt::AlignHCenter);
    if (credits.size() == 1) {
        const auto& credit = credits.first();
        auto* singleCredit = new QHBoxLayout;
        singleCredit->setSpacing(grid->horizontalSpacing());
        singleCredit->addWidget(new AboutLabel(credit.name, parent));
        singleCredit->addWidget(new AboutLabel(credit.years, parent));
        grid->addLayout(singleCredit, row, 0, 1, 4, Qt::AlignHCenter);
        return;
    }
    grid->addWidget(new AboutDivider(parent), row++, 0, 1, 4);
    for (int i = 0; i < credits.size(); ++i) {
        const auto& credit = credits.at(i);
        const int column = (i % 2) * 2;
        grid->addWidget(new AboutLabel(credit.name, parent), row + i / 2, column);
        grid->addWidget(new AboutLabel(credit.years, parent), row + i / 2, column + 1);
    }
}

class ContributorArea : public QScrollArea {
public:
    explicit ContributorArea(QWidget* parent)
        : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        viewport()->setAutoFillBackground(false);
    }

    QSize minimumSizeHint() const override
    {
        QSize size = QScrollArea::minimumSizeHint();
        if (const QWidget* content = widget()) {
            const int width = content->minimumSizeHint().width() + verticalScrollBar()->sizeHint().width();
            size.setWidth(qMax(size.width(), width));
        }
        size.setHeight(qMax(size.height(), 3 * fontMetrics().lineSpacing()));
        return size;
    }

protected:
    bool event(QEvent* event) override
    {
        // The minimum width follows the credits, and a scroll area does not
        // tell the dialog when they change, as when their fonts get polished.
        if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::StyleChange)
            updateGeometry();
        return QScrollArea::event(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Home)
            verticalScrollBar()->triggerAction(QAbstractSlider::SliderToMinimum);
        else if (event->key() == Qt::Key_End)
            verticalScrollBar()->triggerAction(QAbstractSlider::SliderToMaximum);
        else
            QScrollArea::keyPressEvent(event);
    }
};

QPushButton* linkButton(const QString& text, QWidget* parent)
{
    auto* button = new QPushButton(text, parent);
    button->setFlat(true);
    button->setCursor(Qt::PointingHandCursor);
    QFont font;
    font.setUnderline(true);
    button->setFont(font);
    return button;
}

QPushButton* websiteButton(const QString& text, const QString& url, QWidget* parent)
{
    auto* button = linkButton(text, parent);
    QObject::connect(button, &QPushButton::clicked, button, [url] {
        QDesktopServices::openUrl(QUrl(url));
    });
    return button;
}

QDialogButtonBox* closeButtonBox(QDialog* dialog, const QString& text)
{
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    auto* close = buttons->button(QDialogButtonBox::Close);
    close->setText(text);
    close->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}
} // namespace

AboutBox::AboutBox(QWidget* parent, Qt::WindowFlags f)
    : QDialog(parent, f)
{
    setObjectName(QStringLiteral("AboutBox"));
    setWindowTitle(tr("About %1").arg(QStringLiteral("SpeedCrunch")));

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 24, 24, 24);
    mainLayout->setSpacing(sectionSpacing);

    auto* header = new QHBoxLayout;
    header->setSpacing(16);
    auto* logo = new QLabel(this);
    logo->setFixedSize(80, 80);
    logo->setPixmap(QPixmap(QStringLiteral(":/speedcrunch.png")));
    logo->setScaledContents(true);
    header->addWidget(logo, 0, Qt::AlignVCenter);
    auto* buildInfo = new QWidget(this);
    buildInfo->setObjectName(QStringLiteral("AboutBuildInfo"));
    auto* buildInfoLayout = new QVBoxLayout(buildInfo);
    buildInfoLayout->setContentsMargins(0, 0, 0, 0);
    buildInfoLayout->setSpacing(2);
    header->addWidget(buildInfo, 1, Qt::AlignVCenter);

    auto* actions = new QGridLayout;
    actions->setHorizontalSpacing(4);
    actions->setVerticalSpacing(0);
    actions->addWidget(websiteButton(tr("Website"), QStringLiteral("https://www.speedcrunch.org/"), this),
                       0, 0, Qt::AlignTrailing);
    actions->addWidget(websiteButton(tr("Source code"),
                                     QStringLiteral("https://www.speedcrunch.org/source.html"), this),
                       0, 1, Qt::AlignTrailing);
    auto* license = linkButton(tr("License"), this);
    license->setToolTip(QStringLiteral("GPL-2.0-or-later"));
    actions->addWidget(license, 1, 0, Qt::AlignTrailing);
    actions->addWidget(websiteButton(tr("Donate"), QStringLiteral("https://www.speedcrunch.org/donate.html"), this),
                       1, 1, Qt::AlignTrailing);
    header->addLayout(actions);
    header->setAlignment(actions, Qt::AlignTop);
    mainLayout->addLayout(header);
    mainLayout->addWidget(new AboutDivider(this));

    QString version = QStringLiteral("SpeedCrunch " SPEEDCRUNCH_VERSION);
#ifdef SPEEDCRUNCH_PORTABLE
    version += QStringLiteral(" Portable");
#endif
#ifdef SPEEDCRUNCH_MICROSOFT_STORE
    version += QStringLiteral(" (Microsoft Store)");
#endif
    auto* title = new AboutLabel(version, buildInfo);
    resizeLabelFont(title, 1.5, QFont::DemiBold);
    buildInfoLayout->addWidget(title);

    const auto addBuildDetail = [buildInfo, buildInfoLayout](const QString& text) {
        auto* label = new AboutLabel(text, buildInfo);
        resizeLabelFont(label, 0.92);
        label->useSecondaryColor();
        buildInfoLayout->addWidget(label);
    };
    // Source archives built without Git metadata have no commit to show.
    if (QLatin1String(SPEEDCRUNCH_SOURCE_REVISION) != QLatin1String("unknown")) {
        QString revision = QStringLiteral("(" SPEEDCRUNCH_SOURCE_REVISION_SHORT ")");
        if (QLatin1String(SPEEDCRUNCH_SOURCE_STATE) == QLatin1String("dirty"))
            revision += QStringLiteral(" (dirty)");
        addBuildDetail(revision);
    }
    addBuildDetail(QStringLiteral("Qt " QT_VERSION_STR));
    const QString osName = QSysInfo::prettyProductName()
        .remove(QLatin1Char('(')).remove(QLatin1Char(')'));
    addBuildDetail(osName);

    auto* contributors = new ContributorArea(this);
    contributors->setObjectName(QStringLiteral("AboutContributors"));
    contributors->setAccessibleName(tr("Contributors"));
    auto* credits = new QWidget(contributors->viewport());
    auto* creditsLayout = new QVBoxLayout(credits);
    creditsLayout->setContentsMargins(0, 0, 0, 0);
    creditsLayout->setSpacing(sectionSpacing);

    auto* datedCredits = new QGridLayout;
    datedCredits->setHorizontalSpacing(12);
    datedCredits->setVerticalSpacing(nameSpacing);
    for (int column = 0; column < 4; ++column)
        datedCredits->setColumnStretch(column, 1);
    creditsLayout->addLayout(datedCredits);
    addDatedSection(datedCredits, tr("Maintainer and principal contributor"), {
        {QStringLiteral("Helder Correia"), QStringLiteral("2007-2026 (v0.8+)")}
    });
    addDatedSection(datedCredits, tr("Original author and former maintainer"), {
        {QStringLiteral("Ariya Hidayat"), QStringLiteral("2004–2011 (v0.1-0.6)")}
    });
    addDatedSection(datedCredits, tr("Core contributors"), {
        {QStringLiteral("Felix Krull"), QStringLiteral("2014–2023")},
        {QStringLiteral("Hadrien Theveneau"), QStringLiteral("2015–2020")},
        {QStringLiteral("Wolf Lammen"), QStringLiteral("2007–2009")},
        {QStringLiteral("Teyut"), QStringLiteral("2016–2022")},
        {QStringLiteral("Pol Welter"), QStringLiteral("2015–2019")},
        {QStringLiteral("Andreas Scherer"), QStringLiteral("2009–2013")}
    });
    addDatedSection(datedCredits, tr("Contributors"), {
        {QStringLiteral("Alessandro Portale"), QStringLiteral("2008–2014")},
        {QStringLiteral("Jonathan Jesse"), QStringLiteral("2007–2008")},
        {QStringLiteral("Samuel Gaist"), QStringLiteral("2016–2020")},
        {QStringLiteral("Sébastien Szymanski"), QStringLiteral("2014")},
        {QStringLiteral("Mikko Syrjä"), QStringLiteral("2018")},
        {QStringLiteral("Johan Thelin"), QStringLiteral("2006-2007 (v0.7)")}
    });

    const QString friends = QStringLiteral(
        "Alan Birtles\n"
        "Alan Davies\n"
        "Alejandro Villarreal\n"
        "Alexey Gorishny\n"
        "Alexey Kouznetsov\n"
        "Anders Lund\n"
        "Antonio Mannella\n"
        "Artem Golovinsky\n"
        "Aurélien Gâteau\n"
        "Bart Martens\n"
        "Benjamin Robin\n"
        "Bernhard Schiffner\n"
        "Bram Schoenmakers\n"
        "Brian Hale\n"
        "Chris Roberts\n"
        "Christian Ehrlich\n"
        "Christophe Meriaux\n"
        "chuvke\n"
        "Damir Perisa\n"
        "Daniel Demmler\n"
        "Daniel Schäufele\n"
        "@ddidderr\n"
        "Derek O'Connor\n"
        "D.J.L. Sales\n"
        "@drewtato\n"
        "eckorog2005\n"
        "Enrico Ros\n"
        "Eugeniu Plamadeala\n"
        "F Chris Carrera\n"
        "Fabian Schwartau\n"
        "Francesco di Cugno\n"
        "Francis Tseng\n"
        "@FrankMountainFace\n"
        "Gary Cramblitt\n"
        "@glu8716\n"
        "Henrik Nordstrom\n"
        "Henrique Pinto\n"
        "James Yuzwalk\n"
        "@jasttw\n"
        "@jcd-pcre\n"
        "Jean-Michel Frouin\n"
        "Jean-Remy Falleri\n"
        "@jetp250\n"
        "Jim P\n"
        "johannes-lange\n"
        "Jonas Nyrup\n"
        "Jonatan Nyberg\n"
        "Jonathan Avraham\n"
        "Jonathan Riddell\n"
        "Julien Chaffraix\n"
        "@klangme1ster\n"
        "@kzshantonu\n"
        "Lars Ivar Igesund\n"
        "Lasse Liehu\n"
        "Liang Qi\n"
        "l.inc\n"
        "Luigi Toscano\n"
        "Maciek Borowka\n"
        "Marco Wegner\n"
        "Marko Kohtala\n"
        "Matt Cowell\n"
        "@Matth7878\n"
        "Matthew Di Nardo\n"
        "Matthew Smith\n"
        "Matthias Prager\n"
        "Melchior Franz\n"
        "Michael Pyne\n"
        "Mohamed Eldesoky\n"
        "Muhammad Usama\n"
        "Nelson Almeida\n"
        "@Newtomic\n"
        "@nfshr\n"
        "Nikolay Zlatev\n"
        "Noah Davis\n"
        "Oliver A. Gubler\n"
        "@pandora1986\n"
        "Paul Schulze\n"
        "Pavel Fric\n"
        "Pedro Montes Alcalde\n"
        "Petri Damstén\n"
        "Philippe Fremy\n"
        "Pieter Pareit\n"
        "Piotr Halama\n"
        "@playerofgames\n"
        "@rafa4mat\n"
        "Rafael Fraga\n"
        "@RedNova84\n"
        "rewq\n"
        "Riccardo Belli\n"
        "Roberto Alsina\n"
        "Rodrigo Pedra\n"
        "Roger Sachan\n"
        "Roland 'liquidat' Wolters\n"
        "@Sacryn\n"
        "Sarah Hobbs\n"
        "Simo Nikula\n"
        "Stephan Binner\n"
        "Steven Honeyman\n"
        "stevenhoneyman\n"
        "Theodore R. Smith\n"
        "Thomas Lübking\n"
        "Thomas Nagy\n"
        "@tosione\n"
        "Valeriy Vyrva\n"
        "Vibet Alexis\n"
        "Vitaly Zaitsev\n"
        "Vladimir Pouzanov\n"
        "Wictor Lund\n"
        "Witold Wysota\n"
        "0x414c!\n"
        "1100101");
    auto* friendsGrid = new QGridLayout;
    friendsGrid->setHorizontalSpacing(columnSpacing);
    friendsGrid->setVerticalSpacing(nameSpacing);
    friendsGrid->addWidget(creditHeading(tr("Friends"), credits), 0, 0, 1, 3, Qt::AlignHCenter);
    friendsGrid->addWidget(new AboutDivider(credits), 1, 0, 1, 3);
    const QStringList friendsList = friends.split(QLatin1Char('\n'));
    for (int i = 0; i < friendsList.size(); ++i)
        friendsGrid->addWidget(new AboutLabel(friendsList.at(i), credits), 2 + i / 3, i % 3);
    for (int column = 0; column < 3; ++column)
        friendsGrid->setColumnStretch(column, 1);
    creditsLayout->addLayout(friendsGrid);
    creditsLayout->addStretch();
    contributors->setWidget(credits);
    credits->setAutoFillBackground(false);
    mainLayout->addWidget(contributors, 1);
    mainLayout->addWidget(new AboutDivider(this));

    auto* footerInfo = new QHBoxLayout;
    auto* copyright = new AboutLabel(tr("Copyright (C) %1 The %2 developers")
        .arg(QStringLiteral("2004-2026"), QStringLiteral("SpeedCrunch")), this);
    resizeLabelFont(copyright, 0.92);
    copyright->useSecondaryColor();
    footerInfo->addWidget(copyright, 1, Qt::AlignVCenter);
    footerInfo->addWidget(closeButtonBox(this, tr("Close")));
    mainLayout->addLayout(footerInfo);

    connect(license, &QPushButton::clicked, this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("License"));
        auto* notices = new QPlainTextEdit(&dialog);
        notices->setAccessibleName(tr("License"));
        notices->setReadOnly(true);
        notices->setFrameShape(QFrame::NoFrame);
        notices->viewport()->setAutoFillBackground(false);
        notices->setPlainText(
            tr("This program is free software; you can redistribute it and/or "
               "modify it under the terms of the GNU General Public License "
               "as published by the Free Software Foundation; either version 2 "
               "of the License, or (at your option) any later version")
            + QStringLiteral("\n\n")
            + tr("This program is distributed in the hope that it will be useful, "
                 "but WITHOUT ANY WARRANTY; without even the implied warranty of "
                 "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the "
                 "GNU General Public License for more details."));
        auto* layout = new QVBoxLayout(&dialog);
        layout->addWidget(notices);
        layout->addWidget(closeButtonBox(&dialog, tr("Close")));
        dialog.resize(520, 260);
        dialog.exec();
    });

    contributors->setFocus();
    resize(qMax(640, minimumSizeHint().width()), 480);
}
