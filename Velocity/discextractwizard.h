#ifndef DISCEXTRACTWIZARD_H
#define DISCEXTRACTWIZARD_H

// std
#include <atomic>
#include <map>
#include <memory>
#include <vector>

// qt
#include <QWizard>
#include <QFutureWatcher>
#include <QString>
#include <QStringList>

// xbox360
#include <XboxInternals/Iso/IsoImage.h>

#include "discextractplan.h"

class QProgressDialog;
class QStatusBar;

namespace Ui
{
class DiscExtractWizard;
}

// Description: extracts one or more Xbox 360 disc images and splits their content between a
// Games folder (runs from there) and a Content folder (belongs on the console's hard drive)
class DiscExtractWizard : public QWizard
{
    Q_OBJECT

public:
    explicit DiscExtractWizard(QStatusBar *statusBar, QWidget *parent = nullptr);
    ~DiscExtractWizard();

protected:
    // Description: re-checks the current page's completeness and, on the last page, asks
    // before overwriting existing files or filling up a drive
    bool validateCurrentPage() override;

    // Description: on accept, runs the extraction (in the background, with a progress
    // dialog) instead of closing right away; the wizard closes once it has finished
    void done(int result) override;

signals:
    void extractionProgress(int permille, const QString &currentFile);

private slots:
    void onCurrentIdChanged(int id);

    void on_btnAddDisc_clicked();
    void on_btnRemoveDisc_clicked();
    void on_btnMoveUp_clicked();
    void on_btnMoveDown_clicked();
    void on_listDiscs_currentRowChanged(int row);

    void on_chkSkipSystemUpdate_toggled(bool checked);

    void on_btnBrowseGames_clicked();
    void on_btnBrowseContent_clicked();
    void on_txtGameFolder_textChanged(const QString &text);

    void onExtractionProgress(int permille, const QString &currentFile);
    void onExtractionFinished();

private:
    struct DiscInfo
    {
        QString path;
        std::shared_ptr<XboxInternals::Iso::IsoImage> iso;
        std::vector<XboxInternals::Iso::IsoEntry> entries;
        std::vector<DiscExtract::TopLevelEntry> topLevel;
        std::map<std::string, DiscExtract::Target> targets;
    };

    struct ExtractionResult
    {
        int extracted = 0;
        int total = 0;
        bool canceled = false;
        QStringList errors;
    };

    struct ProgressContext
    {
        DiscExtractWizard *wizard;
        uint64_t doneBefore;
        uint64_t total;
        QString file;
    };

    Ui::DiscExtractWizard *ui;
    QStatusBar *statusBar;

    std::vector<DiscInfo> discs;
    bool running = false;
    std::atomic<bool> cancelRequested{false};
    int lastPermille = -1;
    QProgressDialog *progressDialog = nullptr;
    QFutureWatcher<ExtractionResult> *watcher = nullptr;

    // Description: open an ISO, read its entry list and append it to the disc list; false
    // (after warning the user) if it cannot be read
    bool addDisc(const QString &path);

    // Description: refresh listDiscs from the discs vector, keeping the given row selected
    void refreshDiscList(int selectRow);

    // Description: rebuild the disc -> top-level item tree of the assign page
    void rebuildAssignTree();

    // Description: the extraction plan for the current discs and target choices
    DiscExtract::Plan currentPlan() const;

    // Description: destination root folders (empty if not chosen yet)
    QString gamesDir() const;
    QString contentDir() const;

    // Description: absolute destination path of a planned file
    QString destinationPathFor(const DiscExtract::PlannedFile &file) const;

    // Description: suggested game folder name derived from the first disc's file name
    QString suggestedGameFolder() const;

    // Description: whether a folder name is usable as a single Windows path component
    static bool isValidFolderName(const QString &name);

    // Description: whether the given page's inputs are complete and valid
    bool isPageComplete(int id) const;

    // Description: re-evaluate whether Next should be enabled for the current page
    void updateButtonStates();

    // Description: refresh the destination page (group enablement and path previews)
    void updateDestinationPage();

    // Description: refresh the summary label of the confirm page
    void updateSummary();

    // Description: destination paths of planned files that already exist on disk
    QStringList existingDestinations(const DiscExtract::Plan &plan) const;

    // Description: message describing drives with too little free space, empty if all fit
    QString insufficientSpaceMessage(const DiscExtract::Plan &plan) const;

    void startExtraction();

    // Description: extraction body that runs on a worker thread
    ExtractionResult runExtraction(std::vector<DiscExtract::PlannedFile> files,
                                   std::vector<std::shared_ptr<XboxInternals::Iso::IsoImage>> isos,
                                   QString gamesRoot, QString contentRoot);

    static void progressThunk(void *arg, uint32_t current, uint32_t size);
};

#endif // DISCEXTRACTWIZARD_H
