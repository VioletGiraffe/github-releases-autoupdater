#pragma once

#include "../cpp-template-utils/compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QFile>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QString>
RESTORE_COMPILER_WARNINGS

#include <functional>
#include <vector>

#if defined _WIN32
#define UPDATE_FILE_EXTENSION QLatin1String(".exe")
#elif defined __APPLE__
#define UPDATE_FILE_EXTENSION QLatin1String(".dmg")
#elif defined __linux__
#define UPDATE_FILE_EXTENSION QLatin1String(".AppImage")
#else
#define UPDATE_FILE_EXTENSION QLatin1String(".unknown")
#endif

class CAutoUpdaterGithub final : public QObject
{
public:
	struct VersionEntry {
		QString versionString;
		QString versionChangesMarkdown;
		QString date;
		QString versionUpdateUrl;
		bool isPrerelease = false;
		QString releaseTitle;
	};

	using ChangeLog = std::vector<VersionEntry>;

	struct UpdateStatusListener {
		virtual ~UpdateStatusListener() = default;
		// If no updates are found, the changelog is empty
		virtual void onUpdateAvailable(const ChangeLog& changelog) = 0;
		// bytesTotal is -1 when the size is unknown
		virtual void onUpdateDownloadProgress(qint64 bytesReceived, qint64 bytesTotal) = 0;
		virtual void onUpdateDownloadFinished() = 0;
		virtual void onUpdateError(const QString& errorMessage) = 0;
	};

public:
	// If the string comparison functior is not supplied, case-insensitive natural sorting is used (using QCollator)
	CAutoUpdaterGithub(QString githubRepositoryName, // Name of the repo, e. g. VioletGiraffe/github-releases-autoupdater
					   QString assetName, // The release asset's name without the architecture and the extension, e. g. App for App-aarch64.AppImage
					   QString currentVersionString,
					   const std::function<bool (const QString&, const QString&)>& versionStringComparatorLessThan = {});
	~CAutoUpdaterGithub() override;

	void setUpdateStatusListener(UpdateStatusListener* listener);

	void checkForUpdates();
	void downloadAndInstallUpdate(const QString& updateUrl);
	// Deletes the partially downloaded file; the listener is not notified. No-op when no download is in progress
	void cancelDownload();

private:
	void updateCheckRequestFinished();
	void updateDownloaded();
	void onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal);
	void onNewDataDownloaded();

private:
	QFile _downloadedBinaryFile;
	const QString _repoName;
	const QString _assetName;
	const QString _currentVersionString;
	const std::function<bool (const QString&, const QString&)> _lessThanVersionStringComparator;

	UpdateStatusListener* _listener = nullptr;

	QNetworkAccessManager _networkManager;
	QPointer<QNetworkReply> _downloadReply;
};

