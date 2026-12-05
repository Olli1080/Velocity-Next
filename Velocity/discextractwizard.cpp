#include "discextractwizard.h"

#include <XboxInternals/Error.h>
#include "ui_discextractwizard.h"

#include <algorithm>

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLocale>
#include <QMessageBox>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTreeWidgetItem>
#include <QtConcurrent/QtConcurrent>

#include "qthelpers.h"

using namespace XboxInternals;

using DiscExtract::Target;

namespace
{

QString formatBytes(uint64_t bytes)
{
    return QLocale().formattedDataSize(static_cast<qint64>(bytes), 2, QLocale::DataSizeTraditionalFormat);
}

// Description: nearest existing ancestor of a (possibly not yet created) folder
QString existingAncestor(const QString &path)
{
    QDir dir(path);
    while (!dir.exists() && dir.cdUp())
        ;
    return dir.absolutePath();
}

}

DiscExtractWizard::DiscExtractWizard(QStatusBar *statusBar, QWidget *parent) :
    QWizard(parent), ui(new Ui::DiscExtractWizard), statusBar(statusBar)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    ui->setupUi(this);
    QtHelpers::GenAdjustWidgetAppearanceToOS(this);

    ui->treeAssign->header()->setSectionResizeMode(0, QHeaderView::Stretch);

    watcher = new QFutureWatcher<ExtractionResult>(this);
    connect(watcher, &QFutureWatcher<ExtractionResult>::finished, this, &DiscExtractWizard::onExtractionFinished);
    connect(this, &DiscExtractWizard::extractionProgress, this, &DiscExtractWizard::onExtractionProgress,
            Qt::QueuedConnection);
    connect(this, &QWizard::currentIdChanged, this, &DiscExtractWizard::onCurrentIdChanged);

    updateButtonStates();
}

DiscExtractWizard::~DiscExtractWizard()
{
    delete progressDialog;
    delete ui;
}

// ---------------------------------------------------------------------------------------
// Page 0: discs
// ---------------------------------------------------------------------------------------

bool DiscExtractWizard::addDisc(const QString &path)
{
    QString canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty())
        canonical = path;

    for (const DiscInfo &existing : discs)
    {
        if (existing.path == canonical)
            return true;
    }

    DiscInfo disc;
    disc.path = canonical;
    disc.iso = std::make_shared<XboxInternals::Iso::IsoImage>();

    QString error;
    try
    {
        if (!disc.iso->open(path.toStdString()))
            error = tr("The file is not a valid Xbox 360 disc image.");
        else
            disc.entries = disc.iso->listEntries();
    }
    catch (const XboxInternals::Error &e)
    {
        error = QString::fromUtf8(e.what());
    }
    catch (const std::exception &e)
    {
        error = QString::fromUtf8(e.what());
    }
    catch (...)
    {
        error = tr("Unknown error while reading the disc image.");
    }

    if (error.isEmpty() && disc.entries.empty())
        error = tr("The disc image contains no files.");

    if (!error.isEmpty())
    {
        QMessageBox::warning(this, tr("Cannot read disc image"), tr("%1\n\n%2").arg(path, error));
        return false;
    }

    disc.topLevel = DiscExtract::summarizeTopLevel(disc.entries);
    for (const auto &top : disc.topLevel)
        disc.targets[top.name] = DiscExtract::classifyTopLevel(top.name, ui->chkSkipSystemUpdate->isChecked());

    discs.push_back(std::move(disc));
    return true;
}

void DiscExtractWizard::refreshDiscList(int selectRow)
{
    QSignalBlocker blocker(ui->listDiscs);
    ui->listDiscs->clear();
    for (const DiscInfo &disc : discs)
    {
        uint64_t files = 0;
        for (const auto &top : disc.topLevel)
            files += top.fileCount;

        ui->listDiscs->addItem(tr("%1  (%2, %3, %4 files)")
                                   .arg(QFileInfo(disc.path).fileName(),
                                        QString::fromStdString(disc.iso->GetXGDVersion()),
                                        formatBytes(disc.iso->info().imageSize))
                                   .arg(files));
    }
    if (selectRow >= 0 && selectRow < ui->listDiscs->count())
        ui->listDiscs->setCurrentRow(selectRow);

    ui->btnRemoveDisc->setEnabled(ui->listDiscs->currentRow() >= 0);
    ui->btnMoveUp->setEnabled(ui->listDiscs->currentRow() > 0);
    ui->btnMoveDown->setEnabled(ui->listDiscs->currentRow() >= 0 &&
                                ui->listDiscs->currentRow() < ui->listDiscs->count() - 1);
    updateButtonStates();
}

void DiscExtractWizard::on_btnAddDisc_clicked()
{
    QStringList files = QFileDialog::getOpenFileNames(this, tr("Select Disc Image(s)"), QString(),
                                                      tr("Xbox 360 disc images (*.iso);;All files (*)"));
    if (files.isEmpty())
        return;

    for (const QString &file : files)
        addDisc(file);

    refreshDiscList(static_cast<int>(discs.size()) - 1);
}

void DiscExtractWizard::on_btnRemoveDisc_clicked()
{
    int row = ui->listDiscs->currentRow();
    if (row < 0 || row >= static_cast<int>(discs.size()))
        return;

    discs.erase(discs.begin() + row);
    refreshDiscList(std::min(row, static_cast<int>(discs.size()) - 1));
}

void DiscExtractWizard::on_btnMoveUp_clicked()
{
    int row = ui->listDiscs->currentRow();
    if (row <= 0 || row >= static_cast<int>(discs.size()))
        return;

    std::swap(discs[row], discs[row - 1]);
    refreshDiscList(row - 1);
}

void DiscExtractWizard::on_btnMoveDown_clicked()
{
    int row = ui->listDiscs->currentRow();
    if (row < 0 || row + 1 >= static_cast<int>(discs.size()))
        return;

    std::swap(discs[row], discs[row + 1]);
    refreshDiscList(row + 1);
}

void DiscExtractWizard::on_listDiscs_currentRowChanged(int row)
{
    ui->btnRemoveDisc->setEnabled(row >= 0);
    ui->btnMoveUp->setEnabled(row > 0);
    ui->btnMoveDown->setEnabled(row >= 0 && row < ui->listDiscs->count() - 1);
}

// ---------------------------------------------------------------------------------------
// Page 1: assignment
// ---------------------------------------------------------------------------------------

void DiscExtractWizard::rebuildAssignTree()
{
    ui->treeAssign->clear();

    for (size_t d = 0; d < discs.size(); d++)
    {
        const DiscInfo &disc = discs[d];

        uint64_t files = 0;
        uint64_t bytes = 0;
        for (const auto &top : disc.topLevel)
        {
            files += top.fileCount;
            bytes += top.totalSize;
        }

        auto *discItem = new QTreeWidgetItem(ui->treeAssign);
        discItem->setText(0, QFileInfo(disc.path).fileName());
        discItem->setText(1, QString::number(files));
        discItem->setText(2, formatBytes(bytes));
        QFont bold = discItem->font(0);
        bold.setBold(true);
        discItem->setFont(0, bold);

        for (const auto &top : disc.topLevel)
        {
            auto *item = new QTreeWidgetItem(discItem);
            item->setText(0, QString::fromStdString(top.name) + (top.isDirectory ? "/" : ""));
            item->setText(1, QString::number(top.fileCount));
            item->setText(2, formatBytes(top.totalSize));

            auto *combo = new QComboBox(ui->treeAssign);
            combo->addItem(tr("Games"));
            combo->addItem(tr("Content"));
            combo->addItem(tr("Skip"));
            auto it = disc.targets.find(top.name);
            combo->setCurrentIndex(it == disc.targets.end() ? 0 : static_cast<int>(it->second));
            ui->treeAssign->setItemWidget(item, 3, combo);

            connect(combo, &QComboBox::currentIndexChanged, this, [this, d, name = top.name](int index) {
                if (d >= discs.size() || index < 0 || index > static_cast<int>(Target::Skip))
                    return;
                discs[d].targets[name] = static_cast<Target>(index);
                updateButtonStates();
            });
        }
    }

    ui->treeAssign->expandAll();
    ui->treeAssign->resizeColumnToContents(1);
    ui->treeAssign->resizeColumnToContents(2);
    ui->treeAssign->resizeColumnToContents(3);
}

void DiscExtractWizard::on_chkSkipSystemUpdate_toggled(bool checked)
{
    // Only "$SystemUpdate" classifies as Skip by default; flip just those entries so
    // manual choices for everything else stay untouched.
    for (DiscInfo &disc : discs)
    {
        for (auto &[name, target] : disc.targets)
        {
            if (DiscExtract::classifyTopLevel(name, true) != Target::Skip)
                continue;
            if (checked && target == Target::Games)
                target = Target::Skip;
            else if (!checked && target == Target::Skip)
                target = Target::Games;
        }
    }

    if (currentId() == 1)
        rebuildAssignTree();
    updateButtonStates();
}

// ---------------------------------------------------------------------------------------
// Page 2: destination
// ---------------------------------------------------------------------------------------

DiscExtract::Plan DiscExtractWizard::currentPlan() const
{
    std::vector<std::vector<XboxInternals::Iso::IsoEntry>> entries;
    std::vector<std::map<std::string, Target>> targets;
    for (const DiscInfo &disc : discs)
    {
        entries.push_back(disc.entries);
        targets.push_back(disc.targets);
    }
    return DiscExtract::buildPlan(entries, targets);
}

QString DiscExtractWizard::gamesDir() const
{
    QString base = ui->txtGamesBase->text().trimmed();
    QString folder = ui->txtGameFolder->text().trimmed();
    if (base.isEmpty() || !isValidFolderName(folder))
        return QString();
    return QDir(base).filePath(folder);
}

QString DiscExtractWizard::contentDir() const
{
    return ui->txtContentRoot->text().trimmed();
}

QString DiscExtractWizard::destinationPathFor(const DiscExtract::PlannedFile &file) const
{
    QString root = file.target == Target::Games ? gamesDir() : contentDir();
    return QDir(root).filePath(QString::fromStdString(file.relPath));
}

QString DiscExtractWizard::suggestedGameFolder() const
{
    if (discs.empty())
        return QString();

    QString name = QFileInfo(discs.front().path).completeBaseName();
    static const QRegularExpression discSuffix(R"(\s*[\(\[]\s*(disc|disk|cd|dvd)\s*\d+\s*[\)\]])",
                                               QRegularExpression::CaseInsensitiveOption);
    name.remove(discSuffix);
    name.remove(QRegularExpression(R"([<>:"/\\|?*\x00-\x1f])"));
    name = name.trimmed();
    while (name.endsWith('.'))
        name.chop(1);
    return name.trimmed();
}

bool DiscExtractWizard::isValidFolderName(const QString &name)
{
    QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == "." || trimmed == ".." || trimmed.endsWith('.'))
        return false;

    static const QRegularExpression invalid(R"([<>:"/\\|?*\x00-\x1f])");
    return !invalid.match(trimmed).hasMatch();
}

void DiscExtractWizard::on_btnBrowseGames_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Select Games Folder"), ui->txtGamesBase->text());
    if (dir.isEmpty())
        return;

    ui->txtGamesBase->setText(QDir::toNativeSeparators(dir));
    updateDestinationPage();
    updateButtonStates();
}

void DiscExtractWizard::on_btnBrowseContent_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Select Content Folder"), ui->txtContentRoot->text());
    if (dir.isEmpty())
        return;

    ui->txtContentRoot->setText(QDir::toNativeSeparators(dir));
    updateDestinationPage();
    updateButtonStates();
}

void DiscExtractWizard::on_txtGameFolder_textChanged(const QString &)
{
    updateDestinationPage();
    updateButtonStates();
}

void DiscExtractWizard::updateDestinationPage()
{
    DiscExtract::Plan plan = currentPlan();
    const DiscExtract::PlannedFile *firstGames = nullptr;
    const DiscExtract::PlannedFile *firstContent = nullptr;
    for (const auto &file : plan.files)
    {
        if (file.target == Target::Games && !firstGames)
            firstGames = &file;
        else if (file.target == Target::Content && !firstContent)
            firstContent = &file;
    }

    ui->groupGames->setEnabled(firstGames != nullptr);
    ui->groupContent->setEnabled(firstContent != nullptr);

    if (!firstGames)
        ui->lblGamesPreview->setText(tr("Nothing is assigned to the Games folder."));
    else if (gamesDir().isEmpty())
        ui->lblGamesPreview->setText(tr("Choose a Games folder and a valid game folder name."));
    else
        ui->lblGamesPreview->setText(tr("Example: %1").arg(QDir::toNativeSeparators(destinationPathFor(*firstGames))));

    if (!firstContent)
        ui->lblContentPreview->setText(tr("Nothing is assigned to the Content folder."));
    else if (contentDir().isEmpty())
        ui->lblContentPreview->setText(tr("Choose the console's Content folder."));
    else
        ui->lblContentPreview->setText(tr("Example: %1").arg(QDir::toNativeSeparators(destinationPathFor(*firstContent))));
}

// ---------------------------------------------------------------------------------------
// Page 3: confirmation
// ---------------------------------------------------------------------------------------

QStringList DiscExtractWizard::existingDestinations(const DiscExtract::Plan &plan) const
{
    QStringList existing;
    for (const auto &file : plan.files)
    {
        QString path = destinationPathFor(file);
        if (QFile::exists(path))
            existing << QDir::toNativeSeparators(path);
    }
    return existing;
}

QString DiscExtractWizard::insufficientSpaceMessage(const DiscExtract::Plan &plan) const
{
    // required bytes per volume (both targets may live on the same drive)
    std::map<QString, uint64_t> required;
    std::map<QString, qint64> available;

    auto add = [&](const QString &dir, uint64_t bytes) {
        if (bytes == 0 || dir.isEmpty())
            return;
        QStorageInfo storage(existingAncestor(dir));
        required[storage.rootPath()] += bytes;
        available[storage.rootPath()] = storage.bytesAvailable();
    };
    add(gamesDir(), plan.gamesBytes);
    add(contentDir(), plan.contentBytes);

    QStringList lines;
    for (const auto &[root, bytes] : required)
    {
        if (available[root] >= 0 && static_cast<uint64_t>(available[root]) < bytes)
            lines << tr("%1: %2 needed, %3 free")
                         .arg(QDir::toNativeSeparators(root), formatBytes(bytes), formatBytes(available[root]));
    }
    return lines.join('\n');
}

void DiscExtractWizard::updateSummary()
{
    DiscExtract::Plan plan = currentPlan();

    uint64_t gamesFiles = 0;
    uint64_t contentFiles = 0;
    for (const auto &file : plan.files)
        (file.target == Target::Games ? gamesFiles : contentFiles)++;

    QStringList lines;
    lines << tr("Discs: %1").arg(discs.size());
    if (gamesFiles)
        lines << tr("Games folder: %1 files (%2) to %3")
                     .arg(gamesFiles).arg(formatBytes(plan.gamesBytes), QDir::toNativeSeparators(gamesDir()));
    if (contentFiles)
        lines << tr("Content folder: %1 files (%2) to %3")
                     .arg(contentFiles).arg(formatBytes(plan.contentBytes), QDir::toNativeSeparators(contentDir()));
    if (plan.collisions)
        lines << tr("%1 file(s) exist on more than one disc; the disc further down the list is used.")
                     .arg(plan.collisions);
    if (!plan.rejected.empty())
        lines << tr("%1 entry(ies) with unsafe or non-UTF-8 paths will be ignored.").arg(plan.rejected.size());

    QString space = insufficientSpaceMessage(plan);
    if (!space.isEmpty())
        lines << QString() << tr("Warning - not enough free space:\n%1").arg(space);

    ui->lblSummary->setText(lines.join('\n'));
}

// ---------------------------------------------------------------------------------------
// Wizard plumbing
// ---------------------------------------------------------------------------------------

bool DiscExtractWizard::isPageComplete(int id) const
{
    switch (id)
    {
        case 0:
            return !discs.empty();
        case 1:
            for (const DiscInfo &disc : discs)
            {
                for (const auto &top : disc.topLevel)
                {
                    auto it = disc.targets.find(top.name);
                    if (top.fileCount > 0 && (it == disc.targets.end() || it->second != Target::Skip))
                        return true;
                }
            }
            return false;
        case 2:
        {
            DiscExtract::Plan plan = currentPlan();
            bool needsGames = false;
            bool needsContent = false;
            for (const auto &file : plan.files)
            {
                needsGames |= file.target == Target::Games;
                needsContent |= file.target == Target::Content;
            }
            if (!needsGames && !needsContent)
                return false;
            return (!needsGames || !gamesDir().isEmpty()) && (!needsContent || !contentDir().isEmpty());
        }
        default:
            return true;
    }
}

void DiscExtractWizard::updateButtonStates()
{
    if (currentId() >= 0 && currentId() <= 2)
        button(QWizard::NextButton)->setEnabled(isPageComplete(currentId()));
}

void DiscExtractWizard::onCurrentIdChanged(int id)
{
    if (id == 1)
    {
        rebuildAssignTree();
    }
    else if (id == 2)
    {
        if (ui->txtGameFolder->text().trimmed().isEmpty())
            ui->txtGameFolder->setText(suggestedGameFolder());
        updateDestinationPage();
    }
    else if (id == 3)
    {
        updateSummary();
    }

    updateButtonStates();
}

bool DiscExtractWizard::validateCurrentPage()
{
    // The pages are plain QWizardPages from the .ui, so re-check the page's condition
    // regardless of what state Next was left in.
    if (!isPageComplete(currentId()))
        return false;

    if (currentId() == 3)
    {
        DiscExtract::Plan plan = currentPlan();

        QString space = insufficientSpaceMessage(plan);
        if (!space.isEmpty())
        {
            QMessageBox::StandardButton answer = QMessageBox::question(this, tr("Not enough free space"),
                    tr("The destination drive(s) may not have enough free space:\n\n%1\n\nContinue anyway?").arg(space),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes)
                return false;
        }

        QStringList existing = existingDestinations(plan);
        if (!existing.isEmpty())
        {
            QStringList shown = existing.mid(0, 5);
            if (existing.size() > shown.size())
                shown << tr("... and %1 more").arg(existing.size() - shown.size());

            QMessageBox::StandardButton answer = QMessageBox::question(this, tr("Overwrite existing files?"),
                    tr("%1 file(s) already exist at the destination and will be replaced:\n\n%2\n\nContinue?")
                        .arg(existing.size()).arg(shown.join("\n")),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes)
                return false;
        }
    }

    return QWizard::validateCurrentPage();
}

// ---------------------------------------------------------------------------------------
// Extraction
// ---------------------------------------------------------------------------------------

void DiscExtractWizard::done(int result)
{
    if (running)
        return;

    if (result != QDialog::Accepted)
    {
        QWizard::done(result);
        return;
    }

    // QWizard::done() validates the last page (space / overwrite questions) and then closes;
    // here validation happens up front and closing waits until the extraction has finished.
    if (!validateCurrentPage())
        return;

    startExtraction();
}

void DiscExtractWizard::startExtraction()
{
    DiscExtract::Plan plan = currentPlan();
    std::vector<std::shared_ptr<XboxInternals::Iso::IsoImage>> isos;
    for (const DiscInfo &disc : discs)
        isos.push_back(disc.iso);

    running = true;
    cancelRequested = false;
    lastPermille = -1;
    setEnabled(false);

    // Deliberately parentless: the wizard is disabled while extracting, and a disabled parent
    // would disable the progress dialog (and its Cancel button) with it.
    progressDialog = new QProgressDialog(tr("Preparing..."), tr("Cancel"), 0, 1000, nullptr);
    progressDialog->setWindowTitle(tr("Extracting"));
    progressDialog->setWindowModality(Qt::ApplicationModal);
    progressDialog->setMinimumDuration(0);
    progressDialog->setAutoClose(false);
    progressDialog->setAutoReset(false);
    progressDialog->setMinimumWidth(480);
    progressDialog->setValue(0);
    connect(progressDialog, &QProgressDialog::canceled, this, [this]() {
        cancelRequested = true;
        if (statusBar)
            statusBar->showMessage(tr("Canceling after the current file..."), 10000);
    });

    QString games = gamesDir();
    QString content = contentDir();
    std::vector<DiscExtract::PlannedFile> files = plan.files;
    watcher->setFuture(QtConcurrent::run([this, files, isos, games, content]() {
        return runExtraction(files, isos, games, content);
    }));
}

void DiscExtractWizard::progressThunk(void *arg, uint32_t current, uint32_t)
{
    auto *ctx = static_cast<ProgressContext *>(arg);
    uint64_t done = ctx->doneBefore + current;
    int permille = ctx->total ? static_cast<int>(std::min<uint64_t>(done * 1000 / ctx->total, 1000)) : 1000;
    if (permille != ctx->wizard->lastPermille)
    {
        ctx->wizard->lastPermille = permille;
        emit ctx->wizard->extractionProgress(permille, ctx->file);
    }
}

DiscExtractWizard::ExtractionResult DiscExtractWizard::runExtraction(
        std::vector<DiscExtract::PlannedFile> files,
        std::vector<std::shared_ptr<XboxInternals::Iso::IsoImage>> isos,
        QString gamesRoot, QString contentRoot)
{
    ExtractionResult result;
    result.total = static_cast<int>(files.size());

    uint64_t total = 0;
    for (const auto &file : files)
        total += file.entry.size;

    ProgressContext ctx{this, 0, total, QString()};

    for (const auto &file : files)
    {
        if (cancelRequested)
        {
            result.canceled = true;
            break;
        }

        const QString &root = file.target == Target::Games ? gamesRoot : contentRoot;
        QString relPath = QString::fromStdString(file.relPath);
        ctx.file = (file.target == Target::Games ? tr("Games") : tr("Content")) + ": " + relPath;
        emit extractionProgress(ctx.total ? static_cast<int>(ctx.doneBefore * 1000 / ctx.total) : 0, ctx.file);

        // extractFile() writes <root>/<entry.path>, so hand it the target-relative path
        XboxInternals::Iso::IsoEntry entry = file.entry;
        entry.path = file.relPath;

        QString error;
        try
        {
            if (!isos[file.discIndex]->extractFile(entry, root.toStdString(), &DiscExtractWizard::progressThunk, &ctx))
                error = tr("could not be written");
        }
        catch (const XboxInternals::Error &e)
        {
            error = QString::fromUtf8(e.what());
        }
        catch (const std::exception &e)
        {
            error = QString::fromUtf8(e.what());
        }
        catch (...)
        {
            error = tr("unknown error");
        }

        if (error.isEmpty())
        {
            result.extracted++;
        }
        else
        {
            QFile::remove(QDir(root).filePath(relPath));
            result.errors << tr("%1: %2").arg(relPath, error);
        }

        ctx.doneBefore += file.entry.size;
    }

    return result;
}

void DiscExtractWizard::onExtractionProgress(int permille, const QString &currentFile)
{
    if (!progressDialog)
        return;

    progressDialog->setValue(permille);
    progressDialog->setLabelText(currentFile);
}

void DiscExtractWizard::onExtractionFinished()
{
    ExtractionResult result = watcher->result();

    running = false;
    setEnabled(true);
    if (progressDialog)
    {
        progressDialog->close();
        progressDialog->deleteLater();
        progressDialog = nullptr;
    }

    if (result.canceled)
    {
        QMessageBox::information(this, tr("Canceled"),
                                 tr("Extraction canceled after %1 of %2 file(s). Files already written were kept.")
                                     .arg(result.extracted).arg(result.total));
        return;
    }

    if (!result.errors.isEmpty())
    {
        QStringList shown = result.errors.mid(0, 10);
        if (result.errors.size() > shown.size())
            shown << tr("... and %1 more").arg(result.errors.size() - shown.size());

        QMessageBox::warning(this, tr("Extraction finished with errors"),
                             tr("%1 of %2 file(s) extracted, %3 failed:\n\n%4")
                                 .arg(result.extracted).arg(result.total).arg(result.errors.size())
                                 .arg(shown.join("\n")));
        return;
    }

    if (statusBar)
        statusBar->showMessage(tr("Extracted %1 file(s)").arg(result.extracted), 10000);
    QMessageBox::information(this, tr("Done"), tr("Extracted %1 file(s).").arg(result.extracted));

    // QWizard::done() would validate the last page again (and find the files it just wrote)
    QDialog::done(QDialog::Accepted);
}
