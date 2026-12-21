#pragma once
#include "transfertypes.h"
#include "Fatx/FatxDrive.h"
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

namespace CopyPlan {
inline bool valid(const QString &name)
{
    return !name.isEmpty() && name != "." && name != ".." && !name.endsWith(' ')
        && !name.endsWith('.') && name.toUtf8().size() == name.size()
        && FatxDrive::ValidFileName(name.toStdString());
}
inline QString fit(QString name, bool directory, int number = 1)
{
    QString ext;
    int dot = name.lastIndexOf('.');
    if (!directory && dot > 0 && name.size()-dot <= 41 && valid(name.mid(dot)))
        ext = name.mid(dot), name.truncate(dot);
    name = name.normalized(QString::NormalizationForm_D)
        .remove(QRegularExpression("\\p{Mn}")).replace(QRegularExpression("[^a-zA-Z0-9 _().&!'@#-]+")," ").simplified();
    QString suffix = number > 1 ? QString(" (%1)").arg(number) : QString();
    static const QRegularExpression disc(R"((?i)\b(?:disc|disk)[ ._-]*(\d{1,2}|[AB])\b)");
    auto match = disc.match(name);
    if (match.hasMatch()) {
        suffix += " (Disc " + match.captured(1).toUpper() + ")";
        name.remove(QRegularExpression(R"((?i)\(?(?:disc|disk)[ ._-]*(?:\d{1,2}|[AB])\b(?: of \d+)?\)?)"));
    }
    // Reserve at least one stem character even when a collision/disc suffix
    // is necessary. Prefer the extension, shortening only if unavoidable.
    ext = ext.left(qMax(0, 41 - int(suffix.size())));
    suffix += ext;
    int limit = 42 - suffix.size();
    if (name.size() > limit)
        name.remove(QRegularExpression(R"(\s+v\d+\.\d+.*$)"));
    while (name.size() > limit && name.contains(QRegularExpression(R"(\s*\([^()]*\)\s*$)")))
        name.remove(QRegularExpression(R"(\s*\([^()]*\)\s*$)"));
    name = name.simplified().left(limit).trimmed();
    while (name.endsWith('.') || name.endsWith(' ')) name.chop(1);
    return (name.isEmpty() ? QString("Untitled").left(limit) : name) + suffix;
}
inline QString parent(const QString &s) { return s.contains('/') ? s.left(s.lastIndexOf('/')+1) : QString(); }
inline QString key(QString s) { return QDir::cleanPath(s.replace('\\','/')).toCaseFolded(); }

// Preserve encoding and newlines. Refuse unresolved references instead of guessing at a track name.
inline void references(VelocityTransferItem &item, const QString &original, const QHash<QString,QString> &mapping)
{
    QString ext = original.section('.',-1).toLower();
    bool playlist = ext=="m3u" || ext=="m3u8";
    if (item.directory || (!playlist && ext!="cue" && ext!="gdi")) return;
    QFile f(item.localPath);
    if (!f.open(QIODevice::ReadOnly) || f.size()>4194304) throw QString("Cannot read descriptor: %1").arg(original);
    QByteArray bytes = f.readAll();
    if (f.error()!=QFile::NoError || bytes.contains('\0')) throw "Unsupported descriptor encoding: " + original;
    bool bom = bytes.startsWith("\xef\xbb\xbf");
    if (bom) bytes.remove(0,3);
    QString text = QString::fromUtf8(bytes);
    const bool latin = text.toUtf8()!=bytes;
    if (latin) text=QString::fromLatin1(bytes);
    QStringList lines=text.split('\n');
    QRegularExpression rx(ext=="cue" ? R"(^\s*FILE\s+(.+?)\s+\S+\s*$)" :
        playlist ? R"(^\s*(.+?)\s*$)" : R"(^\s*\d+\s+\d+\s+\d+\s+\d+\s+(.+?)\s+\d+\s*$)",
        QRegularExpression::CaseInsensitiveOption);
    int count=0;
    for (QString &line : lines) {
        QString simple=line.trimmed();
        if (simple.isEmpty() || (playlist && simple.startsWith('#')) ||
            (ext=="gdi" && !count && simple.toUInt()) ||
            (ext=="cue" && simple.section(QRegularExpression("\\s+"),0,0).compare("FILE",Qt::CaseInsensitive))) continue;
        auto m=rx.match(line);
        if (!m.hasMatch()) throw "Cannot parse references in " + original;
        QString ref=m.captured(1);
        bool quoted=ref.startsWith('"') && ref.endsWith('"');
        if (quoted) ref=ref.mid(1,ref.size()-2);
        auto refKey=key(parent(original)+ref);
        if (!mapping.contains(refKey)) throw "Include referenced file with "+original+": "+ref;
        QString base=parent(item.relativePath);
        auto target=mapping.value(refKey);
        QStringList from=base.split('/',Qt::SkipEmptyParts), to=target.split('/');
        while (!from.isEmpty() && !to.isEmpty() && from.first()==to.first()) { from.removeFirst(); to.removeFirst(); }
        for (qsizetype j=0;j<from.size();++j) to.prepend("..");
        QString next=to.join(ref.contains('\\') ? '\\':'/');
        if (quoted || (!playlist && next.contains(' '))) next='"'+next+'"';
        line.replace(m.capturedStart(1),m.capturedLength(1),next);
        ++count;
    }
    if (!count) throw "No track references found in "+original;
    QString result=lines.join('\n');
    if (result!=text) {
        item.rewritten=latin ? result.toLatin1() : result.toUtf8();
        if (bom) item.rewritten.prepend("\xef\xbb\xbf");
        item.size=item.rewritten.size();
    }
}
inline QList<QStringList> prepare(QList<VelocityTransferItem> &items, int prefixLength)
{
    QHash<QString,QString> mapping;
    QSet<QString> taken, reserved;
    QStringList original;
    QList<QStringList> changes;
    for (auto &i:items) {
        original << i.relativePath;
        if (reserved.contains(key(i.relativePath))) throw "Duplicate selection: "+i.relativePath;
        reserved.insert(key(i.relativePath));
    }
    for (auto &i:items) {
        auto old=i.relativePath, dir=parent(old), leaf=old.section('/',-1);
        auto before=dir.chopped(dir.isEmpty()?0:1);
        if (!dir.isEmpty() && !mapping.contains(key(before))) throw "Missing parent: "+old;
        auto prefix=dir.isEmpty()?QString():mapping.value(key(before))+"/";
        if (i.size>=0x100000000ULL) throw "File exceeds FATX size limit: "+old;
        QString next=leaf;
        for (int n=1; !valid(next) || taken.contains(key(prefix+next)) ||
            (leaf!=next && reserved.contains(key(dir+next))); ++n) {
            if (n>4096) throw "Too many name collisions: "+old;
            next=fit(leaf,i.directory,n);
        }
        i.relativePath=prefix+next;
        if (prefixLength+i.relativePath.size()>250) throw "Path exceeds 250 characters: "+i.relativePath;
        mapping.insert(key(old),i.relativePath);
        taken.insert(key(i.relativePath));
        if (leaf!=next) changes.append({old,i.relativePath,"Rename"});
    }
    if (!changes.isEmpty()) {
        for (qsizetype j=0;j<items.size();++j) {
            references(items[j],original[j],mapping);
            if (!items[j].rewritten.isNull()) changes.append({original[j],items[j].relativePath,"Update references"});
        }
    }
    return changes;
}
}

