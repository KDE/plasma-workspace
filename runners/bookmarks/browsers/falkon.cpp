/*
    SPDX-FileCopyrightText: 2020 Alexander Lohnau <alexander.lohnau@gmx.de>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "falkon.h"
#include "favicon.h"
#include "faviconfromblob.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

Falkon::Falkon()
    : QObject()
    , m_startupProfile(getStartupProfileDir())
    , m_favicon(FaviconFromBlob::falkon(m_startupProfile))
{
}

QList<BookmarkMatch> Falkon::match(const QString &term, bool addEverything)
{
    QList<BookmarkMatch> matches;
    for (const auto &bookmark : std::as_const(m_falkonBookmarkEntries)) {
        const auto obj = bookmark.toObject();
        const QString url = obj.value(u"url").toString();
        BookmarkMatch bookmarkMatch(term, obj.value(u"name").toString(), url);
        if (addEverything || bookmarkMatch.matches()) {
            bookmarkMatch.setIcon(m_favicon->iconFor(url));
            matches << bookmarkMatch;
        }
    }
    return matches;
}

void Falkon::prepare()
{
    m_falkonBookmarkEntries = readChromeFormatBookmarks(m_startupProfile + QStringLiteral("/bookmarks.json"));
}

void Falkon::teardown()
{
    m_falkonBookmarkEntries = QJsonArray();
}

QString Falkon::getStartupProfileDir()
{
    QString profilesIni = QStandardPaths::locate(QStandardPaths::ConfigLocation, QStringLiteral("falkon/profiles/profiles.ini"));
    if (profilesIni.isEmpty()) {
        const QString flatpakProfilesIni = QDir::homePath() + QStringLiteral("/.var/app/org.kde.falkon/config/falkon/profiles/profiles.ini");
        if (QFileInfo::exists(flatpakProfilesIni)) {
            profilesIni = flatpakProfilesIni;
        }
    }
    const QString startupProfile = KSharedConfig::openConfig(profilesIni)->group(u"Profiles"_s).readEntry("startProfile", u"default"_s).remove(u'\"');
    return QFileInfo(profilesIni).dir().absoluteFilePath(startupProfile);
}

#include "moc_falkon.cpp"
