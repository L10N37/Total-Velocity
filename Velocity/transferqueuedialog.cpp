#include <QtWidgets>
#include "transferqueuedialog.h"

#include <QCloseEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>

TransferQueueDialog::TransferQueueDialog(VelocityTransferDirection direction, FatxDrive *drive,
        const QString &localRoot, const QString &fatxRoot,
        const QList<VelocityTransferItem> &items, QWidget *parent) :
    QDialog(parent), direction(direction), thread(new QThread(this)),
    worker(new TransferWorker(direction, drive, localRoot, fatxRoot, items))
{
    setWindowTitle(direction == VelocityTransferDirection::LocalToFatx ?
            "Copying to Xbox 360" : "Copying to PC");
    setMinimumWidth(620);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    auto *layout = new QVBoxLayout(this);
    currentLabel = new QLabel("Preparing transfer...", this);
    currentLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    currentLabel->setWordWrap(true);
    layout->addWidget(currentLabel);

    auto *details = new QGridLayout();
    filesLabel = new QLabel("Files: 0 / 0", this);
    bytesLabel = new QLabel("Transferred: 0 B / 0 B", this);
    speedLabel = new QLabel("Speed: --", this);
    etaLabel = new QLabel("ETA: --", this);
    details->addWidget(filesLabel, 0, 0);
    details->addWidget(bytesLabel, 0, 1);
    details->addWidget(speedLabel, 1, 0);
    details->addWidget(etaLabel, 1, 1);
    layout->addLayout(details);

    fileProgress = new QProgressBar(this);
    fileProgress->setRange(0, 1000);
    fileProgress->setFormat("Current file: %p%");
    overallProgress = new QProgressBar(this);
    overallProgress->setRange(0, 1000);
    overallProgress->setFormat("Overall: %p%");
    layout->addWidget(fileProgress);
    layout->addWidget(overallProgress);

    root=direction==VelocityTransferDirection::LocalToFatx?fatxRoot:localRoot;
    stats=new QLabel;
    graph=new QLabel;
    layout->addWidget(stats);
    layout->addWidget(graph);
    queue=new QListWidget;
    queue->setDragDropMode(QAbstractItemView::InternalMove);
    queue->setMaximumHeight(94);
    queue->setVisible(false);
    layout->addWidget(queue);
    auto *buttons = new QHBoxLayout();
    if(direction==VelocityTransferDirection::LocalToFatx) {
        for(const auto &item:items) if(!item.relativePath.contains('/')) originals<<item.localPath;
        persist();
        auto add=[this](QStringList paths){
            for(auto path:paths) if(!path.isEmpty() && queue->findItems(path,Qt::MatchExactly).isEmpty()) queue->addItem(path);
            queue->setVisible(queue->count()>0);
            persist();
        };
        auto *files=new QPushButton("+ Files");
        auto *folder=new QPushButton("+ Folder");
        auto *remove=new QPushButton("Remove queued");
        buttons->addWidget(files); buttons->addWidget(folder); buttons->addWidget(remove);
        connect(files,&QPushButton::clicked,this,[this,add]{add(QFileDialog::getOpenFileNames(this,"Add files to queue"));});
        connect(folder,&QPushButton::clicked,this,[this,add]{add({QFileDialog::getExistingDirectory(this,"Add folder to queue")});});
        connect(remove,&QPushButton::clicked,this,[this]{delete queue->takeItem(queue->currentRow()); persist();});
        connect(queue->model(),&QAbstractItemModel::rowsMoved,this,[this]{persist();});
        connect(this,&QDialog::finished,this,[this](int result){if(result && doneOk && queue->count()) emit continueQueue();});
    }
    auto *compact=new QPushButton("Compact");
    compact->setCheckable(true);
    buttons->addWidget(compact);
    connect(compact,&QPushButton::toggled,this,[this](bool small){
        for(auto *label:{graph,filesLabel,bytesLabel,speedLabel,etaLabel}) label->setVisible(!small);
        fileProgress->setVisible(!small);
        adjustSize();
    });
    setWindowFlag(Qt::WindowMinimizeButtonHint);
    if(QSystemTrayIcon::isSystemTrayAvailable()){
        auto *tray=new QSystemTrayIcon(windowIcon(),this);
        auto *hideButton=new QPushButton("Tray");
        buttons->addWidget(hideButton);
        connect(hideButton,&QPushButton::clicked,this,[this,tray]{tray->show(); showMinimized();});
        connect(tray,&QSystemTrayIcon::activated,this,[this,tray]{showNormal();activateWindow();tray->hide();});
        connect(worker,&TransferWorker::finished,this,[this,tray]{if(tray->isVisible()){showNormal();tray->hide();}});
    }
    connect(worker,&TransferWorker::itemSkipped,this,[this]{++skipped;});

    buttons->addStretch();
    pauseButton = new QPushButton("Pause", this);
    cancelButton = new QPushButton("Cancel", this);
    buttons->addWidget(pauseButton);
    buttons->addWidget(cancelButton);
    layout->addLayout(buttons);

    worker->moveToThread(thread);
    connect(thread, &QThread::started, worker, &TransferWorker::run);
    connect(worker, &TransferWorker::currentItemChanged, currentLabel, &QLabel::setText);
    connect(worker, &TransferWorker::currentFileProgressChanged, this,
            [this](quint64 done, quint64 total) {
        if (total > 0 && total <= 64 * 1024 && done == 0)
        {
            fileProgress->setRange(0, 0);
            fileProgress->setFormat("Writing small file...");
            return;
        }
        fileProgress->setRange(0, 1000);
        fileProgress->setFormat(total == 0 ? "Creating directory..." : "Current file: %p%");
        const int value = total == 0 ? 1000 :
                static_cast<int>((static_cast<long double>(done) * 1000) / total);
        fileProgress->setValue(qBound(0, value, 1000));
    });
    connect(worker, &TransferWorker::progressChanged, this, &TransferQueueDialog::updateProgress);
    connect(worker, &TransferWorker::overwriteRequested, this, &TransferQueueDialog::handleOverwrite);
    connect(worker, &TransferWorker::finished, this, &TransferQueueDialog::handleFinished);
    // QThread::quit() is thread-safe. Invoke it directly from the worker's
    // completion signal so shutdown never depends on another GUI event.
    connect(worker, &TransferWorker::finished, thread, &QThread::quit,
            Qt::DirectConnection);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(pauseButton, &QPushButton::clicked, this, &TransferQueueDialog::togglePause);
    connect(cancelButton, &QPushButton::clicked, this, &TransferQueueDialog::cancelTransfer);
}

TransferQueueDialog::~TransferQueueDialog()
{
    if (running && worker)
        worker->requestCancel();
    thread->quit();
    thread->wait();
}

void TransferQueueDialog::start()
{
    if (running)
        return;
    clock.start();
    running = true;
    thread->start();
}

bool TransferQueueDialog::isTransferRunning() const
{
    return running;
}

void TransferQueueDialog::closeEvent(QCloseEvent *event)
{
    if (running)
    {
        QMessageBox::information(this, "Transfer in progress",
                "Use Cancel to stop after the current file finishes.");
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

void TransferQueueDialog::updateProgress(int filesDone, int filesTotal, quint64 bytesDone,
        quint64 bytesTotal, double bytesPerSecond, double filesPerSecond,
        qint64 etaSeconds, bool metadataDominated)
{
    peak=qMax(peak,bytesPerSecond);
    samples.append(bytesPerSecond);
    if(samples.size()>120) samples.removeFirst();
    QPixmap plot(580,64);
    plot.fill(palette().base().color());
    QPainter painter(&plot);
    painter.setPen(QPen(QColor("#269d91"),2));
    for(int i=0;i<samples.size();++i) {
        int y=62-int(60*samples[i]/qMax(1.0,peak));
        painter.drawLine(i*5,62,i*5,y);
    }
    painter.end();
    graph->setPixmap(plot);
    stats->setText(QString("Average %1/s    Peak %2/s    Skipped %3    Finish %4")
        .arg(formatBytes(bytesDone*1000.0/qMax<qint64>(1,clock.elapsed())),formatBytes(peak))
        .arg(skipped).arg(etaSeconds<0?"—":QDateTime::currentDateTime().addSecs(etaSeconds).toString("ddd HH:mm")));
    filesLabel->setText(QString("Files: %1 / %2").arg(filesDone).arg(filesTotal));
    bytesLabel->setText(QString("Transferred: %1 / %2")
            .arg(formatBytes(bytesDone), formatBytes(bytesTotal)));
    if (metadataDominated)
    {
        speedLabel->setText(QString("Activity: %1 files/s — %2")
                .arg(filesPerSecond, 0, 'f', filesPerSecond < 10.0 ? 1 : 0)
                .arg(direction == VelocityTransferDirection::LocalToFatx ?
                        "creating FATX entries" : "creating local files"));
        etaLabel->setText("ETA: calculating after file setup");
    }
    else
    {
        QString speed = bytesPerSecond > 0.0 ?
                QString("Speed: %1/s").arg(formatBytes(static_cast<quint64>(bytesPerSecond))) :
                "Speed: calculating...";
        if (filesPerSecond > 0.0)
            speed += QString("  •  %1 files/s").arg(filesPerSecond, 0, 'f',
                    filesPerSecond < 10.0 ? 1 : 0);
        speedLabel->setText(speed);
        etaLabel->setText(QString("ETA: %1").arg(formatEta(etaSeconds)));
    }

    const int overall = bytesTotal == 0 ? 1000 :
            static_cast<int>((static_cast<long double>(bytesDone) * 1000) / bytesTotal);
    overallProgress->setFormat(metadataDominated ?
            "Overall data: %p% (file setup active)" : "Overall: %p%");
    overallProgress->setValue(qBound(0, overall, 1000));

}

void TransferQueueDialog::handleOverwrite(const QString &source, const QString &destination,
        bool directory)
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    const bool toPC = direction == VelocityTransferDirection::FatxToLocal;
    box.setTextFormat(Qt::PlainText);
    box.setWindowTitle(toPC ? "Xbox to PC - Replace a PC file?" : "PC to Xbox - Replace an Xbox file?");
    box.setText(QString("%1 already exists.\n\nSource: %2\nDestination: %3")
            .arg(directory ? "A directory" : "A file", source, destination));

    QPushButton *replace = box.addButton(toPC ? "Replace on PC" : "Replace on Xbox", QMessageBox::AcceptRole);
    QPushButton *replaceAll = box.addButton(toPC ? "Replace All on PC" : "Replace All on Xbox", QMessageBox::AcceptRole);
    QPushButton *skip = box.addButton("Skip", QMessageBox::DestructiveRole);
    QPushButton *skipAll = box.addButton("Skip All", QMessageBox::DestructiveRole);
    QPushButton *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(cancel);
    box.exec();

    VelocityOverwriteDecision decision = VelocityOverwriteDecision::Cancel;
    if (box.clickedButton() == replace)
        decision = VelocityOverwriteDecision::Replace;
    else if (box.clickedButton() == replaceAll)
        decision = VelocityOverwriteDecision::ReplaceAll;
    else if (box.clickedButton() == skip)
        decision = VelocityOverwriteDecision::Skip;
    else if (box.clickedButton() == skipAll)
        decision = VelocityOverwriteDecision::SkipAll;
    else if (box.clickedButton() == cancel)
        decision = VelocityOverwriteDecision::Cancel;
    if(worker) worker->resolveOverwrite(decision);
}

void TransferQueueDialog::handleFinished(bool cancelled, const QString &error)
{
    running = false;
    doneOk=!cancelled && error.isEmpty();
    if(doneOk) originals.clear();
    persist();
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"VajskiDs Consoles","Total Velocity");
    auto history=settings.value("history").toStringList();
    history.prepend(QDateTime::currentDateTime().toString(Qt::ISODate)+"\t"+
        (cancelled?"Cancelled":doneOk?"Complete":"Failed")+QString(" • %1 skipped").arg(skipped)+"\t"+root+" "+error);
    settings.setValue("history",history.mid(0,100));
    pauseButton->setEnabled(false);
    cancelButton->setText(doneOk && queue->count()?"Review next":"Close");
    disconnect(cancelButton, &QPushButton::clicked, this, &TransferQueueDialog::cancelTransfer);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::accept);

    if (!error.isEmpty())
    {
        currentLabel->setText("Transfer failed");
        QMessageBox::critical(this, "Transfer failed", error);
    }
    else if (cancelled)
        currentLabel->setText("Transfer cancelled after the current file");
    else
    {
        currentLabel->setText("Transfer completed");
        overallProgress->setFormat("Overall: %p%");
        overallProgress->setValue(1000);
        fileProgress->setValue(1000);
    }

    emit transferCompleted(direction == VelocityTransferDirection::LocalToFatx);
}

void TransferQueueDialog::togglePause()
{
    paused = !paused;
    if(worker) worker->requestPause(paused);
    pauseButton->setText(paused ? "Resume" : "Pause");
    if (paused)
        currentLabel->setText("Paused");
}

void TransferQueueDialog::cancelTransfer()
{
    if (QMessageBox::question(this, "Cancel transfer",
            "Cancel after the current file finishes?\n\nStopping in the middle of a FATX write could corrupt the file, so Velocity finishes the active file first.")
            != QMessageBox::Yes)
        return;

    if(!worker || !running) return;
    worker->requestCancel();
    cancelButton->setEnabled(false);
    pauseButton->setEnabled(false);
    currentLabel->setText("Cancelling after the current file...");
}

QString TransferQueueDialog::formatBytes(quint64 bytes)
{
    static const char *units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    long double value = bytes;
    int unit = 0;
    while (value >= 1024.0 && unit < 4)
    {
        value /= 1024.0;
        unit++;
    }
    const int decimals = unit == 0 ? 0 : (value >= 100.0 ? 1 : 2);
    return QString("%1 %2").arg(static_cast<double>(value), 0, 'f', decimals).arg(units[unit]);
}

QString TransferQueueDialog::formatEta(qint64 seconds)
{
    if (seconds < 0)
        return "--";
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    const qint64 secs = seconds % 60;
    return hours > 0 ? QString("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0')) :
            QString("%1:%2").arg(minutes, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0'));
}

void TransferQueueDialog::persist()
{
    if(direction!=VelocityTransferDirection::LocalToFatx) return;
    auto paths=originals;
    for(int i=0;i<queue->count();++i) paths<<queue->item(i)->text();
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"VajskiDs Consoles","Total Velocity");
    settings.setValue("pending",paths);
    settings.setValue("pendingRoot",root);
}
