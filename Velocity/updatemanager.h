#ifndef UPDATEMANAGER_H
#define UPDATEMANAGER_H

#include <QList>
#include <QObject>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;
class QProgressDialog;
class QSaveFile;
class QWidget;

class UpdateManager : public QObject
{
    Q_OBJECT

public:
    explicit UpdateManager(QWidget *dialogParent, QObject *parent = nullptr);

    void scheduleAutomaticCheck();
    void checkForUpdates(bool userInitiated = false);

private:
    struct AssetInfo
    {
        QString name;
        QUrl downloadUrl;
        QString sha256;
        qint64 size = -1;

        bool canAutoInstall() const;
    };

    struct ReleaseInfo
    {
        QString tag;
        QString name;
        QString notes;
        QUrl pageUrl;
        AssetInfo windowsAsset;
    };

    static QList<int> versionParts(const QString &version);
    static int compareVersions(const QString &left, const QString &right);
    static QString powershellLiteral(QString value);
    static QString safeTag(QString tag);

    void handleReleaseReply(QNetworkReply *reply, bool userInitiated);
    void presentRelease(const ReleaseInfo &release);
    void downloadAndInstall(const ReleaseInfo &release);
    bool verifyDownload(const QString &path, const AssetInfo &asset, QString &error) const;
    bool launchWindowsInstaller(const QString &archivePath, const ReleaseInfo &release,
            QString &error);
    void showNetworkError(const QString &message, bool userInitiated);

    QWidget *dialogParent;
    QNetworkAccessManager *network;
    bool checking = false;
};

#endif // UPDATEMANAGER_H
