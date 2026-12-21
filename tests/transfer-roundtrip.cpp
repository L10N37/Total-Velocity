#include "workspace-image.h"
#include "transferqueuedialog.h"
#include "copyplan.h"
#include <QtWidgets>
#undef assert
#define assert(x) do { if(!(x)) qFatal("failed: %s",#x); } while(false)
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QTemporaryDir tmp;
    assert(tmp.isValid());
    const auto before=QDir::currentPath();
    assert(QDir::setCurrent(tmp.path()));
    auto restore=qScopeGuard([before]{ QDir::setCurrent(before); });
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
    QTimer::singleShot(30000,&app,[]{qFatal("Transfer timed out");});
    std::string path="disk.img";
    createImage(path);
    FatxDrive drive(new WorkspaceImage(path),FatxHarddrive);
    auto root=QString("Drive:\\Content");
    QList<VelocityTransferItem> items;
    auto add=[&](QString name,QByteArray data){
        VelocityTransferItem item;
        item.relativePath=name;
        item.localPath=tmp.filePath(name);
        item.size=data.size();
        item.verify=true;
        assert(QDir().mkpath(QFileInfo(item.localPath).absolutePath()));
        QFile f(item.localPath);
        assert(f.open(QIODevice::WriteOnly) && f.write(data)==data.size());
        items<<item;
    };
    add("track,01.bin",QByteArray(2014587,'z'));
    add("Head,hunter.gdi","1\r\n1 0 4 2352 \"track,01.bin\" 0\r\n");
    add("empty.bin","");
    // Reproduce the reported Portuguese filename, also with an accented
    // parent path. The Windows source is never renamed or opened for writing.
    const QString sourceDir = QStringLiteral("Aplica\u00e7\u00f5es");
    VelocityTransferItem folder;
    folder.directory = true;
    folder.relativePath = sourceDir;
    folder.localPath = tmp.filePath(sourceDir);
    assert(QDir().mkpath(folder.localPath));
    items << folder;
    const QString longName = sourceDir + QStringLiteral("/Recomenda\u00e7\u00e3o - Excluir pasta godstix antiga.txt");
    const QByteArray portuguese = "original Portuguese readme";
    add(longName,portuguese);
    const QString originalPath=items.last().localPath;
    assert(QFile::setPermissions(originalPath,QFileDevice::ReadOwner|QFileDevice::ReadUser|QFileDevice::ReadGroup|QFileDevice::ReadOther));
    auto restorePermissions=qScopeGuard([&]{QFile::setPermissions(originalPath,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ReadUser|QFileDevice::WriteUser);});
    const auto oldPaths=[&]{QStringList p;for(const auto &item:items)p<<item.localPath;return p;}();
    auto changes=CopyPlan::prepare(items,1);
    assert(changes.size()==5);
    assert(items.last().localPath==originalPath && items.last().relativePath!=longName);
    assert(items.last().relativePath.endsWith(".txt"));
    for(int n=0;n<items.size();++n) assert(items[n].localPath==oldPaths[n]);
    for(int i=0;i<2;++i) {
        for(auto &item:items)item.resume=i;
        TransferQueueDialog queue(VelocityTransferDirection::LocalToFatx,&drive,tmp.path(),root,items);
        bool done=false;
        QObject::connect(&queue,&TransferQueueDialog::transferCompleted,[&](bool xbox){done=xbox;queue.accept();});
        QTimer poll;
        QObject::connect(&poll,&QTimer::timeout,[]{
            if(auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                qFatal("Unexpected confirmation or failure: %s",qPrintable(box->text()));
        });
        poll.start(50);
        queue.start();
        queue.exec();
        assert(done);
    }
    for(auto &item:items) {
        QString mapped=item.relativePath;
        mapped.replace('/','\\');
        item.fatxEntry=drive.GetFileEntry((root+"\\"+mapped).toStdString());
        assert(item.fatxEntry);
    }
    // Replacing the same mapped name must also resolve the untouched Unicode
    // source. The resume pass above tests matching, now explicitly replace.
    VelocityTransferItem overwrite=items.last();
    overwrite.resume=false;
    TransferWorker replace(VelocityTransferDirection::LocalToFatx,&drive,tmp.path(),root,{overwrite});
    bool replaced=false;
    QObject::connect(&replace,&TransferWorker::overwriteRequested,[&](const QString &src,const QString &dst,bool){
        assert(src==originalPath && dst.endsWith(".txt"));
        replace.resolveOverwrite(VelocityOverwriteDecision::Replace);
    });
    QObject::connect(&replace,&TransferWorker::finished,[&](bool cancelled,QString err){
        if(!err.isEmpty()) qFatal("%s",qPrintable(err));
        replaced=!cancelled;
    });
    replace.run();
    assert(replaced);
    auto out=tmp.filePath("out");
    TransferWorker worker(VelocityTransferDirection::FatxToLocal,&drive,out,root,items);
    bool done=false;
    QObject::connect(&worker,&TransferWorker::finished,[&](bool cancelled,QString err){
        if(!err.isEmpty()) qFatal("%s",qPrintable(err));
        done=!cancelled;
    });
    worker.run();
    assert(done);
    for(auto &item:items){
        if(item.directory) continue;
        QFile f(QDir(out).filePath(item.relativePath)),original(item.localPath);
        assert(f.open(QIODevice::ReadOnly) && original.open(QIODevice::ReadOnly));
        assert(f.readAll()==(item.rewritten.isNull()?original.readAll():item.rewritten));
    }
    QFile original(originalPath);
    assert(original.open(QIODevice::ReadOnly) && original.readAll()==portuguese);
    assert(!QFileInfo::exists(tmp.filePath(items.last().relativePath)));
    qInfo()<<"PASS queued uploads, Unicode/read-only source, destination-only shortening, overwrite, SHA-256 resume, empty file, rewritten GDI, round trip extraction";
}

