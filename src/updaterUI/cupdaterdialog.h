#pragma once

#include "../cautoupdatergithub.h"

DISABLE_COMPILER_WARNINGS
#include <QDialog>
#include <QElapsedTimer>
RESTORE_COMPILER_WARNINGS

class QDialogButtonBox;
class QLabel;
class QProgressBar;
class QTextEdit;

class CUpdaterDialog final : public QDialog, private CAutoUpdaterGithub::UpdateStatusListener
{
public:
	explicit CUpdaterDialog(QWidget *parent,
							const QString& githubRepoName, // Name of the repo, e. g. VioletGiraffe/github-releases-autoupdater
							const QString& assetName, // See CAutoUpdaterGithub
							const QString& versionString,
							bool silentCheck = false);

	void reject() override;

private:
	void applyUpdate();
	void updateDownloadSpeed(qint64 bytesReceived);

private:
	// If no updates are found, the changelog is empty
	void onUpdateAvailable(const CAutoUpdaterGithub::ChangeLog& changelog) override;
	void onUpdateDownloadProgress(qint64 bytesReceived, qint64 bytesTotal) override;
	void onUpdateDownloadFinished() override;
	void onUpdateError(const QString& errorMessage) override;

private:
	QWidget* _searchPage;
	QWidget* _changelogPage;
	QLabel* _lblUpdateAvailable;
	QTextEdit* _changeLogViewer;
	QWidget* _downloadPanel;
	QLabel* _lblDownloadTitle;
	QProgressBar* _downloadProgressBar;
	QLabel* _lblDownloadDetails;
	QDialogButtonBox* _buttonBox;

	const bool _silent;
	bool _updateDownloadStarted = false;

	QElapsedTimer _downloadTimer;
	qint64 _speedSampleTimeMs = 0;
	qint64 _speedSampleBytes = 0;
	double _bytesPerSecond = 0.0; // 0 until the first sample

	CAutoUpdaterGithub::VersionEntry _latestRelease;
	CAutoUpdaterGithub _updater;
};

