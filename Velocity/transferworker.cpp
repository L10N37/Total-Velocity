#include <QTemporaryDir>
#include <memory>
#include <QCryptographicHash>
#include "transferworker.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>

#include <algorithm>
#include <exception>
#include <utility>

namespace
{
QString normalizedRelative(QString path)
{
    path = QDir::fromNativeSeparators(path);
    while (path.startsWith('/'))
        path.remove(0, 1);
    return path;
}
}

TransferWorker::TransferWorker(VelocityTransferDirection direction, FatxDrive *drive,
        QString localRoot, QString fatxRoot, QList<VelocityTransferItem> items) :
    direction(direction), drive(drive), localRoot(std::move(localRoot)),
    fatxRoot(std::move(fatxRoot)), items(std::move(items))
{
    for (const VelocityTransferItem &item : this->items)
    {
        if (!item.directory)
        {
            totalBytes += item.size;
            totalFiles++;
        }
    }
}

void TransferWorker::requestPause(bool value)
{
    QMutexLocker locker(&stateMutex);
    paused = value;
    if (!paused)
        pauseCondition.wakeAll();
}

void TransferWorker::requestCancel()
{
    QMutexLocker locker(&stateMutex);
    cancelRequested = true;
    paused = false;
    pauseCondition.wakeAll();
    overwriteCondition.wakeAll();
}

void TransferWorker::resolveOverwrite(VelocityOverwriteDecision decision)
{
    QMutexLocker locker(&stateMutex);
    overwriteDecision = decision;
    overwritePending = false;
    overwriteCondition.wakeAll();
}

void TransferWorker::run()
{
    QString activePath;
    timer.start();
    emitProgress();

    try
    {
        for (const VelocityTransferItem &item : items)
        {
            waitWhilePaused();
            if (cancellationRequested())
                break;

            activePath = item.relativePath;
            if (direction == VelocityTransferDirection::LocalToFatx)
                activePath = "Source: " + item.localPath + "\nDestination: " + fatxDestinationPath(item.relativePath);
            emit currentItemChanged(item.relativePath);
            currentFileSize = item.directory ? 0 : item.size;
            emit currentFileProgressChanged(0, currentFileSize);

            const bool copied = direction == VelocityTransferDirection::LocalToFatx ?
                    copyLocalItemToFatx(item) : copyFatxItemToLocal(item);

            if (!item.directory)
            {
                if (copied)
                    completedBytes += item.size;
                else {
                    totalBytes-=item.size;
                    progressSamples.clear();
                    emit itemSkipped(item.relativePath);
                }
                completedFiles++;
                emit currentFileProgressChanged(item.size, item.size);
            }
            emitProgress();
        }

        emit finished(cancellationRequested(), QString());
    }
    catch (const std::string &error)
    {
        emit finished(false, activePath + "\n" + QString::fromStdString(error));
    }
    catch (const std::exception &error)
    {
        emit finished(false, activePath + "\n" + QString::fromLocal8Bit(error.what()));
    }
}

void TransferWorker::backendProgress(void *context, DWORD current, DWORD total)
{
    static_cast<TransferWorker*>(context)->onBackendProgress(current, total);
}

void TransferWorker::onBackendProgress(DWORD current, DWORD total)
{
    waitWhilePaused();

    quint64 currentBytes = 0;
    if (total != 0)
        currentBytes = static_cast<quint64>((static_cast<long double>(currentFileSize) * current) / total);
    emit currentFileProgressChanged(currentBytes, currentFileSize);
    emitProgress(currentBytes);
}

void TransferWorker::waitWhilePaused()
{
    QMutexLocker locker(&stateMutex);
    while (paused && !cancelRequested)
        pauseCondition.wait(&stateMutex);
}

bool TransferWorker::cancellationRequested()
{
    QMutexLocker locker(&stateMutex);
    return cancelRequested;
}

VelocityOverwriteDecision TransferWorker::askOverwrite(const QString &source,
        const QString &destination, bool directory)
{
    {
        QMutexLocker locker(&stateMutex);
        if (overwritePolicy == OverwritePolicy::ReplaceAll)
            return VelocityOverwriteDecision::Replace;
        if (overwritePolicy == OverwritePolicy::SkipAll)
            return VelocityOverwriteDecision::Skip;

        overwritePending = true;
    }

    emit overwriteRequested(source, destination, directory);

    QMutexLocker locker(&stateMutex);
    while (overwritePending && !cancelRequested)
        overwriteCondition.wait(&stateMutex);

    if (cancelRequested)
        return VelocityOverwriteDecision::Cancel;

    if (overwriteDecision == VelocityOverwriteDecision::ReplaceAll)
    {
        overwritePolicy = OverwritePolicy::ReplaceAll;
        return VelocityOverwriteDecision::Replace;
    }
    if (overwriteDecision == VelocityOverwriteDecision::SkipAll)
    {
        overwritePolicy = OverwritePolicy::SkipAll;
        return VelocityOverwriteDecision::Skip;
    }
    return overwriteDecision;
}

bool TransferWorker::copyLocalItemToFatx(const VelocityTransferItem &item)
{
    const QString relative = normalizedRelative(item.relativePath);
    if (relative.isEmpty())
        return true;

    if (item.directory)
    {
        FatxFileEntry *directory = drive->CreatePath(fatxDestinationPath(relative).toStdString());
        if (!directory || !(directory->fileAttributes & FatxDirectory))
            throw std::string("Transfer: Could not create FATX directory: ") + relative.toStdString();
        return true;
    }

    std::unique_ptr<QTemporaryDir> staging;
    QString path = item.localPath;
    if (!item.rewritten.isNull()) {
        staging=std::make_unique<QTemporaryDir>();
        QFile temp(staging->filePath("descriptor"));
        if (!staging->isValid() || !temp.open(QIODevice::WriteOnly) || temp.write(item.rewritten)!=item.rewritten.size() || !temp.flush())
            throw std::string("Cannot stage updated references");
        path=temp.fileName();
        temp.close();
    }
    const QFileInfo source(path);
    const QString targetName=relative.section('/',-1);
    if (source.size()!=static_cast<qint64>(item.size))
        throw std::string("Source size changed after planning.");
    if (!source.exists() || !source.isFile())
        throw std::string("Transfer: Local source file no longer exists: ") + item.localPath.toStdString();
    if (item.size >= 0x100000000ULL)
        throw std::string("Transfer: FATX files must be smaller than 4 GiB: ") + item.localPath.toStdString();
    if (!FatxDrive::ValidFileName(targetName.toStdString()))
        throw std::string("Transfer: FATX-invalid filename: ") + targetName.toStdString();

    const int slash = relative.lastIndexOf('/');
    const QString parentRelative = slash < 0 ? QString() : relative.left(slash);
    const QString parentPath = parentRelative.isEmpty() ? fatxRoot : fatxDestinationPath(parentRelative);
    FatxFileEntry *destinationParent = drive->GetFileEntry(parentPath.toStdString());
    if (!destinationParent)
        destinationParent = drive->CreatePath(parentPath.toStdString());
    if (!destinationParent)
        throw std::string("Transfer: Could not create FATX destination path: ") + parentPath.toStdString();

    FatxFileEntry *existing = drive->GetFileEntry(
            (parentPath + "\\" + targetName).toStdString());
    if (existing)
    {
        if (existing->fileAttributes & FatxDirectory)
            throw std::string("Transfer: A directory already uses the destination filename: ") +
                    targetName.toStdString();

        if (item.resume && item.size==existing->fileSize && matches(existing,path)) return false;
        const VelocityOverwriteDecision decision = askOverwrite(item.localPath,
                parentPath + "\\" + targetName, false);
        if (decision == VelocityOverwriteDecision::Cancel)
        {
            requestCancel();
            return false;
        }
        if (decision == VelocityOverwriteDecision::Skip)
            return false;

        if (QFileInfo(path).size() != static_cast<qint64>(item.size))
            throw std::string("PC source size changed during confirmation. Please retry.");
        FatxIO destination = drive->GetFatxIO(existing);
        destination.ReplaceFile(path.toStdString(), backendProgress, this);
    }
    else
    {
        drive->InjectFile(destinationParent, targetName.toStdString(),
                path.toStdString(), backendProgress, this);
    }
    // The backend verifies written blocks and the committed directory record for
    // both new uploads and replacements. Also check the planned size here.
    auto *written = drive->GetFileEntry(fatxDestinationPath(relative).toStdString());
    if (!written || written->fileSize != item.size)
        throw std::string("FATX: Uploaded file is missing or differs from the planned size.");
    if (item.verify)
        verifyCopy(written,path);
    return true;
}

bool TransferWorker::matches(FatxFileEntry *entry,const QString &path)
{
    QFile local(path);
    if (!entry || !local.open(QIODevice::ReadOnly) || local.size()!=entry->fileSize)
        throw std::string("Cannot verify transfer or sizes differ.");
    emit currentItemChanged("Verifying SHA-256: "+path);
    QCryptographicHash pc(QCryptographicHash::Sha256), xbox(QCryptographicHash::Sha256);
    auto input=drive->GetFatxIO(entry);
    QByteArray chunk(1024*1024,Qt::Uninitialized);
    for (quint64 left=entry->fileSize; left;) {
        auto n=qMin<quint64>(left,chunk.size());
        if (local.read(chunk.data(),n)!=qint64(n)) throw std::string("Short read verifying PC file");
        pc.addData(QByteArrayView(chunk.constData(),n));
        input.ReadBytes(reinterpret_cast<BYTE*>(chunk.data()),n);
        xbox.addData(QByteArrayView(chunk.constData(),n));
        left-=n;
    }
    return pc.result()==xbox.result();
}

void TransferWorker::verifyCopy(FatxFileEntry *entry,const QString &path)
{
    if (!matches(entry,path)) throw std::string("SHA-256 verification failed.");
}

bool TransferWorker::copyFatxItemToLocal(const VelocityTransferItem &item)
{
    const QString relative = normalizedRelative(item.relativePath);
    QString destination=localRoot;
    for(const auto &component:relative.split('/')) {
        if(component.isEmpty() || component=="." || component==".." ||
            component.contains(':') || component.contains('\\') || component.endsWith('.') || component.endsWith(' '))
            throw std::string("Unsafe extraction path.");
        destination=QDir(destination).filePath(component);
        QFileInfo info(destination);
        if(info.isSymLink() || info.isJunction()) throw std::string("Destination contains a link or junction.");
    }

    if (item.directory)
    {
        if (!QDir().mkpath(destination))
            throw std::string("Transfer: Could not create local directory: ") + destination.toStdString();
        return true;
    }

    if (!item.fatxEntry)
        throw std::string("Transfer: FATX source entry is missing.");

    QDir().mkpath(QFileInfo(destination).absolutePath());
    if (QFileInfo::exists(destination))
    {
        const VelocityOverwriteDecision decision = askOverwrite(
                QString::fromStdString(item.fatxEntry->path + item.fatxEntry->name), destination, false);
        if (decision == VelocityOverwriteDecision::Cancel)
        {
            requestCancel();
            return false;
        }
        if (decision == VelocityOverwriteDecision::Skip)
            return false;
    }
    {
        // Keep the PC original until the entire file has been extracted.
        QSaveFile output(destination);
        output.setDirectWriteFallback(false);
        if (!output.open(QIODevice::WriteOnly))
            throw output.errorString().toStdString();
        FatxIO input = drive->GetFatxIO(item.fatxEntry);
        const DWORD length = item.fatxEntry->fileSize;
        QByteArray bytes(1024 * 1024, Qt::Uninitialized);
        for (DWORD done = 0; done < length; )
        {
            const DWORD n = (std::min)(length - done, static_cast<DWORD>(bytes.size()));
            input.ReadBytes(reinterpret_cast<BYTE*>(bytes.data()), n);
            if (output.write(bytes.constData(), n) != n)
                throw output.errorString().toStdString();
            done += n;
            backendProgress(this, done, length);
        }
        if (!output.commit())
            throw output.errorString().toStdString();
        if (item.verify) verifyCopy(item.fatxEntry,destination);
        return true;
    }
}

QString TransferWorker::fatxDestinationPath(const QString &relativePath) const
{
    QString path = normalizedRelative(relativePath);
    path.replace('/', '\\');
    if (path.isEmpty())
        return fatxRoot;
    return fatxRoot.endsWith('\\') ? fatxRoot + path : fatxRoot + "\\" + path;
}

void TransferWorker::emitProgress(quint64 currentFileBytes)
{
    const quint64 bytesDone = std::min(totalBytes, completedBytes + currentFileBytes);
    const qint64 elapsedMs = timer.elapsed();
    const ProgressSample current { elapsedMs, bytesDone, completedFiles };
    if (!progressSamples.isEmpty() && elapsedMs - progressSamples.back().elapsedMs > 15000)
        progressSamples.clear();
    constexpr qint64 SampleIntervalMs = 250;
    if (progressSamples.isEmpty() ||
            elapsedMs - progressSamples.back().elapsedMs >= SampleIntervalMs)
        progressSamples.enqueue(current);

    constexpr qint64 RollingWindowMs = 8000;
    const qint64 cutoff = elapsedMs - RollingWindowMs;
    while (progressSamples.size() > 2 && progressSamples.at(1).elapsedMs <= cutoff)
        progressSamples.dequeue();

    double speed = 0.0;
    double fileRate = 0.0;
    qint64 sampleDuration = 0;
    quint64 sampleBytes = 0;
    int sampleFiles = 0;
    if (!progressSamples.isEmpty() && current.elapsedMs > progressSamples.front().elapsedMs)
    {
        const ProgressSample &oldest = progressSamples.front();
        sampleDuration = std::max<qint64>(1, current.elapsedMs - oldest.elapsedMs);
        sampleBytes = current.bytesDone - oldest.bytesDone;
        sampleFiles = current.filesDone - oldest.filesDone;
        speed = static_cast<double>(sampleBytes) * 1000.0 / sampleDuration;
        fileRate = static_cast<double>(sampleFiles) * 1000.0 / sampleDuration;
    }

    const bool metadataDominated = sampleDuration >= 1500 && sampleFiles > 0 &&
            (sampleBytes < static_cast<quint64>(sampleFiles) * 64 * 1024 || speed < 128 * 1024);
    qint64 eta = -1;
    const quint64 minimumEtaBytes = std::min<quint64>(totalBytes, 1024 * 1024);
    if (!metadataDominated && sampleDuration >= 3000 && sampleBytes >= minimumEtaBytes &&
            speed >= 1024.0 && bytesDone < totalBytes)
        eta = static_cast<qint64>((totalBytes - bytesDone) / speed);

    emit progressChanged(completedFiles, totalFiles, bytesDone, totalBytes,
            speed, fileRate, eta, metadataDominated);
}

