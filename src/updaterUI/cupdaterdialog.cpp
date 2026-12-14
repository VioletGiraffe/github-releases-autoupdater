#include "cupdaterdialog.h"

DISABLE_COMPILER_WARNINGS
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStringBuilder>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextEdit>
#include <QTextFormat>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
RESTORE_COMPILER_WARNINGS

#include <cmath>

// CommonMark allows a backslash before any ASCII punctuation character
[[nodiscard]] static QString escapedForMarkdown(const QString& text)
{
	static constexpr QStringView asciiPunctuation = u"!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";

	QString escaped;
	escaped.reserve(text.size() * 2);
	for (const QChar c : text)
	{
		if (asciiPunctuation.contains(c))
			escaped += '\\';
		escaped += c;
	}

	return escaped;
}

CUpdaterDialog::CUpdaterDialog(QWidget *parent, const QString& githubRepoName, const QString& assetName, const QString& versionString, bool silentCheck) :
	QDialog(parent),
	_silent(silentCheck),
	_updater(githubRepoName, assetName, versionString)
{
	setWindowTitle(tr("Update checker"));
	setModal(true);

	QProgressBar* searchProgressBar = new QProgressBar(this);
	searchProgressBar->setMaximum(0);
	searchProgressBar->setTextVisible(false);

	_searchPage = new QWidget(this);
	QHBoxLayout* searchPageLayout = new QHBoxLayout(_searchPage);
	searchPageLayout->setContentsMargins(0, 0, 0, 0);
	searchPageLayout->addWidget(new QLabel(tr("Searching for updates..."), this));
	searchPageLayout->addWidget(searchProgressBar, 1);

	_lblUpdateAvailable = new QLabel(this);
	_changeLogViewer = new QTextEdit(this);
	_changeLogViewer->setReadOnly(true);
	_changeLogViewer->setUndoRedoEnabled(false);

	_lblDownloadTitle = new QLabel(this);
	_downloadProgressBar = new QProgressBar(this);
	_lblDownloadDetails = new QLabel(tr("Connecting..."), this);

	_downloadPanel = new QWidget(this);
	QVBoxLayout* downloadPanelLayout = new QVBoxLayout(_downloadPanel);
	downloadPanelLayout->setContentsMargins(0, 0, 0, 0);
	downloadPanelLayout->addWidget(_lblDownloadTitle);
	downloadPanelLayout->addWidget(_downloadProgressBar);
	downloadPanelLayout->addWidget(_lblDownloadDetails);
	downloadPanelLayout->addWidget(new QLabel(tr("The installer will start when the download completes."), this));
	_downloadPanel->hide();

	_buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

	_changelogPage = new QWidget(this);
	QVBoxLayout* changelogPageLayout = new QVBoxLayout(_changelogPage);
	changelogPageLayout->setContentsMargins(0, 0, 0, 0);
	changelogPageLayout->addWidget(_lblUpdateAvailable);
	changelogPageLayout->addWidget(_changeLogViewer);
	changelogPageLayout->addWidget(_downloadPanel);
	changelogPageLayout->addWidget(_buttonBox);
	_changelogPage->hide();

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(_searchPage);
	layout->addWidget(_changelogPage);

	resize(560, sizeHint().height());

	connect(_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(_buttonBox, &QDialogButtonBox::accepted, this, &CUpdaterDialog::applyUpdate);

	_updater.setUpdateStatusListener(this);
	_updater.checkForUpdates();
}

void CUpdaterDialog::applyUpdate()
{
#ifdef _WIN32
	if (_latestRelease.versionUpdateUrl.endsWith(UPDATE_FILE_EXTENSION))
	{
		setWindowTitle(tr("Downloading Update"));
		QString title = tr("Downloading %1 %2").arg(QCoreApplication::applicationName(), _latestRelease.versionString);
		if (_latestRelease.isPrerelease)
			title += ' ' + tr("(pre-release)");
		_lblDownloadTitle->setText(title);
		_downloadProgressBar->setMaximum(0);
		_downloadPanel->show();
		_buttonBox->button(QDialogButtonBox::Ok)->hide();
		_buttonBox->button(QDialogButtonBox::Cancel)->setFocus();

		_downloadTimer.start();
		_updateDownloadStarted = true;
		_updater.downloadAndInstallUpdate(_latestRelease.versionUpdateUrl);
		return;
	}
#endif

	// On Wayland, QDesktopServices::openUrl() launches only once the focus window receives an activation token: destroying this dialog first loses the launch
	// The delay spans more than one event loop pass: a caller that destroys the dialog after it closes does so before the call, not while the token is pending
	QTimer::singleShot(20, QCoreApplication::instance(), [url = _latestRelease.versionUpdateUrl, parent = QPointer{ parentWidget() }] {
		if (!QDesktopServices::openUrl(QUrl(url)))
			QMessageBox::warning(parent, tr("Download failed"), tr("Failed to open %1").arg(url));
	});
	accept();
}

void CUpdaterDialog::reject()
{
	_updater.cancelDownload();
	QDialog::reject();
}

// If no updates are found, the changelog is empty
void CUpdaterDialog::onUpdateAvailable(const CAutoUpdaterGithub::ChangeLog& changelog)
{
	if (!changelog.empty())
	{
		static constexpr auto versionTitleMarkdown = [](const CAutoUpdaterGithub::VersionEntry& release) -> QString {
			const QString title = !release.releaseTitle.isEmpty() ? release.releaseTitle : release.versionString;
			QString markdown = "**" % escapedForMarkdown(title) % "**";
			if (!release.releaseTitle.isEmpty() && release.releaseTitle != release.versionString)
				markdown += " (tag: " % escapedForMarkdown(release.versionString) % ")";

			if (release.isPrerelease)
				markdown += R"( **\[Pre-release\]**)";

			return markdown;
		};

		_searchPage->hide();
		_changelogPage->show();
		resize(width(), 330);
		QTextCursor cursor{ _changeLogViewer->document() };
		for (const auto& release : changelog)
		{
			const QString notesMarkdown = !release.versionChangesMarkdown.isEmpty() ? release.versionChangesMarkdown : QStringLiteral("*Release doesn't provide a description*");

			// Each release is its own document: an unclosed code fence in the notes cannot spill into the next release
			QTextDocument releaseDocument;
			releaseDocument.setMarkdown(versionTitleMarkdown(release) % " (" % escapedForMarkdown(release.date) % ")\n\n" % notesMarkdown);

			// Explicit formats: a new block otherwise inherits the previous one's, e. g. its list membership
			// Insertion away from the document start drops a fragment's first block format: the title's is reapplied here
			if (!cursor.atStart())
			{
				cursor.insertBlock(QTextBlockFormat{}, QTextCharFormat{}); // Empty line between releases
				cursor.insertBlock(releaseDocument.firstBlock().blockFormat(), QTextCharFormat{});
			}
			cursor.insertFragment(QTextDocumentFragment{ &releaseDocument });
		}

		// The insertions pushed the viewer's own cursor to the end, and the viewer's first show scrolls to its cursor
		_changeLogViewer->moveCursor(QTextCursor::Start);

		_latestRelease = changelog.front();

		const bool prerelease = _latestRelease.isPrerelease;
		_lblUpdateAvailable->setText(prerelease ? tr("A new pre-release version is available!") : tr("A new version is available!"));
#ifdef _WIN32
		_buttonBox->button(QDialogButtonBox::Ok)->setText(prerelease ? tr("Install pre-release") : tr("Install"));
#else
		_buttonBox->button(QDialogButtonBox::Ok)->setText(prerelease ? tr("Download pre-release") : tr("Download"));
#endif
		show();
	}
	else
	{
		accept();
		if (!_silent)
			QMessageBox::information(this, tr("No update available"), tr("You already have the latest version of the program."));
	}
}

void CUpdaterDialog::onUpdateDownloadProgress(qint64 bytesReceived, qint64 bytesTotal)
{
	const bool sizeKnown = bytesTotal > 0;
	_downloadProgressBar->setMaximum(sizeKnown ? 100 : 0);
	if (sizeKnown)
		_downloadProgressBar->setValue(static_cast<int>(bytesReceived * 100 / bytesTotal));

	updateDownloadSpeed(bytesReceived);

	const QLocale loc = locale();
	QStringList details{ sizeKnown ? tr("%1 of %2").arg(loc.formattedDataSize(bytesReceived), loc.formattedDataSize(bytesTotal)) : loc.formattedDataSize(bytesReceived) };
	if (_bytesPerSecond > 0.0)
	{
		details.push_back(loc.formattedDataSize(static_cast<qint64>(_bytesPerSecond)) + "/s");
		if (sizeKnown && bytesReceived < bytesTotal)
		{
			const auto secondsLeft = static_cast<qint64>(std::ceil(static_cast<double>(bytesTotal - bytesReceived) / _bytesPerSecond));
			details.push_back(secondsLeft < 60 ? tr("about %1 s left").arg(secondsLeft) : tr("about %1 min left").arg((secondsLeft + 59) / 60));
		}
	}
	_lblDownloadDetails->setText(details.join(" · "));
}

void CUpdaterDialog::updateDownloadSpeed(qint64 bytesReceived)
{
	const qint64 nowMs = _downloadTimer.elapsed();
	if (nowMs - _speedSampleTimeMs < 500)
		return;

	const double sampleSpeed = static_cast<double>(bytesReceived - _speedSampleBytes) * 1000.0 / static_cast<double>(nowMs - _speedSampleTimeMs);
	_bytesPerSecond = _bytesPerSecond > 0.0 ? 0.7 * _bytesPerSecond + 0.3 * sampleSpeed : sampleSpeed;
	_speedSampleTimeMs = nowMs;
	_speedSampleBytes = bytesReceived;
}

void CUpdaterDialog::onUpdateDownloadFinished()
{
	accept();
}

void CUpdaterDialog::onUpdateError(const QString& errorMessage)
{
	reject();
	if (_updateDownloadStarted)
		QMessageBox::critical(this, tr("Error installing the update"), errorMessage);
	else if (!_silent)
		QMessageBox::critical(this, tr("Error checking for updates"), errorMessage);
}
