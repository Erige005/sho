#include "editor/ManuscriptDoc.h"
#include "editor/VerticalEditor.h"
#include "editor/VerticalLayout.h"
#include "export/Exporter.h"
#include "export/Zip.h"
#include "model/DocFormat.h"
#include "model/Markdown.h"
#include "model/Project.h"
#include "model/Stats.h"

#include <QFile>
#include <QInputMethodEvent>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

class TestWriink : public QObject {
    Q_OBJECT

private slots:
    void markdownRoundTrip_data();
    void markdownRoundTrip();
    void inlineParsing();
    void autoRuby();
    void documentRoundTrip();
    void enterAfterHeadingMakesBody();
    void undoRestoresText();
    void verticalCaretAndHitAgree();
    void verticalWrapsAndHangs();
    void verticalEditorTyping();
    void wordCount();
    void dailyProgress();
    void projectLifecycle();
    void notesRoundTrip();
    void exportsAreWellFormed();
};

void TestWriink::markdownRoundTrip_data()
{
    QTest::addColumn<QString>("md");
    QTest::newRow("headings") << "# Title\n\n## Part\n\n### Sub\n";
    QTest::newRow("emphasis") << "Plain *italic* **bold** ***both*** end.\n";
    QTest::newRow("scene") << "One.\n\n* * *\n\nTwo.\n";
    QTest::newRow("quote") << "> Quoted *line*.\n";
    QTest::newRow("blank") << "A\n\n<br>\n\nB\n";
    QTest::newRow("ruby") << "｜京都《きょうと》駅に着いた。\n";
    QTest::newRow("escapes") << "5 \\* 3 and a \\| bar and \\《 mark.\n";
    QTest::newRow("literal heading") << "\\# not a heading\n";
    QTest::newRow("vietnamese") << "Mưa *rơi* trên **phố cổ**.\n";
}

void TestWriink::markdownRoundTrip()
{
    QFETCH(QString, md);
    QCOMPARE(md::serialize(md::parse(md)), md);
}

void TestWriink::inlineParsing()
{
    const auto spans = md::parseInline("a *b* **c** 2 * 3");
    QCOMPARE(spans.size(), 5);
    QVERIFY(spans[1].italic && !spans[1].bold);
    QVERIFY(spans[3].bold && !spans[3].italic);
    QCOMPARE(spans[4].text, QString(" 2 * 3"));   // a lone star stays literal
}

void TestWriink::autoRuby()
{
    const auto spans = md::parseInline("東京《とうきょう》へ");
    QCOMPARE(spans.size(), 2);
    QCOMPARE(spans[0].text, QString("東京"));
    QCOMPARE(spans[0].ruby, QString("とうきょう"));
    // Kana before 《 is not a base: stays literal.
    QCOMPARE(md::parseInline("かな《x》").size(), 1);
}

void TestWriink::documentRoundTrip()
{
    const QString md = "# 雨の駅\n\n｜京都《きょうと》駅に着いた。\n\nShe *ran*.\n\n* * *\n\n> Quote\n\nEnd.\n";
    ManuscriptDoc doc;
    doc.load(md, BookStyle());
    QCOMPARE(doc.markdown(), md);
    QCOMPARE(doc.firstHeading(), QString("雨の駅"));
}

void TestWriink::enterAfterHeadingMakesBody()
{
    ManuscriptDoc doc;
    doc.load("# Title\n", BookStyle());
    QTextCursor c(doc.document());
    c.movePosition(QTextCursor::End);
    doc.insertParagraphBreak(c);
    c.insertText("Body");
    QCoreApplication::processEvents();
    QCOMPARE(doc.markdown(), QString("# Title\n\nBody\n"));
}

void TestWriink::undoRestoresText()
{
    const QString md = "# T\n\nFirst paragraph.\n";
    ManuscriptDoc doc;
    doc.load(md, BookStyle());
    QTextCursor c(doc.document());
    c.movePosition(QTextCursor::End);
    c.insertText(" More words");
    QCoreApplication::processEvents();   // let the typesetting fix-ups run
    QVERIFY(doc.markdown() != md);
    doc.document()->undo();
    QCoreApplication::processEvents();
    QCOMPARE(doc.markdown(), md);
}

void TestWriink::verticalCaretAndHitAgree()
{
    QTextDocument d;
    QTextCursor c(&d);
    QTextBlockFormat bf;
    bf.setProperty(wk::KindProp, int(wk::Para));
    c.setBlockFormat(bf);
    md::insertBlocks(c, md::parse("｜京都《きょうと》駅に着いたとき、雨はまだ降り続いていた。ABC 123\n\n「すみません」と声をかけた。\n"));
    VerticalLayout lay;
    VerticalLayout::Params p;
    p.em = 20;
    p.columnHeight = 200;
    lay.build(&d, p);
    QVERIFY(lay.columns().size() > 2);
    for (int pos = 0; pos < d.characterCount() - 1; ++pos) {
        const QRectF r = lay.caretRect(pos);
        QCOMPARE(lay.hitTest(QPointF(r.center().x(), r.top() + 3)), pos);
    }
}

void TestWriink::verticalWrapsAndHangs()
{
    QTextDocument d;
    QTextCursor c(&d);
    // Ten characters, column of exactly ten ems, then a 。 that must hang.
    c.insertText(QStringLiteral("あいうえおかきくけこ。さ"));
    VerticalLayout lay;
    VerticalLayout::Params p;
    p.em = 20;
    p.columnHeight = 200;
    p.indent = false;
    lay.build(&d, p);
    QCOMPARE(lay.columns().size(), 2);
    QCOMPARE(lay.columns()[0].cells.size(), 11);   // 。 hangs below the column
    QCOMPARE(lay.columns()[1].cells.first().text, QString("さ"));
}

void TestWriink::verticalEditorTyping()
{
    ManuscriptDoc doc;
    doc.load("# T\n\n<br>\n", BookStyle());
    VerticalEditor ed;
    ed.resize(600, 400);
    ed.setManuscript(&doc);
    ed.applyStyle(BookStyle());
    ed.show();
    QVERIFY(QTest::qWaitForWindowExposed(&ed));
    QTextCursor c(doc.document());
    c.movePosition(QTextCursor::End);
    ed.setTextCursor(c);

    QTest::keyClicks(&ed, "ab");
    QTest::keyClick(&ed, Qt::Key_Up);          // one character back
    QTest::keyClicks(&ed, "X");
    QTest::keyClick(&ed, Qt::Key_Backspace);

    // An IME composition, then its commit.
    QInputMethodEvent pre(QStringLiteral("かん"), {});
    QApplication::sendEvent(&ed, &pre);
    QInputMethodEvent commit;
    commit.setCommitString(QStringLiteral("漢"));
    QApplication::sendEvent(&ed, &commit);
    QTest::keyClick(&ed, Qt::Key_Return);
    QTest::keyClicks(&ed, "z");
    QCoreApplication::processEvents();
    // Enter splits after 漢, so z lands in front of b.
    QCOMPARE(doc.markdown(), QString("# T\n\na漢\n\nzb\n"));

    QTest::keyClick(&ed, Qt::Key_Z, Qt::ControlModifier);   // undo the last typing
    QCoreApplication::processEvents();
    QVERIFY(!doc.markdown().contains('z'));
}

void TestWriink::wordCount()
{
    QCOMPARE(WordCount::count("The rain, it's falling."), 4);
    QCOMPARE(WordCount::count("Mưa rơi trên phố cổ"), 5);
    QCOMPARE(WordCount::count("雨が降る。"), 4);
}

void TestWriink::dailyProgress()
{
    const QString start = "Old words stay here.";
    // Writing counts.
    QCOMPARE(Progress::newWords(start, "Old words stay here. Three new words."), 3);
    // Writing and then deleting cancels out.
    QCOMPARE(Progress::newWords(start, start), 0);
    // Cutting older text does not lower the day.
    QCOMPARE(Progress::newWords(start, "Old here. Two more."), 2);
    // Rewriting in the middle counts only what is new.
    QCOMPARE(Progress::newWords(start, "Old words, rain, stay here."), 1);
    // CJK counts per character.
    QCOMPARE(Progress::newWords("雨が", "雨が降る"), 2);
}

void TestWriink::projectLifecycle()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/Book", "Book", "Me", &err);
    QVERIFY2(p, qPrintable(err));
    QCOMPARE(p->chaptersInOrder().size(), 1);
    const QString part = p->addPart(QString(), "One");
    const QString ch = p->addChapter(part, QString(), "Inside");
    QVERIFY(p->parentOf(ch));
    QVERIFY(p->writeChapter(ch, "# Inside\n\nText.\n"));
    p->remove(p->chaptersInOrder().first()->id);
    QCOMPARE(p->chaptersInOrder().size(), 1);

    auto again = Project::open(tmp.path() + "/Book", &err);
    QVERIFY2(again, qPrintable(err));
    QCOMPARE(again->title(), QString("Book"));
    QCOMPARE(again->readChapter(ch), QString("# Inside\n\nText.\n"));
    QVERIFY(QFile::exists(tmp.path() + "/Book/.trash"));
}

void TestWriink::notesRoundTrip()
{
    NoteData d;
    d.kind = "character";
    d.setValue("name", "Lan");
    d.setValue("role", "Lead");
    d.setValue("appearance", "Short hair.\n\nGrey coat.");
    const NoteData back = NoteFile::parse(NoteFile::serialize(d), "character");
    QCOMPARE(back.value("name"), QString("Lan"));
    QCOMPARE(back.value("role"), QString("Lead"));
    QCOMPARE(back.value("appearance"), QString("Short hair.\n\nGrey coat."));
}

void TestWriink::exportsAreWellFormed()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/B", "Title", "Author", &err);
    QVERIFY(p);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "# Chapter\n\nHello *there*. ｜漢字《かんじ》.\n\n* * *\n\nAfter.\n");
    Exporter::Options opt;
    for (const QString ext : {"epub", "docx", "pdf"}) {
        const QString out = tmp.path() + "/out." + ext;
        const bool ok = ext == "epub" ? Exporter::epub(*p, out, opt, &err)
                      : ext == "docx" ? Exporter::docx(*p, out, opt, &err)
                                      : Exporter::pdf(*p, out, opt, &err);
        QVERIFY2(ok, qPrintable(err));
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray head = f.read(64);
        QVERIFY(ext == "pdf" ? head.startsWith("%PDF") : head.startsWith("PK\x03\x04"));
    }
    // Vertical PDF goes through the tategaki layout.
    BookStyle s = p->style();
    s.vertical = true;
    p->setStyle(s);
    QVERIFY(Exporter::pdf(*p, tmp.path() + "/v.pdf", opt, &err));
    QVERIFY(QFile(tmp.path() + "/v.pdf").size() > 1000);
    if (qEnvironmentVariableIsSet("WRIINK_KEEP_EXPORTS"))
        for (const QString f : {"out.epub", "out.docx", "out.pdf", "v.pdf"})
            QFile::copy(tmp.path() + "/" + f, qEnvironmentVariable("WRIINK_KEEP_EXPORTS") + "/" + f);
}

QTEST_MAIN(TestWriink)
#include "tst_wriink.moc"
