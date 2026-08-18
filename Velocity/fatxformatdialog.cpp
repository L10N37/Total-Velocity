#include "fatxformatdialog.h"

#include <QAbstractItemView>
#include <QCloseEvent>
#include <QColor>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <exception>
#include <utility>

FatxFormatWorker::FatxFormatWorker(FatxFormatCandidate candidate) :
    candidate(std::move(candidate))
{
}

void FatxFormatWorker::run()
{
    try
    {
        FatxFormatter::FormatXbox360Drive(candidate, &FatxFormatWorker::reportProgress, this);
        emit succeeded();
    }
    catch (const std::string &error)
    {
        emit failed(QString::fromStdString(error));
    }
    catch (const std::exception &error)
    {
        emit failed(QString::fromLocal8Bit(error.what()));
    }
    catch (...)
    {
        emit failed("An unknown error occurred while formatting the disk.");
    }
}

void FatxFormatWorker::reportProgress(void *context, const char *stage,
        std::uint64_t completed, std::uint64_t total)
{
    auto *worker = static_cast<FatxFormatWorker*>(context);
    emit worker->progressChanged(QString::fromUtf8(stage), completed, total);
}

FatxFormatDialog::FatxFormatDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Erase and Format Xbox 360 Drive - Alpha");
    setWindowIcon(QIcon(":/Images/Leaner.png"));
    resize(1060, 610);
    setMinimumSize(850, 520);

    auto *layout = new QVBoxLayout(this);
    auto *warning = new QLabel(
            "This tool permanently erases the selected physical disk, including any existing "
            "Windows partitions or XTAF volumes, and creates the standard Xbox 360 internal XTAF "
            "layout. Boot/system disks are blocked. It is intended for RGH/JTAG consoles and does not create "
            "a Microsoft-signed security sector and will not make an arbitrary disk work on a stock console.",
            this);
    warning->setWordWrap(true);
    warning->setStyleSheet("font-weight: 600; color: #8b0000;");
    layout->addWidget(warning);

    diskList = new QTreeWidget(this);
    diskList->setColumnCount(7);
    diskList->setHeaderLabels({ "Disk", "Model", "Serial", "Capacity", "Bus", "Sectors", "Safety result" });
    diskList->setSelectionMode(QAbstractItemView::SingleSelection);
    diskList->setSelectionBehavior(QAbstractItemView::SelectRows);
    diskList->setAlternatingRowColors(true);
    diskList->setSortingEnabled(true);
    diskList->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    diskList->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    diskList->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    diskList->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    diskList->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    diskList->header()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    diskList->header()->setSectionResizeMode(6, QHeaderView::Stretch);
    layout->addWidget(diskList, 1);

    detailsLabel = new QLabel("Select a disk to review its exact identity and proposed layout.", this);
    detailsLabel->setWordWrap(true);
    detailsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    detailsLabel->setMinimumHeight(100);
    layout->addWidget(detailsLabel);

    stageLabel = new QLabel("No format operation is running.", this);
    progressBar = new QProgressBar(this);
    progressBar->setRange(0, 1000);
    progressBar->setValue(0);
    layout->addWidget(stageLabel);
    layout->addWidget(progressBar);

    auto *buttons = new QDialogButtonBox(this);
    refreshButton = buttons->addButton("Refresh Disks", QDialogButtonBox::ActionRole);
    formatButton = buttons->addButton("Erase and Format Selected Disk", QDialogButtonBox::DestructiveRole);
    closeButton = buttons->addButton(QDialogButtonBox::Close);
    formatButton->setEnabled(false);
    layout->addWidget(buttons);

    connect(refreshButton, &QPushButton::clicked, this, &FatxFormatDialog::scanDisks);
    connect(formatButton, &QPushButton::clicked, this, &FatxFormatDialog::beginFormat);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
    connect(diskList, &QTreeWidget::itemSelectionChanged, this,
            &FatxFormatDialog::updateSelection);

#ifdef _WIN32
    scanDisks();
#else
    refreshButton->setEnabled(false);
    detailsLabel->setText("Physical-disk formatting is currently available on Windows only.");
#endif
}

QString FatxFormatDialog::formatBytes(std::uint64_t bytes)
{
    static const char *suffixes[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    double value = static_cast<double>(bytes);
    int suffix = 0;
    while (value >= 1024.0 && suffix < 4)
    {
        value /= 1024.0;
        suffix++;
    }
    return suffix == 0 ? QString::number(bytes) + " B" :
            QString::number(value, 'f', 2) + " " + suffixes[suffix];
}

void FatxFormatDialog::scanDisks()
{
    if (formatting)
        return;
    setCursor(Qt::WaitCursor);
    diskList->clear();
    candidates.clear();
    formatButton->setEnabled(false);
    detailsLabel->setText("Scanning physical disks...");

    try
    {
        candidates = FatxFormatter::ScanCandidates();
        for (std::size_t index = 0; index < candidates.size(); index++)
        {
            const FatxFormatCandidate &candidate = candidates[index];
            auto *item = new QTreeWidgetItem(diskList);
            item->setData(0, Qt::UserRole, static_cast<qulonglong>(index));
            item->setText(0, QString("Disk %1").arg(candidate.diskNumber));
            item->setText(1, QString::fromStdString(candidate.model));
            item->setText(2, candidate.serialNumber.empty() ? "--" :
                    QString::fromStdString(candidate.serialNumber));
            item->setText(3, formatBytes(candidate.size));
            item->setText(4, QString::fromStdString(candidate.busType));
            item->setText(5, QString("%1 / %2").arg(candidate.logicalSectorSize)
                    .arg(candidate.physicalSectorSize));
            item->setText(6, QString::fromStdString(candidate.eligibilityMessage));
            if (candidate.eligible)
            {
                const QColor color = candidate.partitionCount != 0 ||
                        candidate.existingXtafVolumeCount != 0 ?
                        QColor(170, 80, 0) : QColor(0, 100, 0);
                for (int column = 0; column < diskList->columnCount(); column++)
                    item->setForeground(column, color);
            }
        }
        if (candidates.empty())
            detailsLabel->setText("No physical disks were found. Run Total Velocity as Administrator and refresh.");
        else
            detailsLabel->setText("Select a disk to review its exact identity and proposed layout.");
    }
    catch (const std::string &error)
    {
        detailsLabel->setText(QString::fromStdString(error));
        QMessageBox::critical(this, "Disk scan failed", QString::fromStdString(error));
    }
    unsetCursor();
}

QString FatxFormatDialog::candidateDetails(const FatxFormatCandidate &candidate) const
{
    QString details = QString(
            "PHYSICALDRIVE%1  |  %2  |  Serial: %3\n"
            "Capacity: %4 (%5 bytes)  |  Bus: %6  |  Logical/physical sector: %7/%8 bytes\n"
            "Windows layout: %9, %10 partition(s)  |  Existing XTAF volumes: %11/4\n"
            "Result: %12")
            .arg(candidate.diskNumber)
            .arg(QString::fromStdString(candidate.model))
            .arg(candidate.serialNumber.empty() ? "not reported" :
                    QString::fromStdString(candidate.serialNumber))
            .arg(formatBytes(candidate.size))
            .arg(QString::number(candidate.size))
            .arg(QString::fromStdString(candidate.busType))
            .arg(candidate.logicalSectorSize)
            .arg(candidate.physicalSectorSize)
            .arg(candidate.rawPartitionStyle ? "RAW" : "MBR/GPT/other")
            .arg(candidate.partitionCount)
            .arg(candidate.existingXtafVolumeCount)
            .arg(QString::fromStdString(candidate.eligibilityMessage));

    if (candidate.eligible)
    {
        if (candidate.partitionCount != 0 || candidate.existingXtafVolumeCount != 0)
            details += "\nWARNING: Formatting will permanently erase every existing partition, "
                    "volume and file on this physical disk.";
        try
        {
            const std::vector<FatxFormatVolume> volumes =
                    FatxFormatter::StandardXbox360Layout(candidate.size);
            details += "\nWill create:";
            for (const FatxFormatVolume &volume : volumes)
                details += QString("  %1 @ 0x%2 (%3);")
                        .arg(QString::fromStdString(volume.name))
                        .arg(QString::number(volume.offset, 16).toUpper())
                        .arg(formatBytes(volume.size));
        }
        catch (...)
        {
        }
    }
    return details;
}

void FatxFormatDialog::updateSelection()
{
    const QList<QTreeWidgetItem*> selected = diskList->selectedItems();
    if (selected.isEmpty())
    {
        detailsLabel->setText("Select a disk to review its exact identity and proposed layout.");
        formatButton->setEnabled(false);
        return;
    }
    const std::size_t index = static_cast<std::size_t>(
            selected.first()->data(0, Qt::UserRole).toULongLong());
    if (index >= candidates.size())
        return;
    detailsLabel->setText(candidateDetails(candidates[index]));
    formatButton->setEnabled(!formatting && candidates[index].eligible);
}

void FatxFormatDialog::beginFormat()
{
    const QList<QTreeWidgetItem*> selected = diskList->selectedItems();
    if (formatting || selected.isEmpty())
        return;
    const std::size_t index = static_cast<std::size_t>(
            selected.first()->data(0, Qt::UserRole).toULongLong());
    if (index >= candidates.size() || !candidates[index].eligible)
        return;
    const FatxFormatCandidate candidate = candidates[index];

    const QString target = QString("PHYSICALDRIVE%1").arg(candidate.diskNumber);
    const QString warning = QString(
            "You are about to permanently erase %1.\n\n"
            "Model: %2\nSerial: %3\nCapacity: %4\nBus: %5\n\n"
            "Current layout: %6 with %7 partition(s); existing XTAF volumes: %8/4.\n\n"
            "Every partition, volume and file on this physical disk will be destroyed. "
            "The program will re-check its identity and safety state, then lock and dismount "
            "its volumes before removing the existing layout.\n\n"
            "This layout is for RGH/JTAG consoles and does not include a signed retail security sector.")
            .arg(target)
            .arg(QString::fromStdString(candidate.model))
            .arg(candidate.serialNumber.empty() ? "not reported" :
                    QString::fromStdString(candidate.serialNumber))
            .arg(formatBytes(candidate.size))
            .arg(QString::fromStdString(candidate.busType))
            .arg(candidate.rawPartitionStyle ? "RAW" : "MBR/GPT/other")
            .arg(candidate.partitionCount)
            .arg(candidate.existingXtafVolumeCount);
    if (QMessageBox::warning(this, "Permanently erase physical disk", warning,
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) !=
            QMessageBox::Yes)
        return;

    const QString required = "ERASE " + target;
    bool accepted = false;
    const QString confirmation = QInputDialog::getText(this, "Type the destructive confirmation",
            "Type exactly:\n" + required, QLineEdit::Normal, QString(), &accepted);
    if (!accepted)
        return;
    if (confirmation != required)
    {
        QMessageBox::warning(this, "Confirmation did not match",
                "Nothing was written. The confirmation must match exactly.");
        return;
    }

    setFormatting(true);
    formatSucceeded = false;
    formatFailureMessage.clear();
    stageLabel->setText("Opening and re-validating " + target + "...");
    progressBar->setValue(0);

    workerThread = new QThread(this);
    auto *worker = new FatxFormatWorker(candidate);
    worker->moveToThread(workerThread);
    connect(workerThread, &QThread::started, worker, &FatxFormatWorker::run);
    connect(worker, &FatxFormatWorker::progressChanged, this,
            [this](const QString &stage, quint64 completed, quint64 total) {
        stageLabel->setText(stage);
        const quint64 scaled = total == 0 ? 0 : std::min<quint64>(1000,
                (completed * 1000) / total);
        progressBar->setValue(static_cast<int>(scaled));
    });
    connect(worker, &FatxFormatWorker::succeeded, this, [this]() {
        progressBar->setValue(1000);
        stageLabel->setText("Format and read-back verification completed successfully.");
        formatSucceeded = true;
    });
    connect(worker, &FatxFormatWorker::failed, this, [this](const QString &message) {
        stageLabel->setText("Format failed: " + message);
        formatFailureMessage = message;
    });
    connect(worker, &FatxFormatWorker::succeeded, workerThread, &QThread::quit);
    connect(worker, &FatxFormatWorker::failed, workerThread, &QThread::quit);
    connect(workerThread, &QThread::finished, worker, &QObject::deleteLater);
    connect(workerThread, &QThread::finished, workerThread, &QObject::deleteLater);
    connect(workerThread, &QThread::finished, this, [this]() {
        workerThread = nullptr;
        setFormatting(false);
        if (formatSucceeded)
        {
            emit driveFormatted();
            QMessageBox::information(this, "Xbox 360 drive formatted",
                    "The Content and System Partition XTAF volumes were created and verified. Total Velocity "
                    "will now rescan devices.\n\nThis is alpha formatter output: test the spare "
                    "drive in an RGH/JTAG console before trusting it with data.");
        }
        else
        {
            QMessageBox::critical(this, "Format failed",
                    formatFailureMessage +
                    "\n\nThe disk may contain a partial XTAF layout. Keep it disconnected "
                    "from normal storage workflows until the cause is resolved. It may then be "
                    "deliberately selected and reformatted again.");
        }
        scanDisks();
    });
    workerThread->start();
}

void FatxFormatDialog::setFormatting(bool active)
{
    formatting = active;
    diskList->setEnabled(!active);
    refreshButton->setEnabled(!active);
    closeButton->setEnabled(!active);
    formatButton->setEnabled(false);
    if (!active)
        updateSelection();
}

void FatxFormatDialog::closeEvent(QCloseEvent *event)
{
    if (formatting)
    {
        QMessageBox::information(this, "Format in progress",
                "The window cannot be closed while XTAF metadata is being written and verified.");
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}
