#include "updatemanager.h"

#include "windowselevation.h"

#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <algorithm>

namespace
{
constexpr qint64 AutomaticCheckIntervalSeconds = 24 * 60 * 60;
const QUrl ReleasesApi("https://api.github.com/repos/L10N37/Total-Velocity/releases?per_page=20");
const QUrl ReleasesPage("https://github.com/L10N37/Total-Velocity/releases");

QString prereleasePart(const QString &version)
{
    const int hyphen = version.indexOf('-');
    if (hyphen < 0)
        return QString();
    return version.mid(hyphen + 1).section('+', 0, 0);
}

int comparePrereleases(const QString &left, const QString &right)
{
    const QStringList leftParts = left.split('.');
    const QStringList rightParts = right.split('.');
    const int common = std::min(leftParts.size(), rightParts.size());
    for (int index = 0; index < common; index++)
    {
        bool leftNumeric = false;
        bool rightNumeric = false;
        const int leftNumber = leftParts.at(index).toInt(&leftNumeric);
        const int rightNumber = rightParts.at(index).toInt(&rightNumeric);
        if (leftNumeric && rightNumeric && leftNumber != rightNumber)
            return leftNumber < rightNumber ? -1 : 1;
        if (leftNumeric != rightNumeric)
            return leftNumeric ? -1 : 1;
        const int textComparison = QString::compare(leftParts.at(index), rightParts.at(index),
                Qt::CaseInsensitive);
        if (textComparison != 0)
            return textComparison;
    }
    if (leftParts.size() == rightParts.size())
        return 0;
    return leftParts.size() < rightParts.size() ? -1 : 1;
}

QNetworkRequest githubRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2026-03-10");
    request.setRawHeader("User-Agent", QByteArray("Total-Velocity/") + APP_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
            QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    return request;
}
}

bool UpdateManager::AssetInfo::canAutoInstall() const
{
    return downloadUrl.isValid() && downloadUrl.scheme() == "https" &&
            downloadUrl.host().compare("github.com", Qt::CaseInsensitive) == 0 &&
            downloadUrl.path().startsWith("/L10N37/Total-Velocity/releases/download/",
                    Qt::CaseInsensitive) &&
            QRegularExpression("^[0-9a-f]{64}$", QRegularExpression::CaseInsensitiveOption)
                    .match(sha256).hasMatch() && size > 0 && size <= 1024LL * 1024 * 1024;
}

UpdateManager::UpdateManager(QWidget *dialogParent, QObject *parent) :
    QObject(parent), dialogParent(dialogParent), network(new QNetworkAccessManager(this))
{
}

void UpdateManager::scheduleAutomaticCheck()
{
    QSettings settings("Exetelek", "Velocity");
    const QDateTime lastCheck = settings.value("Updates/LastSuccessfulCheckUtc").toDateTime();
    const qint64 age = lastCheck.secsTo(QDateTime::currentDateTimeUtc());
    if (lastCheck.isValid() && age >= 0 && age < AutomaticCheckIntervalSeconds)
        return;

    QTimer::singleShot(5000, this, [this]() { checkForUpdates(false); });
}

void UpdateManager::checkForUpdates(bool userInitiated)
{
    if (checking)
    {
        if (userInitiated)
            QMessageBox::information(dialogParent, "Check for Updates",
                    "Total Velocity is already checking GitHub for a new release.");
        return;
    }

    checking = true;
    QNetworkReply *reply = network->get(githubRequest(ReleasesApi));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, userInitiated]() { handleReleaseReply(reply, userInitiated); });
}

QList<int> UpdateManager::versionParts(const QString &version)
{
    const QRegularExpression expression(
            "^[vV]?(\\d+)(?:\\.(\\d+))?(?:\\.(\\d+))?(?:\\.(\\d+))?(?:[-+].*)?$");
    const QRegularExpressionMatch match = expression.match(version.trimmed());
    if (!match.hasMatch())
        return {};

    QList<int> parts;
    for (int group = 1; group <= 4; group++)
        parts << (match.captured(group).isEmpty() ? 0 : match.captured(group).toInt());
    return parts;
}

int UpdateManager::compareVersions(const QString &left, const QString &right)
{
    const QList<int> leftParts = versionParts(left);
    const QList<int> rightParts = versionParts(right);
    if (leftParts.isEmpty() || rightParts.isEmpty())
        return 0;
    for (int index = 0; index < 4; index++)
    {
        if (leftParts.at(index) != rightParts.at(index))
            return leftParts.at(index) < rightParts.at(index) ? -1 : 1;
    }

    const QString leftPrerelease = prereleasePart(left);
    const QString rightPrerelease = prereleasePart(right);
    if (leftPrerelease.isEmpty() != rightPrerelease.isEmpty())
        return leftPrerelease.isEmpty() ? 1 : -1;
    if (leftPrerelease.isEmpty())
        return 0;
    return comparePrereleases(leftPrerelease, rightPrerelease);
}

void UpdateManager::handleReleaseReply(QNetworkReply *reply, bool userInitiated)
{
    checking = false;
    const QByteArray response = reply->readAll();
    const QString networkError = reply->errorString();
    const QNetworkReply::NetworkError error = reply->error();
    reply->deleteLater();

    if (error != QNetworkReply::NoError)
    {
        showNetworkError("GitHub could not be reached: " + networkError, userInitiated);
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(response, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
    {
        showNetworkError("GitHub returned an invalid release response.", userInitiated);
        return;
    }

    QSettings settings("Exetelek", "Velocity");
    settings.setValue("Updates/LastSuccessfulCheckUtc", QDateTime::currentDateTimeUtc());

    ReleaseInfo bestRelease;
    for (const QJsonValue &value : document.array())
    {
        const QJsonObject object = value.toObject();
        if (object.value("draft").toBool())
            continue;
        const QString tag = object.value("tag_name").toString();
        if (versionParts(tag).isEmpty() || compareVersions(tag, APP_VERSION) <= 0)
            continue;
        if (!bestRelease.tag.isEmpty() && compareVersions(tag, bestRelease.tag) <= 0)
            continue;

        ReleaseInfo candidate;
        candidate.tag = tag;
        candidate.name = object.value("name").toString(tag);
        if (candidate.name.trimmed().isEmpty())
            candidate.name = tag;
        candidate.notes = object.value("body").toString();
        candidate.pageUrl = QUrl(object.value("html_url").toString());

        for (const QJsonValue &assetValue : object.value("assets").toArray())
        {
            const QJsonObject assetObject = assetValue.toObject();
            const QString assetName = assetObject.value("name").toString();
            const QString lower = assetName.toLower();
            if (!lower.endsWith(".zip") || !lower.contains("total-velocity") ||
                    !lower.contains("windows") || !lower.contains("x64"))
                continue;

            candidate.windowsAsset.name = assetName;
            candidate.windowsAsset.downloadUrl =
                    QUrl(assetObject.value("browser_download_url").toString());
            candidate.windowsAsset.size = assetObject.value("size").toInteger(-1);
            QString digest = assetObject.value("digest").toString();
            if (digest.startsWith("sha256:", Qt::CaseInsensitive))
                digest.remove(0, 7);
            candidate.windowsAsset.sha256 = digest.trimmed();
            break;
        }
        bestRelease = candidate;
    }

    if (bestRelease.tag.isEmpty())
    {
        if (userInitiated)
            QMessageBox::information(dialogParent, "Total Velocity is up to date",
                    QString("You are running Total Velocity %1. No newer GitHub release was found.")
                            .arg(APP_VERSION));
        return;
    }

    presentRelease(bestRelease);
}

void UpdateManager::presentRelease(const ReleaseInfo &release)
{
    if (QApplication::activeModalWidget())
    {
        QTimer::singleShot(30000, this, [this, release]() { presentRelease(release); });
        return;
    }

    QMessageBox box(dialogParent);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle("Total Velocity update available");
    box.setText(QString("%1 is available.").arg(release.name));
    box.setInformativeText(QString("Installed version: %1\nGitHub release: %2")
            .arg(APP_VERSION, release.tag));
    if (!release.notes.trimmed().isEmpty())
        box.setDetailedText(release.notes);

    QPushButton *install = nullptr;
#ifdef _WIN32
    if (release.windowsAsset.canAutoInstall())
        install = box.addButton("Download and Install", QMessageBox::AcceptRole);
#endif
    QPushButton *download = nullptr;
    if (release.windowsAsset.downloadUrl.isValid())
        download = box.addButton("Download ZIP", QMessageBox::ActionRole);
    QPushButton *viewRelease = box.addButton("View Release", QMessageBox::ActionRole);
    box.addButton("Later", QMessageBox::RejectRole);
    box.exec();

    if (install && box.clickedButton() == install)
        downloadAndInstall(release);
    else if (download && box.clickedButton() == download)
        QDesktopServices::openUrl(release.windowsAsset.downloadUrl);
    else if (box.clickedButton() == viewRelease)
        QDesktopServices::openUrl(release.pageUrl.isValid() ? release.pageUrl : ReleasesPage);
}

void UpdateManager::downloadAndInstall(const ReleaseInfo &release)
{
    if (!release.windowsAsset.canAutoInstall())
    {
        QMessageBox::warning(dialogParent, "Update cannot be installed automatically",
                "The Windows release ZIP is missing its GitHub SHA-256 digest. "
                "Total Velocity will not automatically install an unverified download.");
        QDesktopServices::openUrl(release.pageUrl.isValid() ? release.pageUrl : ReleasesPage);
        return;
    }

    const QString archivePath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QString("Total-Velocity-%1-windows-x64.zip").arg(safeTag(release.tag)));
    auto *output = new QSaveFile(archivePath, this);
    if (!output->open(QIODevice::WriteOnly))
    {
        QMessageBox::critical(dialogParent, "Update download failed",
                "Could not create the temporary update file:\n" + archivePath);
        output->deleteLater();
        return;
    }

    QNetworkRequest request = githubRequest(release.windowsAsset.downloadUrl);
    request.setTransferTimeout(60000);
    QNetworkReply *reply = network->get(request);
    auto *progress = new QProgressDialog("Downloading " + release.windowsAsset.name,
            "Cancel", 0, 1000, dialogParent);
    progress->setWindowTitle("Downloading Total Velocity update");
    progress->setWindowModality(Qt::ApplicationModal);
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    progress->show();

    auto *writeFailed = new bool(false);
    connect(reply, &QNetworkReply::readyRead, this, [reply, output, writeFailed]() {
        const QByteArray data = reply->readAll();
        if (output->write(data) != data.size())
        {
            *writeFailed = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, progress,
            [progress](qint64 received, qint64 total) {
        if (total <= 0)
        {
            progress->setRange(0, 0);
            return;
        }
        progress->setRange(0, 1000);
        progress->setValue(static_cast<int>((static_cast<long double>(received) * 1000) / total));
    });
    connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, output, progress, writeFailed, archivePath, release]() {
        if (reply->error() == QNetworkReply::NoError && !*writeFailed)
        {
            const QByteArray remaining = reply->readAll();
            if (output->write(remaining) != remaining.size())
                *writeFailed = true;
        }
        const bool cancelled = reply->error() == QNetworkReply::OperationCanceledError &&
                !*writeFailed;
        const QString errorText = reply->errorString();
        const bool networkFailed = reply->error() != QNetworkReply::NoError;
        progress->close();
        progress->deleteLater();
        reply->deleteLater();

        if (*writeFailed || networkFailed)
        {
            output->cancelWriting();
            output->deleteLater();
            if (!cancelled)
                QMessageBox::critical(dialogParent, "Update download failed",
                        *writeFailed ? "The update could not be written to disk." : errorText);
            delete writeFailed;
            return;
        }

        if (!output->commit())
        {
            QMessageBox::critical(dialogParent, "Update download failed",
                    "The completed update could not be saved.");
            output->deleteLater();
            delete writeFailed;
            return;
        }
        output->deleteLater();
        delete writeFailed;

        QString verificationError;
        if (!verifyDownload(archivePath, release.windowsAsset, verificationError))
        {
            QFile::remove(archivePath);
            QMessageBox::critical(dialogParent, "Update verification failed", verificationError);
            return;
        }

        QString installerError;
        if (!launchWindowsInstaller(archivePath, release, installerError))
        {
            QMessageBox::critical(dialogParent, "Could not start updater", installerError);
            return;
        }
        QCoreApplication::quit();
    });
}

bool UpdateManager::verifyDownload(const QString &path, const AssetInfo &asset, QString &error) const
{
    const QFileInfo info(path);
    if (!info.exists() || info.size() != asset.size)
    {
        error = QString("The downloaded ZIP size does not match GitHub.\n\nExpected: %1 bytes\nReceived: %2 bytes")
                .arg(asset.size).arg(info.exists() ? info.size() : 0);
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = "The downloaded ZIP could not be opened for SHA-256 verification.";
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd())
        hash.addData(file.read(4 * 1024 * 1024));
    if (file.error() != QFile::NoError)
    {
        error = "The downloaded ZIP could not be completely read for SHA-256 verification.";
        return false;
    }
    const QString actual = QString::fromLatin1(hash.result().toHex());
    if (actual.compare(asset.sha256, Qt::CaseInsensitive) != 0)
    {
        error = QString("The downloaded ZIP failed GitHub SHA-256 verification.\n\nExpected: %1\nReceived: %2")
                .arg(asset.sha256, actual);
        return false;
    }
    return true;
}

QString UpdateManager::powershellLiteral(QString value)
{
    value.replace('\'', "''");
    return "'" + value + "'";
}

QString UpdateManager::safeTag(QString tag)
{
    tag.replace(QRegularExpression("[^A-Za-z0-9._-]"), "_");
    return tag;
}

bool UpdateManager::launchWindowsInstaller(const QString &archivePath,
        const ReleaseInfo &release, QString &error)
{
#ifdef _WIN32
    const QString installDirectory = QCoreApplication::applicationDirPath();
    const QString executable = QCoreApplication::applicationFilePath();
    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString scriptPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath("Total-Velocity-Updater-" + token + ".ps1");
    const QString stageName = "Total-Velocity-Stage-" + token;

    const QString scriptText = QString(
        "$ErrorActionPreference = 'Stop'\r\n"
        "$archive = %1\r\n"
        "$target = %2\r\n"
        "$executable = %3\r\n"
        "$stage = Join-Path $env:TEMP %4\r\n"
        "try {\r\n"
        "    $running = Get-Process -Id %5 -ErrorAction SilentlyContinue\r\n"
        "    if ($running -and -not $running.WaitForExit(300000)) {\r\n"
        "        throw 'Total Velocity did not close within five minutes.'\r\n"
        "    }\r\n"
        "    New-Item -ItemType Directory -Force -Path $stage | Out-Null\r\n"
        "    Expand-Archive -LiteralPath $archive -DestinationPath $stage -Force\r\n"
        "    $source = $stage\r\n"
        "    if (-not (Test-Path (Join-Path $source 'Total-Velocity.exe'))) {\r\n"
        "        $found = Get-ChildItem $stage -Recurse -File -Filter 'Total-Velocity.exe' | Select-Object -First 1\r\n"
        "        if (-not $found) { throw 'The release ZIP does not contain Total-Velocity.exe.' }\r\n"
        "        $source = $found.DirectoryName\r\n"
        "    }\r\n"
        "    Get-ChildItem $source -Recurse -Force | ForEach-Object {\r\n"
        "        $relative = $_.FullName.Substring($source.Length).TrimStart([IO.Path]::DirectorySeparatorChar)\r\n"
        "        $destination = Join-Path $target $relative\r\n"
        "        if ($_.PSIsContainer) {\r\n"
        "            New-Item -ItemType Directory -Force -Path $destination | Out-Null\r\n"
        "        } else {\r\n"
        "            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null\r\n"
        "            Copy-Item -LiteralPath $_.FullName -Destination $destination -Force\r\n"
        "        }\r\n"
        "    }\r\n"
        "    Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue\r\n"
        "    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue\r\n"
        "    Start-Process -FilePath $executable -Verb RunAs\r\n"
        "} catch {\r\n"
        "    Add-Type -AssemblyName PresentationFramework\r\n"
        "    [System.Windows.MessageBox]::Show($_.Exception.Message, 'Total Velocity update failed', 'OK', 'Error') | Out-Null\r\n"
        "}\r\n"
        "Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue\r\n")
        .arg(powershellLiteral(archivePath), powershellLiteral(installDirectory),
             powershellLiteral(executable), powershellLiteral(stageName))
        .arg(QCoreApplication::applicationPid());

    const QByteArray scriptBytes = scriptText.toUtf8();
    QFile script(scriptPath);
    if (!script.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
            script.write(scriptBytes) != scriptBytes.size())
    {
        script.close();
        QFile::remove(scriptPath);
        error = "Could not create the verified update installation script.";
        return false;
    }
    script.close();

    const QStringList arguments = {
        "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", scriptPath
    };
    if (!WindowsElevation::startElevated("powershell.exe", arguments))
    {
        QFile::remove(scriptPath);
        error = QString("Windows did not start the update installer for %1. The verified ZIP remains at:\n%2")
                .arg(release.tag, archivePath);
        return false;
    }
    return true;
#else
    Q_UNUSED(archivePath)
    Q_UNUSED(release)
    error = "Automatic installation is currently available only on Windows.";
    return false;
#endif
}

void UpdateManager::showNetworkError(const QString &message, bool userInitiated)
{
    if (userInitiated)
        QMessageBox::warning(dialogParent, "Update check failed", message +
                "\n\nYou can still download releases directly from GitHub.");
}
