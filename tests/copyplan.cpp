#ifndef APP_VERSION
#define APP_VERSION "test"
#endif
#include "copyplan.h"
#include "support.h"
#include <QTemporaryDir>
#include <cassert>
#include <iostream>
int main() {
    QTemporaryDir d;
    assert(d.isValid());
    auto item=[&](QString name, QByteArray bytes=QByteArray()) {
        VelocityTransferItem i;
        i.relativePath=name;
        i.localPath=d.filePath(name.section('/',-1));
        i.directory=bytes.isNull();
        if (!i.directory) {
            QFile f(i.localPath);
            assert(f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size());
            i.size=bytes.size();
        }
        return i;
    };
    QList<VelocityTransferItem> a{item("DC,Set"),item("DC,Set/track,01.bin","audio"),
        item("DC,Set/track 01.bin","other"),item("DC,Set/Game.gdi","1\r\n1 0 4 2352 \"track,01.bin\" 0\r\n"),
        item("DC,Set/G.cue","FILE \"track,01.bin\" BINARY\n  TRACK 01 AUDIO\n"),
        item("Play.m3u","#EXTM3U\nDC,Set/Game.gdi\n"),
        item("Headhunter v1.006 (2001)(Sega)(PAL)(M4)(Disc 2 of 2)[!].zip","zip")};
    auto changes=CopyPlan::prepare(a,1);
    assert(changes.size()==6 && a[1].relativePath=="DC Set/track 01 (2).bin");
    assert(a[3].rewritten=="1\r\n1 0 4 2352 \"track 01 (2).bin\" 0\r\n");
    assert(a[4].rewritten.contains("track 01 (2).bin") && a[5].rewritten.contains("DC Set/Game.gdi"));
    assert(a[6].relativePath=="Headhunter (Disc 2).zip");
    QFile original(a[3].localPath);
    assert(original.open(QIODevice::ReadOnly) && original.readAll().contains("track,01.bin"));
    QList<VelocityTransferItem> bad{item("Broken,.m3u","absent.iso")};
    bool blocked=false;
    try { CopyPlan::prepare(bad,1); } catch(const QString&) { blocked=true; }
    assert(blocked);
    // Two paths can collapse to one FATX leaf after accent removal. Keep the
    // valid original name and deterministically suffix the other destination.
    QList<VelocityTransferItem> portuguese{item(QStringLiteral("Recomenda\u00e7\u00e3o.txt"),"unicode"),item("Recomendacao.txt","ascii")};
    const auto originalPath=portuguese[0].localPath;
    CopyPlan::prepare(portuguese,1);
    assert(portuguese[0].localPath==originalPath);
    assert(portuguese[0].relativePath=="Recomendacao (2).txt");
    assert(portuguese[1].relativePath=="Recomendacao.txt");
    QFile unicode(originalPath);
    assert(unicode.open(QIODevice::ReadOnly) && unicode.readAll()=="unicode");
    assert(CopyPlan::fit(QString(80,'x')+".longextension1234",false).endsWith(".longextension1234"));
    for(int n=1;n<250;n++) assert(CopyPlan::valid(CopyPlan::fit(QString(n,'x')+",.nes",false,n)));
    assert(QUrlQuery(Support::donationUrl()).queryItemValue("business")=="foxea88@gmail.com");
    std::cout<<"Copy planner and PayPal destination passed\n";
}

