#pragma once

#include <QTextBlock>
#include <QTextFormat>

// How a manuscript lives inside a QTextDocument. Every block carries its
// kind; ruby (furigana) is an inline object holding base and reading.
namespace wk {

enum BlockKind { Para = 0, H1 = 1, H2 = 2, H3 = 3, Scene = 4, Quote = 5 };

constexpr int KindProp = QTextFormat::UserProperty + 1;
constexpr int RubyBaseProp = QTextFormat::UserProperty + 2;
constexpr int RubyTextProp = QTextFormat::UserProperty + 3;
constexpr int RubyObjectType = QTextFormat::UserObject + 1;
// Writing day (Julian day) a character was typed on. Never saved to Markdown;
// it only tells the daily count which words are new.
constexpr int WrittenProp = QTextFormat::UserProperty + 20;

inline int blockKind(const QTextBlock &b) { return b.blockFormat().intProperty(KindProp); }

inline bool isRubyFormat(const QTextCharFormat &f) { return f.objectType() == RubyObjectType; }

inline QString sceneBreakText() { return QStringLiteral("*   *   *"); }

// CJK ideographs and the marks that may carry a ruby without an explicit bar.
inline bool isKanji(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0x3400 && u <= 0x4DBF) || (u >= 0xF900 && u <= 0xFAFF)
        || u == 0x3005 /* 々 */ || u == 0x3006 /* 〆 */ || u == 0x30F6 /* ヶ */ || u == 0x30F5;
}

inline bool isCjk(QChar c)
{
    const ushort u = c.unicode();
    return isKanji(c) || (u >= 0x3040 && u <= 0x30FF) || (u >= 0x3000 && u <= 0x303F)
        || (u >= 0xFF00 && u <= 0xFFEF) || (u >= 0xAC00 && u <= 0xD7AF) || (u >= 0x31F0 && u <= 0x31FF);
}

}
