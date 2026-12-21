#include "deviceviewer.h"
#include "copyplan.h"
#include <QtWidgets>
#include <QStorageInfo>

namespace {
QSettings prefs() { return QSettings("VajskiDs Consoles","Total Velocity"); }
QString sizeText(quint64 bytes) { return QLocale().formattedDataSize(bytes); }
}

void DeviceViewer::addNavigation(bool pc, QVBoxLayout *box)
{
    int p=pc?0:1;
    auto *row=new QHBoxLayout;
    auto *bar=tabs[p]=new QTabBar;
    bar->setMovable(true);
    bar->setTabsClosable(false);
    connect(bar,&QTabBar::currentChanged,this,[bar]{bar->setTabsClosable(bar->count()>1);});
    bar->setExpanding(false);
    bar->setElideMode(Qt::ElideMiddle);
    bar->addTab(pc?"Home":"Drives");
    row->addWidget(bar,1);
    auto *plus=new QToolButton;
    plus->setText("+");
    plus->setToolTip("Open another tab (Ctrl+T)");
    row->addWidget(plus);
    auto *star=new QToolButton;
    star->setText("★");
    star->setToolTip("Favourite locations");
    row->addWidget(star);
    auto *filter=filters[p]=new QLineEdit;
    filter->setMaximumWidth(180);
    filter->setPlaceholderText("Filter  Ctrl+F");
    filter->setClearButtonEnabled(true);
    row->addWidget(filter);
    box->insertLayout(0,row);
    auto *crumb=crumbs[p]=new QHBoxLayout;
    box->insertLayout(2,crumb);
    auto open=[this,pc](const QString &path) {
        setActivePane(pc?ActivePane::Local:ActivePane::Fatx);
        if (pc) navigateLocal(path); else navigateFatx(path);
        syncLocation(pc);
    };
    connect(bar,&QTabBar::currentChanged,this,[bar,open](int i) {
        if (i>=0 && bar->tabData(i).isValid()) open(bar->tabData(i).toString());
    });
    connect(plus,&QToolButton::clicked,this,[bar] {
        int n=bar->addTab(bar->tabText(bar->currentIndex()));
        bar->setTabData(n,bar->tabData(bar->currentIndex()));
        bar->setCurrentIndex(n);
    });
    connect(bar,&QTabBar::tabCloseRequested,this,[bar](int i) {
        if (bar->count()>1) bar->removeTab(i);
        bar->setTabsClosable(bar->count()>1);
    });
    connect(star,&QToolButton::clicked,this,[star,bar,open,p] {
        QMenu menu;
        auto k=QString("places%1").arg(p);
        auto entries=prefs().value(k).toStringList();
        QString here=bar->tabData(bar->currentIndex()).toString();
        auto *toggle=menu.addAction(entries.contains(here)?"Remove favourite":"Save this folder");
        menu.addSeparator();
        for (const auto &s:entries) menu.addAction(s)->setData(s);
        QAction *a=menu.exec(star->mapToGlobal(star->rect().bottomLeft()));
        if (a==toggle) {
            if (!entries.removeAll(here)) entries.prepend(here);
            prefs().setValue(k,entries);
        } else if (a) open(a->data().toString());
    });
    connect(filter,&QLineEdit::textChanged,this,[this,pc](const QString &s) {
        if (pc) {
            localMarks.clear();
            localView->clearSelection();
            localView->setCurrentIndex({});
        } else {
            fatxMarks.clear();
            fatxView->clearSelection();
            fatxView->setCurrentItem(nullptr);
        }
        filterRows(pc,s);
        updateMarkStatus();
    });
}

void DeviceViewer::filterRows(bool pc,const QString &s)
{
    if (pc) {
        auto root=localView->rootIndex();
        for(int i=0;i<localModel->rowCount(root);++i)
            localView->setRowHidden(i,root,!localModel->fileName(localModel->index(i,0,root)).contains(s,Qt::CaseInsensitive));
    } else for(int i=0;i<fatxView->topLevelItemCount();++i) {
        auto *item=fatxView->topLevelItem(i);
        item->setHidden(!item->text(0).contains(s,Qt::CaseInsensitive));
    }
}

void DeviceViewer::syncLocation(bool pc)
{
    int p=pc?0:1;
    QString path=pc ? localModel->rootPath() : currentFatxPath;
    QString flat=QString(path).replace('\\','/');
    auto *bar=tabs[p];
    int idx=bar->currentIndex();
    auto parts=flat.split('/',Qt::SkipEmptyParts);
    bar->setTabText(idx,parts.isEmpty()?"/":parts.last());
    bar->setTabData(idx,path);
    bar->setTabToolTip(idx,path);
    auto *row=crumbs[p];
    while (auto *item=row->takeAt(0)) { if (item->widget()) item->widget()->deleteLater(); delete item; }
    if (flat.startsWith("//")) flat=flat.mid(2), parts.prepend("//");
    else if (flat.startsWith('/')) parts.prepend("/");
    QString prefix;
    for(int i=0;i<parts.size();++i) {
        auto part=parts[i];
        prefix+=part;
        if (!prefix.endsWith('/')) prefix+="/";
        if (i>0 && i<parts.size()-3) continue;
        auto *btn=new QToolButton;
        btn->setAutoRaise(true);
        btn->setText(QFontMetrics(btn->font()).elidedText(part,Qt::ElideMiddle,106).replace("&","&&")+"  ›");
        btn->setToolTip(prefix);
        row->addWidget(btn);
        connect(btn,&QToolButton::clicked,this,[this,pc,prefix] {
            if(pc) navigateLocal(prefix); else navigateFatx(prefix);
        });
    }
    row->addStretch();
    if (pc) {
        QStorageInfo vol(path);
        if(vol.isValid() && vol.isReady() && vol.bytesTotal()>0) {
            usage[0]->setValue(int(100.0*(vol.bytesTotal()-vol.bytesAvailable())/vol.bytesTotal()));
            usage[0]->setFormat(sizeText(vol.bytesAvailable())+" free");
        } else { usage[0]->reset(); usage[0]->setFormat("Unknown"); }
    }
}

void DeviceViewer::setupCommands(QHBoxLayout *row)
{
    auto command=[this,row](QString name,QString key,auto fn) {
        auto *b=new QPushButton(name,this);
        b->setAutoDefault(false);
        b->setToolTip(key);
        row->addWidget(b);
        connect(b,&QPushButton::clicked,this,fn);
        if (!key.isEmpty()) {
            auto *sc=new QShortcut(QKeySequence(key),this);
            sc->setContext(Qt::WidgetWithChildrenShortcut);
            connect(sc,&QShortcut::activated,this,fn);
        }
    };
    command("F3 View","F3",[this]{ editText(false); });
    command("F4 Edit","F4",[this]{ editText(true); });
    command("F6 Move","F6",[this]{ moveSelection(); });
    command("F7 Folder","F7",[this]{ if(activePane==ActivePane::Local)createLocalFolder();else createFatxFolder(); });
    command("F8 Delete","F8",[this]{ deleteActivePaneSelection(); });
    command("Find","Alt+F7",[this]{ inspect("Search"); });
    command("Rename","Ctrl+M",[this]{ batchRename(); });
    auto *more=new QPushButton("Tools",this);
    auto *menu=new QMenu(more);
    more->setMenu(menu);
    row->addWidget(more);
    for(QString name:{"Game library","Storage","Duplicates","Compare","Save manager","HddX","Integrity","SMART","Transfer history","Xbox transfer"})
        menu->addAction(name,this,[this,name]{ inspect(name); });
    auto *verify=menu->addAction("Verify transfers with SHA-256");
    verify->setCheckable(true);
    verify->setChecked(prefs().value("verify",false).toBool());
    connect(verify,&QAction::toggled,this,[](bool on){ prefs().setValue("verify",on); });
    auto fontSize=[this](int delta) {
        int size=qBound(8,prefs().value("font",10).toInt()+delta,20);
        prefs().setValue("font",size);
        QFont f=font(); f.setPointSize(size);
        localView->setFont(f); fatxView->setFont(f);
    };
    menu->addAction("Larger file text",this,[fontSize]{fontSize(1);});
    menu->addAction("Smaller file text",this,[fontSize]{fontSize(-1);});
    fontSize(0);
    for (int p=0;p<2;++p) {
        auto *view=p?static_cast<QTreeView*>(fatxView):localView;
        auto *h=view->header();
        QString k=QString("header%1").arg(p);
        h->setStretchLastSection(false);
        h->setSectionsMovable(true);
        h->setSectionResizeMode(QHeaderView::Interactive);
        h->setMinimumSectionSize(52);
        h->resizeSection(0,280); h->resizeSection(1,100); h->resizeSection(3,150);
        h->restoreState(prefs().value(k).toByteArray());
        auto save=[h,k]{ prefs().setValue(k,h->saveState()); };
        connect(h,&QHeaderView::sectionResized,this,save);
        connect(h,&QHeaderView::sectionMoved,this,save);
        connect(h,&QHeaderView::sortIndicatorChanged,this,save);
        h->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(h,&QWidget::customContextMenuRequested,this,[h,view,save](QPoint pos){
            QMenu columns;
            for (int i=1;i<4;++i) {
                auto *act=columns.addAction(view->model()->headerData(i,Qt::Horizontal).toString());
                act->setCheckable(true);
                act->setChecked(!h->isSectionHidden(i));
                connect(act,&QAction::toggled,h,[h,i,save](bool on){h->setSectionHidden(i,!on); save();});
            }
            columns.exec(h->mapToGlobal(pos));
        });
        view->setAlternatingRowColors(true);
    }
    connect(localModel,&QAbstractItemModel::layoutChanged,this,[this]{filterRows(true,filters[0]->text());});
    connect(localModel,&QFileSystemModel::directoryLoaded,this,[this]{filterRows(true,filters[0]->text());});
}

bool DeviceViewer::reviewPlan(QList<VelocityTransferItem> &items)
{
    try {
        auto changes=CopyPlan::prepare(items,currentFatxPath.mid(7).section('\\',1).size()+2);
        for(auto &i:items) i.verify=prefs().value("verify",false).toBool();
        if (changes.isEmpty()) return true;
        QDialog d(this);
        d.setWindowTitle("FATX copy preview");
        d.resize(870,480);
        auto *layout=new QVBoxLayout(&d);
        layout->addWidget(new QLabel(QString("%1 adjustments on Xbox only. PC originals stay unchanged.").arg(changes.size())));
        auto *table=new QTableWidget(changes.size(),3);
        layout->addWidget(table);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setHorizontalHeaderLabels({"PC name","Xbox name","Action"});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        for(int r=0;r<changes.size();++r) for(int c=0;c<3;++c) {
            auto *v=new QTableWidgetItem(changes[r][c]);
            v->setToolTip(v->text());
            table->setItem(r,c,v);
        }
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
        buttons->addButton("Fix all and transfer",QDialogButtonBox::AcceptRole);
        connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        layout->addWidget(buttons);
        if (!d.exec()) return false;
        auto folder=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/conversions";
        QDir().mkpath(folder);
        QFile log(folder+"/"+QUuid::createUuid().toString(QUuid::Id128)+".json");
        QJsonArray array;
        for (const auto &r:changes) array.append(QJsonArray::fromStringList(r));
        auto bytes=QJsonDocument(array).toJson();
        if (!log.open(QIODevice::NewOnly|QIODevice::WriteOnly) || log.write(bytes)!=bytes.size() || !log.flush())
            throw QString("Unable to record name changes in ")+folder;
        statusBar->showMessage("Conversion log: "+log.fileName(),15000);
        return true;
    } catch(const QString &why) {
        QMessageBox::warning(this,"Nothing copied",why);
        return false;
    }
}

void DeviceViewer::editText(bool edit)
{
    const bool pc=activePane==ActivePane::Local;
    auto paths=selectedLocalPaths();
    auto *entry=pc?nullptr:selectedFatxEntry();
    if(pc ? paths.size()!=1 : (!entry || (entry->fileAttributes & FatxDirectory))) return;
    QString path=pc?paths.first():entryPath(entry);
    try {
        QByteArray data;
        if(pc) {
            QFile file(path);
            if(!file.open(QIODevice::ReadOnly)) throw file.errorString();
            data=file.read(1048577);
        } else {
            data.resize(qMin<qint64>(entry->fileSize,1048577));
            if(data.size()) currentDrive->GetFatxIO(entry).ReadBytes(reinterpret_cast<BYTE*>(data.data()),data.size());
        }
        bool bom=data.startsWith("\xef\xbb\xbf");
        QByteArray body=bom?data.mid(3):data;
        bool binary=data.contains('\0') || QString::fromUtf8(body).toUtf8()!=body;
        if(edit && (data.size()>1048576 || binary)) throw QString("Editing requires UTF-8 text up to 1 MiB.");
        QDialog d(this);
        d.setWindowTitle(path);
        d.resize(760,530);
        auto *box=new QVBoxLayout(&d);
        if(binary || data.size()>1048576)
            box->addWidget(new QLabel(binary?"Hex preview • first 4 KiB":"Preview • first 1 MiB"));
        auto *text=new QPlainTextEdit;
        text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        text->setReadOnly(!edit);
        QString content;
        if(binary) {
            for(int i=0;i<qMin<qsizetype>(4096,data.size());i+=16)
                content+=QString("%1  %2\n").arg(i,8,16,QChar('0')).arg(QString::fromLatin1(data.mid(i,16).toHex(' ')));
        } else content=QString::fromUtf8(body);
        text->setPlainText(content);
        box->addWidget(text);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
        if(edit) buttons->addButton(QDialogButtonBox::Save);
        connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        box->addWidget(buttons);
        if(!d.exec() || !edit || !text->document()->isModified()) return;
        auto bytes=text->toPlainText().toUtf8();
        if(data.contains("\r\n")) bytes.replace("\n","\r\n");
        if(bom) bytes.prepend("\xef\xbb\xbf");
        if(bytes.size()>1048576) throw QString("Edited text exceeds 1 MiB.");
        if(pc) {
            QFile check(path);
            if(!check.open(QIODevice::ReadOnly) || check.read(1048577)!=data) throw QString("Source changed. Reopen the file.");
            check.close();
            QSaveFile out(path);
            if(!out.open(QIODevice::WriteOnly) || out.write(bytes)!=bytes.size() || !out.commit()) throw out.errorString();
        } else {
            auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/backups";
            QDir().mkpath(dir);
            QFile backup(dir+"/"+QUuid::createUuid().toString(QUuid::Id128)+"-"+QString::fromStdString(entry->name));
            if(!backup.open(QIODevice::WriteOnly|QIODevice::NewOnly) || backup.write(data)!=data.size() || !backup.flush())
                throw QString("Could not back up original.");
            QTemporaryDir tmp;
            QFile out(tmp.filePath("edit.txt"));
            if(!tmp.isValid() || !out.open(QIODevice::WriteOnly) || out.write(bytes)!=bytes.size() || !out.flush()) throw out.errorString();
            out.close();
            currentDrive->GetFatxIO(entry).ReplaceFile(out.fileName().toStdString());
            refreshFatx();
            statusBar->showMessage("Original saved to "+backup.fileName(),20000);
        }
    } catch(const std::string &s) { QMessageBox::warning(this,path,QString::fromStdString(s)); }
      catch(const QString &s) { QMessageBox::warning(this,path,s); }
}

void DeviceViewer::batchRename()
{
    bool pc=activePane==ActivePane::Local;
    if(!pc && !currentFatxDirectory) return;
    auto paths=selectedLocalPaths();
    auto entries=selectedFatxEntries();
    int n=pc?paths.size():entries.size();
    if(n<2) { if(pc) renameLocalSelection(); else renameFatxSelection(); return; }
    QString find=QInputDialog::getText(this,"Rename selection","Find literal text");
    if(find.isEmpty()) return;
    bool ok=false;
    auto replacement=QInputDialog::getText(this,"Rename selection","Replace with",QLineEdit::Normal,{},&ok);
    if(!ok) return;
    QSet<QString> used;
    QStringList next,preview;
    try {
        for(int i=0;i<n;++i) {
            auto old=pc?QFileInfo(paths[i]).fileName():QString::fromStdString(entries[i]->name);
            auto name=QString(old).replace(find,replacement);
            if(old!=name) {
                if(!CopyPlan::valid(name) || used.contains(name.toCaseFolded()) ||
                    (pc?QFileInfo::exists(QFileInfo(paths[i]).dir().filePath(name)):currentDrive->FileExists(currentFatxDirectory,name.toStdString())))
                    throw std::string("Invalid or occupied name: ")+name.toStdString();
                preview<<old+"  →  "+name;
            }
            next<<name;
            used.insert(name.toCaseFolded());
        }
        if(preview.isEmpty() || QMessageBox::question(this,"Rename "+QString::number(preview.size())+" items?",
            preview.mid(0,12).join("\n")+"\n\nDisc references will not be edited.")!=QMessageBox::Yes) return;
        for(int i=0;i<n;++i) {
            if(pc) {
                QFileInfo info(paths[i]);
                if(info.fileName()!=next[i] && !info.dir().rename(info.fileName(),next[i])) throw std::string("Could not rename ")+paths[i].toStdString();
            } else if(entries[i]->name!=next[i].toStdString()) {
                auto *e=entries[i];
                auto io=currentDrive->GetFatxIO(e);
                e->name=next[i].toStdString();
                e->nameLen=e->name.size();
                io.WriteEntryToDisk();
                e->cachedFiles.clear(); e->readDirectories=false;
            }
        }
    } catch(const std::string &s) { QMessageBox::warning(this,"Rename stopped",QString::fromStdString(s)); }
    if(pc) refreshLocal(); else refreshFatx(true);
}

void DeviceViewer::moveSelection()
{
    bool pc=activePane==ActivePane::Local;
    QString dest;
    if(pc) dest=QFileDialog::getExistingDirectory(this,"Move into folder",localModel->rootPath());
    else if(currentFatxDirectory) dest=QInputDialog::getText(this,"Move within partition","Xbox destination folder",QLineEdit::Normal,currentFatxPath);
    if(dest.isEmpty()) return;
    captureSelection(true);
    pasteSelection(dest);
}

void DeviceViewer::captureSelection(bool cut)
{
    held.clear();
    heldLocal=activePane==ActivePane::Local;
    heldCut=cut;
    heldDrive=currentDrive;
    if(heldLocal) held=selectedLocalPaths();
    else if(currentFatxDirectory) for(auto *e:selectedFatxEntries()) held<<entryPath(e);
    statusBar->showMessage(QString("%1 items ready to %2").arg(held.size()).arg(cut?"move":"copy"),6000);
}

void DeviceViewer::pasteSelection(QString dest)
{
    if(held.isEmpty() || (!heldLocal && heldDrive!=currentDrive)) return;
    bool pc=activePane==ActivePane::Local;
    try {
        if(!heldCut && pc!=heldLocal) {
            if(heldLocal) startLocalToFatx(held);
            else {
                QList<FatxFileEntry*> list;
                for(auto &p:held) {
                    auto *e=currentDrive->GetFileEntry(p.toStdString());
                    if(!e) throw std::string("Source no longer exists.");
                    list<<e;
                }
                startFatxToLocal(list);
            }
            return;
        }
        if(!heldCut || pc!=heldLocal) throw std::string("Copy between panes. Cut and move within one filesystem.");
        if(dest.isEmpty()) dest=pc?localModel->rootPath():currentFatxPath;
        if(QMessageBox::question(this,"Move selection",QString("Move %1 items into %2?").arg(held.size()).arg(dest))!=QMessageBox::Yes) return;
        if(!pc) { fatxMarks.clear(); fatxView->clear(); currentFatxDirectory=nullptr; }
        for(auto &p:held) {
            if(pc) {
                if(!QDir().rename(p,QDir(dest).filePath(QFileInfo(p).fileName()))) throw std::string("Cannot move ")+p.toStdString();
            } else currentDrive->MoveEntry(currentDrive->GetFileEntry(p.toStdString()),currentDrive->GetFileEntry(dest.toStdString()));
        }
    } catch(const std::string &s) { QMessageBox::warning(this,"File operation stopped",QString::fromStdString(s)); }
    held.clear();
    if(pc) refreshLocal(); else if(currentDrive) navigateFatx(currentFatxPath,false);
}

void DeviceViewer::inspect(QString mode)
{
    QDialog d(this);
    d.setWindowTitle(mode);
    d.resize(920,540);
    auto *box=new QVBoxLayout(&d);
    auto *table=new QTreeWidget;
    table->setHeaderLabels({"Name","Details","Location"});
    table->setRootIsDecorated(false);
    table->setAlternatingRowColors(true);
    table->setColumnWidth(0,245);
    table->setColumnWidth(1,245);
    auto *filter=new QLineEdit;
    filter->setPlaceholderText("Filter results");
    box->addWidget(filter);
    box->addWidget(table);
    connect(filter,&QLineEdit::textChanged,table,[table](QString q){
        for(int i=0;i<table->topLevelItemCount();++i) {
            auto *r=table->topLevelItem(i);
            r->setHidden(!(r->text(0)+" "+r->text(1)+" "+r->text(2)).contains(q,Qt::CaseInsensitive));
        }
    });
    auto add=[table](QString name,QString detail,QString path) {
        auto *row=new QTreeWidgetItem(table,{name,detail,path});
        for(int c=0;c<3;++c) row->setToolTip(c,row->text(c));
    };
    auto *bar=new QDialogButtonBox(QDialogButtonBox::Close);
    box->addWidget(bar);
    connect(bar,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    auto action=[&](QString label,int code){
        auto *button=bar->addButton(label,QDialogButtonBox::ActionRole);
        connect(button,&QPushButton::clicked,&d,[&d,code]{d.done(code);});
    };
    bool local=activePane==ActivePane::Local && mode=="Search";
    QStringList upload,download;
    try {
        if(mode=="Transfer history") {
            for(auto line:prefs().value("history").toStringList())
                add(line.section('\t',0,0),line.section('\t',1,1),line.section('\t',2));
            action("Resume pending PC files",5);
            action("Open conversion logs",6);
        } else if(mode=="SMART") {
#ifdef Q_OS_WIN
            QProcess report;
            report.start(qEnvironmentVariable("SystemRoot")+R"(\System32\WindowsPowerShell\v1.0\powershell.exe)",
                {"-NoProfile","-NonInteractive","-Command",
                "Get-PhysicalDisk | ForEach-Object { $r = $_ | Get-StorageReliabilityCounter -ErrorAction SilentlyContinue; "
                "Write-Output (\"$($_.DeviceId) $($_.FriendlyName)|$($_.HealthStatus)|Temperature $($r.Temperature) C   Wear $($r.Wear) %   Hours $($r.PowerOnHours)\") }"});
            if(!report.waitForFinished(15000) || report.exitCode()) throw QString("Windows could not read storage reliability counters.");
            for(QString line:QString::fromLocal8Bit(report.readAllStandardOutput()).split('\n',Qt::SkipEmptyParts))
                add(line.section('|',0,0),line.section('|',1,1),line.section('|',2));
            box->insertWidget(0,new QLabel("All Windows disks. Blank counters are unavailable from this device or adapter."));
#else
            auto name=QFileDialog::getOpenFileName(this,"Open smartctl JSON report");
            if(name.isEmpty()) return;
            QFile src(name);
            if(!src.open(QIODevice::ReadOnly)) throw src.errorString();
            auto doc=QJsonDocument::fromJson(src.readAll()).object();
            if(doc.isEmpty()) throw QString("Invalid report.");
            for(auto key:{"model_name","smart_status","temperature","power_on_time","nvme_smart_health_information_log"}) {
                auto v=doc.value(key);
                if(v.isObject()) {
                    auto o=v.toObject();
                    for(auto k:o.keys()) add(k,o.value(k).toVariant().toString(),name);
                } else if(v.isString()) add(key,v.toString(),name);
            }
#endif
        } else if(local) {
            QDirIterator it(localModel->rootPath(),QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDirIterator::Subdirectories);
            QProgressDialog progress("Listing PC files","Stop",0,0,this);
            progress.setWindowModality(Qt::ApplicationModal);
            while(it.hasNext()) {
                auto p=it.next();
                add(it.fileName(),it.fileInfo().isDir()?"Folder":sizeText(it.fileInfo().size()),p);
                if(table->topLevelItemCount()%256==0) { QApplication::processEvents(); if(progress.wasCanceled()) break; }
            }
        } else {
            if(!currentDrive) throw QString("Open an Xbox device first.");
            if(mode=="Xbox transfer") { xboxTransfer(); return; }
            if(mode=="HddX") {
                auto *root=currentDrive->GetFileEntry("Drive:\\System Partition");
                if(!root) throw QString("System Partition (HddX) is missing.");
                auto *folder=currentDrive->GetFileEntry("Drive:\\System Partition\\Compatibility");
                add("Compatibility",folder?"Found":"Missing",entryPath(root));
                if(folder) {
                    currentDrive->GetChildFileEntries(folder);
                    for(auto &e:folder->cachedFiles) if(e.nameLen!=FATX_ENTRY_DELETED)
                        add(QString::fromStdString(e.name),sizeText(e.fileSize),entryPath(&e));
                }
            } else if(mode=="Compare") {
                if(!currentFatxDirectory) throw QString("Open a destination folder first.");
                currentDrive->GetChildFileEntries(currentFatxDirectory);
                QMap<QString,QString> files;
                QDir dir(localModel->rootPath());
                for(auto n:dir.entryList(QDir::Files|QDir::NoSymLinks)) files[n.toCaseFolded()]=n;
                for(auto &e:currentFatxDirectory->cachedFiles) {
                    if(e.nameLen==FATX_ENTRY_DELETED || (e.fileAttributes & FatxDirectory)) continue;
                    auto n=QString::fromStdString(e.name),f=files.take(n.toCaseFolded());
                    if(f.isEmpty()) { download<<entryPath(&e); add(n,"Xbox only",download.last()); }
                    else if(QFileInfo(dir.filePath(f)).size()!=e.fileSize) add(n,"Size differs • review manually",entryPath(&e));
                }
                for(auto n:files) { upload<<dir.filePath(n); add(n,"PC only",upload.last()); }
                box->insertWidget(0,new QLabel("Current folder files only. Equal sizes are omitted. Only missing files will be copied."));
                if(!upload.isEmpty()) action("Copy missing to Xbox",3);
                if(!download.isEmpty()) action("Copy missing to PC",4);
            } else {
                bool integrity=mode=="Integrity";
                auto *root=currentFatxDirectory;
                if(mode=="Save manager" || mode=="Game library" || !root)
                    root=currentDrive->GetFileEntry("Drive:\\Content");
                if(!root) throw QString("Select a FATX folder.");
                auto *part=root->partition;
                if(integrity) root=&part->root;
                QBitArray seen(integrity?part->clusterCount+1:0);
                QSet<DWORD> folders;
                QHash<QString,QString> names;
                QMap<QString,quint64> sizes;
                QMap<QString,QString> types{{"00000001","Save"},{"00000002","DLC"},{"00004000","Installed game"},
                    {"00007000","Games on Demand"},{"00080000","Demo"},{"000D0000","Arcade"},{"000B0000","Title update"}};
                QProgressDialog progress("Scanning "+entryPath(root),"Cancel",0,0,this);
                progress.setWindowModality(Qt::ApplicationModal);
                progress.setMinimumDuration(200);
                int count=0,fragments=0,links=0;
                std::function<void(FatxFileEntry*,int)> walk=[&](FatxFileEntry *e,int depth) {
                    if(++count%128==0) { QApplication::processEvents(); if(progress.wasCanceled()) throw QString("Scan stopped."); }
                    if(depth>128) throw QString("Excessive directory depth.");
                    auto p=entryPath(e), n=QString::fromStdString(e->name);
                    bool dir=e->fileAttributes & FatxDirectory;
                    if(integrity) {
                        if(!e->partition->clusterCount) throw QString("Invalid empty partition.");
                        currentDrive->ReadClusterChain(e);
                        DWORD prev=0;
                        int runs=0;
                        for(auto c:e->clusterChain) {
                            if(seen.testBit(c)) { ++links; add("Shared cluster",QString::number(c),p); }
                            seen.setBit(c);
                            if(!prev || c!=prev+1) ++runs;
                            prev=c;
                        }
                        if(runs>1) { ++fragments; add(n,QString("%1 extents").arg(runs),p); }
                        if(!dir && quint64(e->clusterChain.size())*part->clusterSize<e->fileSize) add(n,"Short chain",p);
                    }
                    if(mode=="Search" && depth) add(n,dir?"Folder":sizeText(e->fileSize),p);
                    if(dir) {
                        if(folders.contains(e->startingCluster)) throw QString("Repeated directory cluster at ")+p;
                        folders.insert(e->startingCluster);
                        currentDrive->GetChildFileEntries(e);
                        for(auto &f:e->cachedFiles) if(f.nameLen!=FATX_ENTRY_DELETED) walk(&f,depth+1);
                        return;
                    }
                    if(mode=="Storage") sizes[p.mid(entryPath(root).size()+1).section('\\',0,0)]+=e->fileSize;
                    if(mode=="Duplicates") {
                        auto key=n.toCaseFolded()+"/"+QString::number(e->fileSize);
                        if(names.contains(key)) {
                            if(!names[key].isEmpty()) add(n,sizeText(e->fileSize),names[key]);
                            names[key].clear(); add(n,sizeText(e->fileSize),p);
                        } else names[key]=p;
                    }
                    QString type=p.section('\\',-2,-2).toUpper(),id=p.section('\\',-3,-3).toUpper();
                    if(mode=="Save manager" && type=="00000001") add(n,id+" • "+sizeText(e->fileSize),p);
                    if(mode=="Game library") {
                        if(types.contains(type)) add(n,types[type]+" • "+id,p);
                        else if(n.endsWith(".xex",Qt::CaseInsensitive) || n.endsWith(".xbe",Qt::CaseInsensitive)) {
                            currentDrive->GetFileEntryMagic(e);
                            QString summary=QString("Magic %1 • ").arg(e->magic,8,16,QChar('0'))+sizeText(e->fileSize);
                            if(e->magic==0x58455832 && e->fileSize>=24) {
                                auto file=currentDrive->GetFatxIO(e);
                                file.SetPosition(20);
                                DWORD headers=file.ReadDword();
                                if(headers<=4096 && headers<=(e->fileSize-24)/8) {
                                    for(DWORD i=0;i<headers;++i) {
                                        DWORD key=file.ReadDword(),off=file.ReadDword();
                                        if(key==0x00040006 && off<=e->fileSize-24) {
                                            file.SetPosition(off+12);
                                            auto title=file.ReadDword();
                                            file.SetPosition(off+18);
                                            auto disc=file.ReadByte(),total=file.ReadByte();
                                            summary=QString("XEX2 • %1 • Disc %2/%3").arg(title,8,16,QChar('0')).toUpper().arg(disc).arg(total);
                                            break;
                                        }
                                    }
                                }
                            }
                            add(n,summary,p);
                        }
                    }
                };
                walk(root,0);
                if(integrity) {
                    currentDrive->GetFreeMemory(part);
                    seen.setBit(0);
                    seen.setBit(part->clusterCount); // Free-space scan excludes the last index.
                    for(auto range:part->freeClusterRanges) seen.fill(true,range.start,range.start+range.length);
                    add("Unaccounted clusters",QString::number(seen.count(false)),entryPath(root));
                    add("Fragmented entries",QString::number(fragments),entryPath(root));
                    add("Shared clusters",QString::number(links),entryPath(root));
                }
                if(mode=="Duplicates") box->insertWidget(0,new QLabel("Candidates by filename and size. Contents may differ."));
                for(auto key:sizes.keys()) add(key,sizeText(sizes[key]),entryPath(root)+"\\"+key);
                if(mode=="Save manager") {
                    action("Back up selected",4);
                    action("Restore selected",3);
                }
            }
        }
        table->setSortingEnabled(true);
        if(!table->topLevelItemCount()) add("No results","","");
        if(mode!="SMART" && mode!="Transfer history" && mode!="Compare")
            connect(table,&QTreeWidget::itemDoubleClicked,&d,&QDialog::accept);
        int result=d.exec();
        if(result==5) { resumePending(); return; }
        if(result==6) { QDesktopServices::openUrl(QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/conversions")); return; }
        if(result==3 && mode=="Compare") { startLocalToFatx(upload); return; }
        if(result==4 && mode=="Compare") {
            QList<FatxFileEntry*> entries;
            for(auto &p:download) if(auto *e=currentDrive->GetFileEntry(p.toStdString())) entries<<e;
            startFatxToLocal(entries); return;
        }
        if(!result || !table->currentItem() || table->currentItem()->isHidden()) return;
        auto p=table->currentItem()->text(2);
        if(p.isEmpty()) return;
        if(local) { navigateLocal(QFileInfo(p).absolutePath()); localView->setCurrentIndex(localModel->index(p)); return; }
        auto *e=currentDrive->GetFileEntry(p.toStdString());
        if(!e) return;
        if(result==3 || result==4) {
            auto name=p.section('\\',2);
            name.replace('\\','/');
            if(QDir::cleanPath(name)!=name || name.contains("../") || name.contains(':')) throw QString("Unsafe save path.");
            auto file=QDir(localModel->rootPath()).filePath(name);
            if(result==4) {
                QList<VelocityTransferItem> items;
                collectFatxEntry(e,name,items);
                items.first().verify=true;
                startTransfer(VelocityTransferDirection::FatxToLocal,items);
            } else {
                if(!QFileInfo(file).isFile() || QFileInfo(file).isSymLink()) throw QString("Expected backup at ")+file;
                navigateFatx(p.section('\\',0,-2));
                if(currentFatxDirectory && !entryPath(currentFatxDirectory).compare(p.section('\\',0,-2),Qt::CaseInsensitive)) startLocalToFatx({file});
            }
        } else navigateFatx((e->fileAttributes&FatxDirectory)?p:p.section('\\',0,-2));
    } catch(const QString &err) { QMessageBox::warning(this,mode,err); }
      catch(const std::string &err) { QMessageBox::warning(this,mode,QString::fromStdString(err)); }
}

void DeviceViewer::xboxTransfer()
{
    auto entries=selectedFatxEntries();
    if(!currentFatxDirectory || entries.isEmpty() || loadedDrives.size()<2)
        throw QString("Select items on the first Xbox disk and connect a second disk.");
    QDialog d(this);
    d.setWindowTitle("Copy between Xbox disks");
    d.resize(780,420);
    auto *box=new QVBoxLayout(&d);
    auto *combo=new QComboBox;
    for(auto *drive:loadedDrives) if(drive!=currentDrive)
        combo->addItem(driveDisplayName(drive),QVariant::fromValue(drive));
    auto target=[combo]{return combo->currentData().value<FatxDrive*>();};
    box->addWidget(combo);
    auto *panes=new QHBoxLayout;
    box->addLayout(panes);
    auto *source=new QListWidget;
    auto *folders=new QTreeWidget;
    panes->addWidget(source);
    panes->addWidget(folders);
    for(auto *e:entries) source->addItem(entryPath(e));
    folders->setHeaderLabel("Destination folder");
    auto insert=[&](FatxFileEntry *e,QTreeWidgetItem *parent) {
        auto *row=new QTreeWidgetItem(QStringList{QString::fromStdString(e->name)});
        row->setData(0,Qt::UserRole,QVariant::fromValue(e));
        row->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        if(parent) parent->addChild(row); else folders->addTopLevelItem(row);
    };
    auto load=[&]{ folders->clear(); for(auto *p:target()->GetPartitions()) insert(&p->root,nullptr); };
    connect(combo,&QComboBox::currentIndexChanged,&d,load);
    load();
    connect(folders,&QTreeWidget::itemExpanded,&d,[&](QTreeWidgetItem *row){
        if(row->childCount()) return;
        try {
            auto *e=row->data(0,Qt::UserRole).value<FatxFileEntry*>();
            target()->GetChildFileEntries(e);
            for(auto &child:e->cachedFiles)
                if(child.nameLen!=FATX_ENTRY_DELETED && (child.fileAttributes&FatxDirectory)) insert(&child,row);
        } catch(const std::string &s) { QMessageBox::warning(&d,"Read error",QString::fromStdString(s)); }
    });
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton("Copy new items",QDialogButtonBox::AcceptRole);
    box->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec() || !folders->currentItem()) return;
    auto *dest=folders->currentItem()->data(0,Qt::UserRole).value<FatxFileEntry*>();
    auto *drive=target();
    for(auto *e:entries) if(drive->FileExists(dest,e->name)) throw QString("Destination already contains ")+QString::fromStdString(e->name);
    if(QMessageBox::question(this,"Confirm destination",combo->currentText()+"\n"+entryPath(dest)+"\nCopy these items directly?")!=QMessageBox::Yes) return;
    QProgressDialog progress("Copying between disks","Stop after file",0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.show();
    std::function<void(FatxFileEntry*,FatxFileEntry*,int)> copy=[&](FatxFileEntry *e,FatxFileEntry *parent,int depth){
        if(depth>128 || !CopyPlan::valid(QString::fromStdString(e->name))) throw QString("Invalid name or depth.");
        progress.setLabelText(entryPath(e));
        QApplication::processEvents();
        if(progress.wasCanceled()) throw QString("Stopped. Completed files remain on disk.");
        if(e->fileAttributes&FatxDirectory) {
            currentDrive->GetChildFileEntries(e);
            auto *folder=drive->CreateFolder(parent,e->name);
            for(auto &f:e->cachedFiles) if(f.nameLen!=FATX_ENTRY_DELETED) copy(&f,folder,depth+1);
        } else {
            auto input=currentDrive->GetFatxIO(e);
            drive->CreateFileX(parent,e->name);
            auto *created=drive->GetFileEntry(parent->path+parent->name+"\\"+e->name);
            if(!created) throw QString("Failed to locate new file.");
            drive->GetFatxIO(created).CopyFrom(input);
        }
    };
    for(auto *e:entries) copy(e,dest,0);
    statusBar->showMessage("Xbox copy complete",8000);
}

void DeviceViewer::resumePending()
{
    auto list=prefs().value("pending").toStringList();
    if(list.isEmpty() || !currentFatxDirectory) {
        QMessageBox::information(this,"Queue","Select a destination folder and check that a pending PC transfer exists.");
        return;
    }
    QString message="Previous destination\n"+prefs().value("pendingRoot").toString()+
        "\n\nSelected now\n"+deviceCombo->currentText()+"\n"+currentFatxPath+"\n\n"+
        list.mid(0,8).join("\n")+QString("\n\nResume %1 selections here? Files matching SHA-256 will be skipped. Differences will prompt.").arg(list.size());
    if(QMessageBox::question(this,"Resume PC files",message,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
        startLocalToFatx(list,true);
}

void DeviceViewer::measureMarkedFolder()
{
    bool pc=activePane==ActivePane::Local;
    auto idx=pc?localView->currentIndex():fatxView->currentIndex();
    auto path=pc?localPathForIndex(idx):fatxPathForIndex(idx);
    auto *e=pc?nullptr:idx.siblingAtColumn(0).data(EntryRole).value<FatxFileEntry*>();
    if(pc?(!localMarks.contains(path) || !QFileInfo(path).isDir()):
        (!fatxMarks.contains(path) || !e || !(e->fileAttributes&FatxDirectory))) return;
    QProgressDialog progress("Calculating folder size","Cancel",0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);
    quint64 bytes=0;
    int count=0;
    auto tick=[&] {
        if(++count%128==0) {
            progress.setLabelText(path+"\n"+sizeText(bytes));
            QApplication::processEvents();
            if(progress.wasCanceled()) throw std::string("Folder size cancelled");
        }
    };
    try {
        if(pc) {
            QDirIterator it(path,QDir::Files|QDir::NoSymLinks|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
            while(it.hasNext()) { it.next(); bytes+=it.fileInfo().size(); tick(); }
        } else {
            QSet<DWORD> seen;
            std::function<void(FatxFileEntry*,int)> walk=[&](FatxFileEntry *folder,int depth){
                if(depth>128 || seen.contains(folder->startingCluster)) throw std::string("Invalid folder chain.");
                seen.insert(folder->startingCluster);
                currentDrive->GetChildFileEntries(folder);
                for(auto &f:folder->cachedFiles) if(f.nameLen!=FATX_ENTRY_DELETED) {
                    tick();
                    if(f.fileAttributes&FatxDirectory) walk(&f,depth+1);
                    else bytes+=f.fileSize;
                }
            };
            walk(e,0);
        }
        measuredFolders[path]=bytes;
        updateMarkStatus();
        statusBar->showMessage(path+"   "+sizeText(bytes),10000);
    } catch(const std::string &error) {statusBar->showMessage(QString::fromStdString(error),8000);}
}
