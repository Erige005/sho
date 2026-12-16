#include "editor/ManuscriptDoc.h"
#include "editor/BookEditor.h"
#include "editor/EditorPane.h"
#include "ui/MainWindow.h"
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
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QAbstractTextDocumentLayout>
#include <QTextDocument>
#include <QTextLayout>

class TestSho : public QObject {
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
    void selectAllDeleteUndo();
    void selectAllDeleteUndoInPane();
    void renameThenDeleteUndo();
    void headingLaidOutAfterUndo();
    void todayCountSurvivesUndo();
    void statusCountsComposingWord();
    void retypedWordCountsAsNew();
    void titleReturnsToStart();
    void wordCount();
    void dailyProgress();
    void projectLifecycle();
    void notesRoundTrip();
    void exportsAreWellFormed();
};

void TestSho::markdownRoundTrip_data()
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

void TestSho::markdownRoundTrip()
{
    QFETCH(QString, md);
    QCOMPARE(md::serialize(md::parse(md)), md);
}

void TestSho::inlineParsing()
{
    const auto spans = md::parseInline("a *b* **c** 2 * 3");
    QCOMPARE(spans.size(), 5);
    QVERIFY(spans[1].italic && !spans[1].bold);
    QVERIFY(spans[3].bold && !spans[3].italic);
    QCOMPARE(spans[4].text, QString(" 2 * 3"));   // a lone star stays literal
}

void TestSho::autoRuby()
{
    const auto spans = md::parseInline("東京《とうきょう》へ");
    QCOMPARE(spans.size(), 2);
    QCOMPARE(spans[0].text, QString("東京"));
    QCOMPARE(spans[0].ruby, QString("とうきょう"));
    // Kana before 《 is not a base: stays literal.
    QCOMPARE(md::parseInline("かな《x》").size(), 1);
}

void TestSho::documentRoundTrip()
{
    const QString md = "# 雨の駅\n\n｜京都《きょうと》駅に着いた。\n\nShe *ran*.\n\n* * *\n\n> Quote\n\nEnd.\n";
    ManuscriptDoc doc;
    doc.load(md, BookStyle());
    QCOMPARE(doc.markdown(), md);
    QCOMPARE(doc.firstHeading(), QString("雨の駅"));
}

void TestSho::enterAfterHeadingMakesBody()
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

void TestSho::undoRestoresText()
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

void TestSho::verticalCaretAndHitAgree()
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

void TestSho::verticalWrapsAndHangs()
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

void TestSho::verticalEditorTyping()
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

void TestSho::selectAllDeleteUndo()
{
    const QString md = "# Chương 1\n\nMưa rơi.\n\nĐoạn hai.\n";
    for (int surface = 0; surface < 2; ++surface) {
        ManuscriptDoc doc;
        doc.load(md, BookStyle());
        BookEditor book;
        VerticalEditor vert;
        QWidget *w = surface == 0 ? static_cast<QWidget *>(&book) : static_cast<QWidget *>(&vert);
        book.setManuscript(&doc);
        vert.setManuscript(&doc);
        vert.applyStyle(BookStyle());
        w->resize(600, 400);
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(w, Qt::Key_Backspace);
        QCoreApplication::processEvents();
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(doc.markdown(), md);
    }
}

void TestSho::selectAllDeleteUndoInPane()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    QVERIFY(p);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "# Chương 1\n");
    const QString md = "# Chương 1\n\nMua roi.\n\nDoan hai.\n";
    EditorPane pane;
    pane.resize(900, 600);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    auto *book = pane.findChild<BookEditor *>();
    QVERIFY(book);
    book->setFocus();
    QTextCursor end(book->document());
    end.movePosition(QTextCursor::End);
    book->setTextCursor(end);
    QTest::keyClick(book, Qt::Key_Return);
    QTest::keyClicks(book, "Mua roi.");
    QTest::keyClick(book, Qt::Key_Return);
    QTest::keyClicks(book, "Doan hai.");
    QTest::qWait(1600);
    pane.saveNow();
    QCOMPARE(p->readChapter(id), md);
    QTest::keyClick(book, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(book, Qt::Key_Backspace);
    QTest::qWait(1600);   // let autosave and word counting run
    QTest::keyClick(book, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(1600);
    pane.saveNow();
    QCOMPARE(p->readChapter(id), md);
}

void TestSho::renameThenDeleteUndo()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    QVERIFY(p);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "# Chương 1\n\nMua roi.\n");
    EditorPane pane;
    pane.resize(900, 600);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    pane.renameChapter("oneshot");
    QTest::qWait(300);
    QCOMPARE(p->readChapter(id), QString("# oneshot\n\nMua roi.\n"));
    auto *book = pane.findChild<BookEditor *>();
    book->setFocus();
    QTest::keyClick(book, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(book, Qt::Key_Backspace);
    QTest::qWait(1600);
    QTest::keyClick(book, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(1600);
    pane.saveNow();
    QCOMPARE(p->readChapter(id), QString("# oneshot\n\nMua roi.\n"));
    // One more undo takes back the rename as a whole, never half of it.
    QTest::keyClick(book, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(1600);
    pane.saveNow();
    QCOMPARE(p->readChapter(id), QString("# Chương 1\n\nMua roi.\n"));
    QCOMPARE(p->find(id)->title, QString("Chương 1"));
}

void TestSho::headingLaidOutAfterUndo()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "# One Shot\n\nThỉnh thoảng tôi vẫn hay tự hỏi.\n\n<br>\n");
    EditorPane pane;
    pane.resize(1000, 700);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    auto *book = pane.findChild<BookEditor *>();
    book->setFocus();
    QTest::keyClick(book, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(book, Qt::Key_Backspace);
    QTest::qWait(800);
    QTest::keyClick(book, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(800);
    const QTextBlock h = book->document()->begin();
    QCOMPARE(h.text(), QString("One Shot"));
    QVERIFY(h.layout() && h.layout()->lineCount() > 0);
    QVERIFY(book->document()->documentLayout()->blockBoundingRect(h).height() > 0);
}

void TestSho::todayCountSurvivesUndo()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    const QString id = p->chaptersInOrder().first()->id;
    EditorPane pane;
    pane.resize(1000, 700);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    auto *book = pane.findChild<BookEditor *>();
    book->setFocus();
    QTextCursor end(book->document());
    end.movePosition(QTextCursor::End);
    book->setTextCursor(end);
    const int before = Stats::instance().today();
    QTest::keyClick(book, Qt::Key_Return);
    QTest::keyClicks(book, "one two three four five");
    QTest::qWait(900);
    QCOMPARE(Stats::instance().today() - before, 5);
    QTest::keyClick(book, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(book, Qt::Key_Backspace);
    QTest::qWait(900);
    QCOMPARE(Stats::instance().today() - before, 0);
    QTest::keyClick(book, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(900);
    QCOMPARE(Stats::instance().today() - before, 5);
}

void TestSho::statusCountsComposingWord()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "Tôi thích giết người,\n");
    EditorPane pane;
    pane.resize(1000, 700);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    auto *book = pane.findChild<BookEditor *>();
    book->setFocus();
    QTextCursor end(book->document());
    end.movePosition(QTextCursor::End);
    book->setTextCursor(end);
    QTest::keyClick(book, Qt::Key_Space);
    QInputMethodEvent compose(QStringLiteral("okok"), {});   // Telex holds the word until space
    QApplication::sendEvent(book, &compose);
    QTest::qWait(700);
    auto *status = pane.findChild<QLabel *>("Status");
    QVERIFY(status);
    QVERIFY2(status->text().startsWith("5 WORDS"), qPrintable(status->text()));
}

void TestSho::retypedWordCountsAsNew()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "W", "", &err);
    const QString id = p->chaptersInOrder().first()->id;
    p->writeChapter(id, "# One Shot\n\nThỉnh thoảng tôi vẫn hay tự hỏi.\n");
    EditorPane pane;
    pane.resize(1000, 700);
    pane.setProject(p.get());
    pane.show();
    QVERIFY(QTest::qWaitForWindowExposed(&pane));
    pane.openChapter(id);
    auto *book = pane.findChild<BookEditor *>();
    book->setFocus();
    const int before = Stats::instance().today();
    QTextCursor body(book->document());
    body.setPosition(book->document()->findBlockByNumber(1).position());
    body.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    book->setTextCursor(body);
    QTest::keyClicks(book, "Toi thich giet nguoi, okok");
    QTest::qWait(900);
    QCOMPARE(Stats::instance().today() - before, 5);
}

void TestSho::titleReturnsToStart()
{
    QTemporaryDir tmp;
    QString err;
    auto p = Project::create(tmp.path() + "/W", "Home Test", "", &err);
    p.reset();
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.openProject(tmp.path() + "/W"));
    auto *stack = w.findChild<QStackedWidget *>();
    QVERIFY(stack->currentWidget()->objectName() == "Workspace");
    QLabel *title = nullptr;
    for (QLabel *l : w.findChildren<QLabel *>())
        if (l->text() == "Home Test")
            title = l;
    QVERIFY(title);
    QTest::mouseClick(title, Qt::LeftButton);
    QCOMPARE(stack->currentWidget()->objectName(), QString("StartScreen"));
    // The visible link does the same.
    QVERIFY(w.openProject(tmp.path() + "/W"));
    QPushButton *home = nullptr;
    for (QPushButton *b : w.findChildren<QPushButton *>())
        if (b->text().contains("ALL WORKS"))
            home = b;
    QVERIFY(home);
    QTest::mouseClick(home, Qt::LeftButton);
    QCOMPARE(stack->currentWidget()->objectName(), QString("StartScreen"));
}

void TestSho::wordCount()
{
    QCOMPARE(WordCount::count("The rain, it's falling."), 4);
    QCOMPARE(WordCount::count("Mưa rơi trên phố cổ"), 5);
    QCOMPARE(WordCount::count("雨が降る。"), 4);
    const QString vi = QStringLiteral("Tôi thích giết người, okok");
    QCOMPARE(WordCount::count(vi), 5);
    QCOMPARE(WordCount::count(vi.normalized(QString::NormalizationForm_D)), 5);   // combining accents
    QCOMPARE(Progress::newWords("", vi.normalized(QString::NormalizationForm_D)), 5);
}

void TestSho::dailyProgress()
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

void TestSho::projectLifecycle()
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

void TestSho::notesRoundTrip()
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

void TestSho::exportsAreWellFormed()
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
    if (qEnvironmentVariableIsSet("SHO_KEEP_EXPORTS"))
        for (const QString f : {"out.epub", "out.docx", "out.pdf", "v.pdf"})
            QFile::copy(tmp.path() + "/" + f, qEnvironmentVariable("SHO_KEEP_EXPORTS") + "/" + f);
}

QTEST_MAIN(TestSho)
#include "tst_sho.moc"
