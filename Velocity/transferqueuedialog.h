#ifndef TRANSFERQUEUEDIALOG_H
#define TRANSFERQUEUEDIALOG_H

#include <QDialog>
#include <QPointer>

#include "transferworker.h"

class QLabel;
class QCloseEvent;
class QProgressBar;
class QPushButton;
class QThread;

class TransferQueueDialog : public QDialog
{
    Q_OBJECT

public:
    TransferQueueDialog(VelocityTransferDirection direction, FatxDrive *drive,
            const QString &localRoot, const QString &fatxRoot,
            const QList<VelocityTransferItem> &items, QWidget *parent = nullptr);
    ~TransferQueueDialog() override;

    void start();
    bool isTransferRunning() const;

signals:
    void continueQueue();
    void transferCompleted(bool changedDevice);

protected:
    void reject() override { if(!running) QDialog::reject(); }
    void closeEvent(QCloseEvent *event) override;

private slots:
    void updateProgress(int filesDone, int filesTotal, quint64 bytesDone, quint64 bytesTotal,
            double bytesPerSecond, double filesPerSecond, qint64 etaSeconds,
            bool metadataDominated);
    void handleOverwrite(const QString &source, const QString &destination, bool directory);
    void handleFinished(bool cancelled, const QString &error);
    void togglePause();
    void cancelTransfer();

private:
    static QString formatBytes(quint64 bytes);
    static QString formatEta(qint64 seconds);

    VelocityTransferDirection direction;
    QThread *thread;
    QPointer<TransferWorker> worker;
    QLabel *graph, *stats;
    class QListWidget *queue;
    QString root;
    QStringList originals;
    int skipped=0;
    double peak=0;
    QList<double> samples;
    QElapsedTimer clock;
    bool doneOk=false;
    void persist();

    QLabel *currentLabel;
    QLabel *filesLabel;
    QLabel *bytesLabel;
    QLabel *speedLabel;
    QLabel *etaLabel;
    QProgressBar *fileProgress;
    QProgressBar *overallProgress;
    QPushButton *pauseButton;
    QPushButton *cancelButton;
    bool running = false;
    bool paused = false;
};

#endif // TRANSFERQUEUEDIALOG_H
