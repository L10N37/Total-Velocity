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
        QFile f(item.localPath);
        assert(f.open(QIODevice::WriteOnly) && f.write(data)==data.size());
        items<<item;
    };
    add("track,01.bin",QByteArray(2014587,'z'));
    add("Head,hunter.gdi","1\r\n1 0 4 2352 \"track,01.bin\" 0\r\n");
    add("empty.bin","");
    auto changes=CopyPlan::prepare(items,1);
    assert(changes.size()==3);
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
        item.fatxEntry=drive.GetFileEntry((root+"\\"+item.relativePath).toStdString());
        assert(item.fatxEntry);
    }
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
        QFile f(QDir(out).filePath(item.relativePath)),original(item.localPath);
        assert(f.open(QIODevice::ReadOnly) && original.open(QIODevice::ReadOnly));
        assert(f.readAll()==(item.rewritten.isNull()?original.readAll():item.rewritten));
    }
    qInfo()<<"PASS queued uploads, SHA-256 resume, empty file, rewritten GDI, round trip extraction";
}
