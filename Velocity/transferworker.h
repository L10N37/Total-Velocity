#ifndef TRANSFERWORKER_H
#define TRANSFERWORKER_H

#include <QElapsedTimer>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QWaitCondition>

#include "Fatx/FatxDrive.h"
#include "transfertypes.h"

class TransferWorker : public QObject
{
    Q_OBJECT

public:
    TransferWorker(VelocityTransferDirection direction, FatxDrive *drive,
            QString localRoot, QString fatxRoot, QList<VelocityTransferItem> items);

    void requestPause(bool paused);
    void requestCancel();
    void resolveOverwrite(VelocityOverwriteDecision decision);

public slots:
    void run();

signals:
    void itemSkipped(const QString &path);
    void currentItemChanged(const QString &path);
    void currentFileProgressChanged(quint64 bytesDone, quint64 bytesTotal);
    void progressChanged(int filesDone, int filesTotal, quint64 bytesDone, quint64 bytesTotal,
            double bytesPerSecond, double filesPerSecond, qint64 etaSeconds,
            bool metadataDominated);
    void overwriteRequested(const QString &source, const QString &destination, bool directory);
    void finished(bool cancelled, const QString &error);

private:
    enum class OverwritePolicy
    {
        Ask,
        ReplaceAll,
        SkipAll
    };

    static void backendProgress(void *context, DWORD current, DWORD total);
    void onBackendProgress(DWORD current, DWORD total);
    void waitWhilePaused();
    bool cancellationRequested();
    VelocityOverwriteDecision askOverwrite(const QString &source, const QString &destination,
            bool directory);
    bool copyLocalItemToFatx(const VelocityTransferItem &item);
    bool copyFatxItemToLocal(const VelocityTransferItem &item);
    QString fatxDestinationPath(const QString &relativePath) const;
    bool matches(FatxFileEntry *,const QString &);
    void verifyCopy(FatxFileEntry *,const QString &);
    void emitProgress(quint64 currentFileBytes = 0);

    struct ProgressSample
    {
        qint64 elapsedMs;
        quint64 bytesDone;
        int filesDone;
    };

    VelocityTransferDirection direction;
    FatxDrive *drive;
    QString localRoot;
    QString fatxRoot;
    QList<VelocityTransferItem> items;

    QMutex stateMutex;
    QWaitCondition pauseCondition;
    QWaitCondition overwriteCondition;
    bool paused = false;
    bool cancelRequested = false;
    bool overwritePending = false;
    VelocityOverwriteDecision overwriteDecision = VelocityOverwriteDecision::Skip;
    OverwritePolicy overwritePolicy = OverwritePolicy::Ask;

    QElapsedTimer timer;
    quint64 totalBytes = 0;
    quint64 completedBytes = 0;
    quint64 currentFileSize = 0;
    int totalFiles = 0;
    int completedFiles = 0;
    QQueue<ProgressSample> progressSamples;
};

#endif // TRANSFERWORKER_H
