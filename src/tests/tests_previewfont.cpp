// SPDX-License-Identifier: GPL-3.0-or-later
#include "tests_previewfont.h"

#ifdef Q_OS_WIN
#include "../../plugins/itemtext/previewfont.h"

#include <QGuiApplication>
#include <QScopeGuard>
#include <QTest>
#include <QTextCursor>
#include <QTextDocumentFragment>

namespace {

QString installedFamily()
{
    const auto family = QGuiApplication::font().family();
    if (!family.isEmpty() && QFontDatabase::hasFamily(family))
        return family;
    return QFontDatabase::families(QFontDatabase::Latin).value(0);
}

const QString missing = QStringLiteral("CopyQ-Absent-Font-94826");

} // namespace

PreviewFontTests::PreviewFontTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("previewfont"));
}

void PreviewFontTests::leavesPlainTextAndSingleFontAlone() const
{
    QTextDocument doc;
    doc.setPlainText(QStringLiteral("plain"));
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QTextCharFormat format;
    format.setFontFamilies({name});
    QTextCursor(&doc).insertText(QStringLiteral("text"), format);
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
}

void PreviewFontTests::choosesInstalledFamilyWithoutChangingSelection() const
{
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QTextDocument doc;
    doc.setHtml(QStringLiteral("<b style=\"font-family:'%1','%2',serif;color:red\">Test</b>")
                    .arg(missing, name.toHtmlEscaped()));
    QTextCursor cursor(&doc);
    cursor.select(QTextCursor::Document);
    const auto original = cursor.selection().toHtml();
    QVERIFY(original.contains(missing));
    const auto originalText = doc.toPlainText();
    PreviewFont::apply(&doc);
    const auto ranges = doc.firstBlock().layout()->formats();
    QCOMPARE(ranges.size(), 1);
    QCOMPARE(ranges.constFirst().format.property(QTextFormat::FontFamilies).toStringList(), QStringList{name});
    QCOMPARE(ranges.constFirst().start, 0);
    QCOMPARE(ranges.constFirst().length, 4);
    QCOMPARE(doc.toPlainText(), originalText);
    QCOMPARE(cursor.selection().toHtml(), original);
    QVERIFY(!ranges.constFirst().format.hasProperty(QTextFormat::FontWeight));
    QVERIFY(!ranges.constFirst().format.hasProperty(QTextFormat::ForegroundBrush));
}

void PreviewFontTests::leavesComplexTextAndObjectsAlone() const
{
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QTextCharFormat fmt;
    fmt.setFontFamilies({name, missing});
    for (const auto &text : {QStringLiteral("e\u0301"), QStringLiteral("\U0001f680"),
                             QStringLiteral("ab\u200dcd"), QStringLiteral("\uffff")}) {
        QTextDocument doc;
        QTextCursor(&doc).insertText(text, fmt);
        PreviewFont::apply(&doc);
        QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
    }
    QTextDocument doc;
    fmt.setObjectType(QTextFormat::UserObject);
    QTextCursor(&doc).insertText(QStringLiteral("object"), fmt);
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
}

void PreviewFontTests::respectsSubstitutions() const
{
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QFont::insertSubstitution(missing, name);
    const auto restore = qScopeGuard([] { QFont::removeSubstitutions(missing); });
    QTextDocument doc;
    QTextCharFormat fmt;
    fmt.setFontFamilies({missing, name});
    QTextCursor(&doc).insertText(QStringLiteral("fallback"), fmt);
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
}

void PreviewFontTests::leavesMissingFamiliesToQt() const
{
    QTextDocument doc;
    QTextCharFormat fmt;
    fmt.setFontFamilies({missing, missing + QLatin1Char('2')});
    QTextCursor(&doc).insertText(QStringLiteral("caf\u00e9"), fmt);
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    const auto script = QChar::Script_Latin;
    const auto saved = QFontDatabase::applicationFallbackFontFamilies(script);
    const auto restore = qScopeGuard([script, &saved] {
        QFontDatabase::setApplicationFallbackFontFamilies(script, saved);
    });
    QFontDatabase::setApplicationFallbackFontFamilies(script, {installedFamily()});
    doc.clear();
    QTextCursor(&doc).insertText(QStringLiteral("fallback"), fmt);
    PreviewFont::apply(&doc);
    QVERIFY(doc.firstBlock().layout()->formats().isEmpty());
#endif
}

void PreviewFontTests::handlesMultipleBlocks() const
{
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QTextDocument doc;
    QTextCursor cursor(&doc);
    QTextCharFormat fmt;
    fmt.setFontFamilies({name, missing});
    cursor.insertText(QStringLiteral("first"), fmt);
    cursor.insertBlock();
    cursor.insertText(QStringLiteral("abc "), QTextCharFormat());
    cursor.insertText(QStringLiteral("last"), fmt);
    PreviewFont::apply(&doc);
    PreviewFont::apply(&doc);
    QCOMPARE(doc.firstBlock().layout()->formats().size(), 1);
    const auto ranges = doc.lastBlock().layout()->formats();
    QCOMPARE(ranges.size(), 1);
    QCOMPARE(ranges.constFirst().start, 4);
    QCOMPARE(ranges.constFirst().length, 4);
}

void PreviewFontTests::combinesColorChangesWithoutCoveringMissingGlyphs() const
{
    const auto name = installedFamily();
    QVERIFY(!name.isEmpty());
    QTextDocument doc;
    QTextCursor cursor(&doc);
    QTextCharFormat fmt;
    fmt.setFontFamilies({name, missing});
    for (int i = 0; i < 80; ++i) {
        fmt.setForeground(i % 2 ? Qt::red : Qt::blue);
        cursor.insertText(QStringLiteral("x"), fmt);
    }
    fmt.setForeground(Qt::green);
    cursor.insertText(QStringLiteral("\U0001f680"), fmt);
    fmt.setForeground(Qt::magenta);
    cursor.insertText(QStringLiteral("end"), fmt);
    const auto original = doc.toHtml();
    PreviewFont::apply(&doc);
    const auto ranges = doc.firstBlock().layout()->formats();
    QCOMPARE(ranges.size(), 2);
    QCOMPARE(ranges.at(0).start, 0);
    QCOMPARE(ranges.at(0).length, 80);
    QCOMPARE(ranges.at(1).start, 82);
    QCOMPARE(ranges.at(1).length, 3);
    QCOMPARE(doc.toHtml(), original);
}
#endif
