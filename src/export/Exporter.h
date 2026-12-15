#pragma once

#include "model/Markdown.h"

#include <QString>
#include <QVector>

class Project;

namespace Exporter {

struct Options {
    bool titlePage = true;
    QString pageSize = QStringLiteral("A5");   // A5, A4, 6x9
};

struct Chapter {
    QString partTitle;   // set on the first chapter of a part
    QVector<md::Block> blocks;
};

QVector<Chapter> compile(const Project &project);
QString language(const QVector<Chapter> &chapters);   // BCP 47 guess: ja, zh, ko, vi or en

bool epub(const Project &project, const QString &path, const Options &opt, QString *error);
bool docx(const Project &project, const QString &path, const Options &opt, QString *error);
bool pdf(const Project &project, const QString &path, const Options &opt, QString *error);

}
