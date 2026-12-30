#include "imageformats.h"
#include <QtWidgets>

#include "ui_folderwindow.h"

#include "folderwindow.h"
#include "models/volumemanager.h"
#include "models/qvapplication.h"

FolderWindow::FolderWindow(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::FolderWindow)
    , m_sortModeMenu(nullptr)
    , m_itemContextMenu(nullptr)
    , m_itemModel(this)
    , m_itemDelegate(this, this)
{
    ui->setupUi(this);

#ifdef Q_OS_MACOS
    ui->menuBar->setNativeMenuBar(false);
#endif

    ui->folderView->installEventFilter(this);

    // folderView
    ui->folderView->setModel(&m_itemModel);
    ui->folderView->setItemDelegate(&m_itemDelegate);

    // This pane can browse a different directory from the open book.
    m_reloadTimer.setSingleShot(true);
    connect(&m_folderWatcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &path) {
        if (path == m_currentPath)
            m_reloadTimer.start(100);
    });
    connect(&m_reloadTimer, &QTimer::timeout, this, &FolderWindow::onReloadButton_clicked);

    resetSortMode();

    // menus
    ui->menuBar->removeAction(ui->menuSort->menuAction());
    m_sortModeMenu = ui->menuSort;
    ui->menuBar->removeAction(ui->menuItemContext->menuAction());
    m_itemContextMenu = ui->menuItemContext;
}

FolderWindow::~FolderWindow()
{
    if(m_sortModeMenu)
        delete m_sortModeMenu;
    if(m_itemContextMenu)
        delete m_itemContextMenu;
    delete ui;
}

void FolderWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        resetSortMode();
        resetPathLabel(width());
        ui->folderView->header()->viewport()->update();
        reset();
    }
}

void FolderWindow::setAsToplevelWindow()
{
    ui->menuBar->setVisible(true);
    ui->folderView->header()->setVisible(true);
    QRect rect = geometry();
    ui->folderView->setColumnWidth(0, rect.width()-150);
    ui->folderView->setColumnWidth(1, 150);
    m_itemModel.setColumns(2);
}

void FolderWindow::setAsInnerWidget()
{
    ui->menuBar->setVisible(false);
    ui->folderView->header()->setVisible(false);
    m_itemModel.setColumns(1);
}


bool FolderWindow::eventFilter(QObject *obj, QEvent *event)
{
//    qDebug() << obj << event << event->type();
//    QMouseEvent *mouseEvent = NULL;
    QContextMenuEvent *contextEvent = nullptr;
    switch (event->type()) {
    default:
        break;
    case QEvent::ContextMenu:
        contextEvent = dynamic_cast<QContextMenuEvent*>(event);
        QPoint inner = ui->folderView->mapFromGlobal(QCursor::pos());
        m_contextIndex = ui->folderView->indexAt(inner);
        m_itemContextMenu->exec(QCursor::pos());
        return true;
    }
    return QObject::eventFilter(obj, event);
}


void FolderWindow::onActionSetAsHomeFolder_triggered()
{
    const auto path = itemPath(m_contextIndex);
    if (!path.isEmpty())
        qApp->profile().folder.home = path;
}


void FolderWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if(e->mimeData()->hasFormat("text/uri-list"))
    {
        e->acceptProposedAction();
    }
}

void FolderWindow::dropEvent(QDropEvent *e)
{
    if(!e->mimeData()->hasUrls())
        return;
    QList<QUrl> urlList = e->mimeData()->urls();
    for (int i = 0; i < urlList.size(); i++) {
        QUrl url = urlList[i];
        QFileInfo info(url.toLocalFile());
        if(info.isDir() || info.isFile()) {
            setFolderPath(info.absoluteFilePath(), false);
            break;
        }
    }
}

void FolderWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (!isWindow())
        qApp->profile().folder.width = event->size().width();
    resetPathLabel(event->size().width());

}

static bool filenameLessThan(const QvFolderItem& lhs, const QvFolderItem& rhs)
{
    if(lhs.type != rhs.type)
        return lhs.type < rhs.type;
    return IFileLoader::caseInsensitiveLessThan(lhs.name, rhs.name);
}

static bool updatedAtLessThan(const QvFolderItem& lhs, const QvFolderItem& rhs)
{
    if(lhs.type != rhs.type)
        return lhs.type < rhs.type;
    return lhs.updated_at < rhs.updated_at;
}

//IFileLoader::caseInsensitiveLessThan

void FolderWindow::setFolderPath(QString path, bool showParent)
{
    const auto previous = m_currentPath;
    const auto selected = itemPath(ui->folderView->currentIndex());
    const int scroll = ui->folderView->verticalScrollBar()->value();
    QList<QvFolderItem> volumes;
#ifdef Q_OS_WIN
    if(path.isEmpty()) {
        m_currentPath.clear();
        for (const auto &drive : QDir::drives())
            volumes << QvFolderItem(drive.absoluteFilePath(), QvFolderItem::Dir, drive.lastModified());
    } else
#else
    if(path.isEmpty()) {
        path = "/";
    }
#endif
    {
        QFileInfo fileinfo(path);
        if(!fileinfo.exists())
            return;

        QDir dir;
        if(fileinfo.isDir()) {
            dir.setPath(QDir::toNativeSeparators(showParent ? fileinfo.canonicalPath() : path));
        } else {
            dir.setPath(QDir::toNativeSeparators(fileinfo.dir().path()));
        }

        m_currentPath = dir.path();
        resetPathLabel(width());

        {
            QStringList subfolders = dir.entryList(QDir::NoDotAndDotDot | QDir::Dirs, QDir::Unsorted);
            foreach(const QString& sf, subfolders) {
                QFileInfo fi(dir.absoluteFilePath(sf));
                volumes << QvFolderItem(sf, QvFolderItem::Dir, fi.lastModified());
            }
        }

        {
            QStringList archives;
            foreach(const QString name, dir.entryList(QDir::NoDotAndDotDot | QDir::Files, QDir::Unsorted)) {
                if(!IFileLoader::isArchiveFile(name) && !ImageFormats::isImage(name))
                    continue;
                archives << name;
            }
            foreach(const QString& ar, archives) {
                QFileInfo fi(dir.absoluteFilePath(ar));
                volumes << QvFolderItem(ar, QvFolderItem::Archive, fi.lastModified());
            }
        }
        qvEnums::FolderViewSort sortmode = qApp->profile().folder.order;
        if(sortmode == qvEnums::OrderByName) {
            std::sort(volumes.begin(), volumes.end(), filenameLessThan);
        } else {
            typedef std::reverse_iterator<QList<QvFolderItem>::iterator> reverse_iterator;
            std::sort(reverse_iterator(volumes.end()), reverse_iterator(volumes.begin()), updatedAtLessThan);
        }
    }

    if(volumes.empty()) {
        volumes << QvFolderItem({}, QvFolderItem::NoItems, QDateTime());
    }
    m_reloadTimer.stop();
    const auto watched = m_folderWatcher.directories();
    if (!watched.contains(m_currentPath)) {
        if (!watched.isEmpty())
            m_folderWatcher.removePaths(watched);
        if (!m_currentPath.isEmpty())
            m_folderWatcher.addPath(m_currentPath);
    }
    const QSignalBlocker blocker(ui->folderView);
    m_itemModel.setVolumes(std::move(volumes));
    if (showParent) {
        onPageManager_volumeChanged(path);
    } else if (previous == m_currentPath) {
        if (!selected.isEmpty())
            onPageManager_volumeChanged(selected);
        ui->folderView->verticalScrollBar()->setValue(scroll);
    }
}

void FolderWindow::reset()
{
    ui->folderView->viewport()->update();
}

void FolderWindow::resetSortMode()
{
    qvEnums::FolderViewSort sortMode = qApp->profile().folder.order;
    ui->actionOrderByName->setChecked(sortMode == qvEnums::OrderByName);
    ui->actionOrderByUpdatedAt->setChecked(sortMode == qvEnums::OrderByUpdatedAt);
    ui->sortModeButton->setText(sortMode == qvEnums::OrderByName
                                ? ui->actionOrderByName->text()
                                : ui->actionOrderByUpdatedAt->text());
}

void FolderWindow::resetPathLabel(int )
{
//    QFontMetrics fontMetrics(ui->pathLabel->font());
//    QString pathLabelTxt = fontMetrics.elidedText(
//                QDir::toNativeSeparators(m_currentPath), Qt::ElideMiddle, maxWidth-10);
//    ui->pathLabel->setText(pathLabelTxt);
    ui->pathLabel->setText(m_currentPath);
}

QString FolderWindow::itemPath(const QModelIndex &index)
{
    const auto &items = m_itemModel.volumes();
    if (index.model() != &m_itemModel || index.row() < 0 || index.row() >= items.size())
        return {};
    const auto &item = items.at(index.row());
    return item.type == QvFolderItem::NoItems ? QString() : QDir(m_currentPath).absoluteFilePath(item.name);
}

const static QKeySequence seqReturn("Return");
const static QKeySequence seqEnter("Num+Enter");
const static QKeySequence seqBackspace("Backspace");

void FolderWindow::keyPressEvent(QKeyEvent *event)
{
    QKeySequence seq(event->key() | event->modifiers());
    qDebug() << seq;
    if(seq == seqReturn || seq == seqEnter) {
        on_currentItem_triggered();
        return;
    }
    if(seq == seqBackspace) {
        if(m_historyPrev.empty())
            onParentButton_clicked();
        else
            onPrevButton_clicked();
        return;
    }
}

void FolderWindow::mousePressEvent(QMouseEvent *event)
{
    // 5 buttons mouse forward for browsers
    if(event->button() == Qt::ForwardButton) {
        onNextButton_clicked();
        return;
    }
    // 5 buttons mouse back for browsers
    if(event->button() == Qt::BackButton) {
        onPrevButton_clicked();
        return;
    }
}

void FolderWindow::onHomeButton_clicked()
{
    if(m_historyPrev.contains(m_currentPath))
        m_historyPrev.removeOne(m_currentPath);
    m_historyPrev << m_currentPath;
    setFolderPath(qApp->profile().folder.home);
    emit openVolume(qApp->profile().folder.home);
}

void FolderWindow::onPrevButton_clicked()
{
    if(m_historyPrev.empty())
        return;
    if(m_historyNext.contains(m_currentPath))
        m_historyNext.removeOne(m_currentPath);
    m_historyNext << m_currentPath;
    QString path = m_historyPrev.takeLast();

    setFolderPath(path, false);
    emit openVolume(path);
}

void FolderWindow::onNextButton_clicked()
{
    if(m_historyNext.empty())
        return;
    if(m_historyPrev.contains(m_currentPath))
        m_historyPrev.removeOne(m_currentPath);
    m_historyPrev << m_currentPath;
    QString path = m_historyNext.takeLast();
    setFolderPath(path, false);
    emit openVolume(path);
}

void FolderWindow::onParentButton_clicked()
{
    if(m_currentPath.isEmpty())
        return;
    QFileInfo info(m_currentPath);
    setFolderPath(m_currentPath == info.canonicalPath() ? "" : info.canonicalPath(), false);
    emit openVolume(info.canonicalPath());
}

void FolderWindow::onReloadButton_clicked()
{
    if(m_currentPath.isEmpty())
        return;
    if (QDir(m_currentPath).exists())
        setFolderPath(m_currentPath, false);
    else
        setFolderPath(QFileInfo(m_currentPath).absolutePath(), false);
}

void FolderWindow::onPageManager_volumeChanged(QString path)
{
    QFileInfo info(QDir::toNativeSeparators(path));
    if(!info.exists() || m_currentPath != info.canonicalPath())
        return;
    selectFile(QDir(m_currentPath).filePath(info.fileName()));
}

void FolderWindow::selectFile(const QString &path)
{
    // Do not navigate an independently browsed pane or reopen the image.
    const QFileInfo file(path);
    if (path.isEmpty() || file.absolutePath() != m_currentPath)
        return;
    const auto index = m_itemModel.indexForName(file.fileName());
    if (!index.isValid() || ui->folderView->currentIndex() == index)
        return;
    const QSignalBlocker blocker(ui->folderView);
    ui->folderView->setCurrentIndex(index);
    ui->folderView->scrollTo(index, QAbstractItemView::EnsureVisible);
}

void FolderWindow::on_itemSingleClicked(const QModelIndex &index)
{
    const auto subpath = itemPath(index);
    if (subpath.isEmpty())
        return;
    emit openVolume(subpath);
}

void FolderWindow::on_itemDoubleClicked(const QModelIndex &index)
{
    const auto subpath = itemPath(index);
    if (subpath.isEmpty())
        return;
    emit openVolume(subpath);

    if(m_historyPrev.contains(m_currentPath))
        m_historyPrev.removeOne(m_currentPath);
    m_historyPrev << m_currentPath;
    setFolderPath(subpath, false);
}

void FolderWindow::on_currentItem_triggered()
{
    on_itemDoubleClicked(ui->folderView->currentIndex());
}

void FolderWindow::onSortModeButton_clicked()
{
    QWidget* widget = ui->sortModeButton;

    QPoint p = widget->mapToGlobal(QPoint(0, widget->height()));
    m_sortModeMenu->exec(p);
}

void FolderWindow::onActionOrderByName_triggered()
{
    qApp->profile().folder.order = qvEnums::OrderByName;
    resetSortMode();
    onReloadButton_clicked();
}

void FolderWindow::onActionOrderByUpdatedAt_triggered()
{
    qApp->profile().folder.order = qvEnums::OrderByUpdatedAt;
    resetSortMode();
    onReloadButton_clicked();
}

void FolderWindow::closeEvent(QCloseEvent *e)
{
    QWidget::closeEvent(e);
    emit closed();
}
