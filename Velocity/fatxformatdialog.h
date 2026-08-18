#ifndef FATXFORMATDIALOG_H
#define FATXFORMATDIALOG_H

#include <QDialog>
#include <QString>

#include "Fatx/FatxFormatter.h"

class QLabel;
class QCloseEvent;
class QProgressBar;
class QPushButton;
class QThread;
class QTreeWidget;
class QTreeWidgetItem;

class FatxFormatWorker : public QObject
{
    Q_OBJECT

public:
    explicit FatxFormatWorker(FatxFormatCandidate candidate);

public slots:
    void run();

signals:
    void progressChanged(const QString &stage, quint64 completed, quint64 total);
    void succeeded();
    void failed(const QString &message);

private:
    static void reportProgress(void *context, const char *stage,
            std::uint64_t completed, std::uint64_t total);

    FatxFormatCandidate candidate;
};

class FatxFormatDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FatxFormatDialog(QWidget *parent = nullptr);

signals:
    void driveFormatted();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void scanDisks();
    void updateSelection();
    void beginFormat();
    void setFormatting(bool active);
    QString candidateDetails(const FatxFormatCandidate &candidate) const;
    static QString formatBytes(std::uint64_t bytes);

    QTreeWidget *diskList = nullptr;
    QLabel *detailsLabel = nullptr;
    QLabel *stageLabel = nullptr;
    QProgressBar *progressBar = nullptr;
    QPushButton *refreshButton = nullptr;
    QPushButton *formatButton = nullptr;
    QPushButton *closeButton = nullptr;
    QThread *workerThread = nullptr;
    std::vector<FatxFormatCandidate> candidates;
    bool formatting = false;
    bool formatSucceeded = false;
    QString formatFailureMessage;
};

#endif // FATXFORMATDIALOG_H
