#include "thumbnailbrowser.h"
#include "pagemanager.h"
#include <QtWidgets>

namespace {
class TileDelegate final : public QStyledItemDelegate
{
public:
    TileDelegate(PageThumbnails &model, QObject *parent) : QStyledItemDelegate(parent), m_model(model) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return {184, 144 + option.fontMetrics.height()};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // Layout can query every item in a large folder. Only a painted tile
        // creates demand for pixels.
        m_model.request(index.row());
        auto background = option;
        background.showDecorationSelected = true;
        option.widget->style()->drawControl(QStyle::CE_ItemViewItem, &background, painter, option.widget);
        const auto bounds = option.rect.adjusted(6, 6, -6, -6);
        const auto h = option.fontMetrics.height();
        const auto imageArea = bounds.adjusted(0, 0, 0, -h - 4);
        const auto caption = bounds.adjusted(0, bounds.height() - h, 0, 0);
        const auto decoration = index.data(Qt::DecorationRole);
        const auto image = decoration.value<QPixmap>();
        painter->save();
        painter->setPen(option.palette.color(option.state & QStyle::State_Selected
                                                 ? QPalette::HighlightedText : QPalette::Text));
        if (image.isNull()) {
            painter->drawText(imageArea, Qt::AlignCenter, decoration.isValid() ? QStringLiteral("×") : QStringLiteral("…"));
        } else {
            QRect target(QPoint(), image.size().scaled(imageArea.size(), Qt::KeepAspectRatio).expandedTo({1, 1}));
            target.moveCenter(imageArea.center());
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(target, image);
        }
        painter->drawText(caption, Qt::AlignCenter | Qt::TextSingleLine,
                          option.fontMetrics.elidedText(index.data().toString(), Qt::ElideMiddle, caption.width()));
        painter->restore();
    }

private:
    PageThumbnails &m_model;
};
}

ThumbnailBrowser::ThumbnailBrowser(PageManager &pages, QWidget *owner)
    : QObject(owner), m_pages(pages), m_owner(owner), m_model(pages, this)
{
    connect(&m_model, &PageThumbnails::dataChanged, this, [this](const QModelIndex &first) {
        if (m_preview == first.row())
            updatePreview();
    });
    connect(&m_model, &PageThumbnails::modelReset, this, [this] {
        dismissPreview();
        if (m_dialog && m_dialog->isVisible()) {
            if (m_model.rowCount())
                QTimer::singleShot(0, this, &ThumbnailBrowser::selectCurrent);
            else
                m_dialog->reject();
        }
    });
}

void ThumbnailBrowser::createGrid()
{
    m_dialog = new QDialog(m_owner);
    m_dialog->setObjectName("thumbnailDialog");
    auto *layout = new QVBoxLayout(m_dialog);
    m_grid = new QListView(m_dialog);
    m_grid->setObjectName("thumbnailGrid");
    m_grid->setModel(&m_model);
    m_grid->setItemDelegate(new TileDelegate(m_model, m_grid));
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setMovement(QListView::Static);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_grid);
    const auto choose = [this](const QModelIndex &index) {
        if (!m_dialog->isVisible() || !index.isValid())
            return;
        const int row = index.row();
        m_dialog->accept();
        if (row != m_pages.currentPage())
            m_pages.selectPage(row);
    };
    connect(m_grid, &QListView::clicked, this, choose);
    connect(m_grid, &QListView::activated, this, choose);
    connect(m_grid->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        // Qt can scroll by copying a strip of the old viewport. Repaint
        // placeholders too, so remaining visible requests are requeued.
        m_model.cancelPending();
        m_grid->viewport()->update();
    });
    connect(m_dialog, &QDialog::finished, &m_model, &PageThumbnails::cancelPending);
    const auto available = m_owner->screen()->availableSize();
    m_dialog->resize(QSize(980, 740).boundedTo(available * 0.85));
}

void ThumbnailBrowser::selectCurrent()
{
    const auto current = m_model.index(m_pages.currentPage());
    m_grid->setCurrentIndex(current);
    m_grid->scrollTo(current, QAbstractItemView::PositionAtCenter);
}

void ThumbnailBrowser::showGrid(const QString &title)
{
    if (!m_model.rowCount())
        return;
    dismissPreview();
    if (!m_dialog)
        createGrid();
    m_dialog->setWindowTitle(title);
    m_grid->setAccessibleName(title);
    m_dialog->open();
    selectCurrent();
    m_grid->setFocus();
}

void ThumbnailBrowser::dismissPreview()
{
    if (m_preview < 0)
        return;
    m_popup->hide();
    m_preview = -1;
    m_model.cancelPending();
}

void ThumbnailBrowser::preview(int row, QPoint anchor)
{
    if (row < 0 || row >= m_model.rowCount() || (m_dialog && m_dialog->isVisible()))
        return;
    if (!m_popup) {
        m_popup = new QFrame(m_owner, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
        m_popup->setObjectName("thumbnailPreview");
        m_popup->setAttribute(Qt::WA_ShowWithoutActivating);
        m_popup->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_popup->setFrameShape(QFrame::StyledPanel);
        auto *layout = new QVBoxLayout(m_popup);
        layout->setSizeConstraint(QLayout::SetFixedSize);
        m_image = new QLabel(m_popup);
        m_image->setObjectName("thumbnailPicture");
        m_image->setFixedSize(224, 160);
        m_image->setAlignment(Qt::AlignCenter);
        m_caption = new QLabel(m_popup);
        m_caption->setFixedWidth(m_image->width());
        m_caption->setTextFormat(Qt::PlainText);
        m_caption->setAlignment(Qt::AlignCenter);
        layout->addWidget(m_image);
        layout->addWidget(m_caption);
    }
    m_preview = row;
    const auto label = QStringLiteral("%1/%2  %3").arg(row + 1).arg(m_model.rowCount())
                           .arg(m_model.index(row).data().toString());
    m_caption->setText(m_caption->fontMetrics().elidedText(label, Qt::ElideMiddle, m_caption->width()));
    updatePreview();
    m_popup->adjustSize();
    auto *screen = QGuiApplication::screenAt(anchor);
    const auto bounds = (screen ? screen : m_owner->screen())->availableGeometry();
    int x = anchor.x() - m_popup->width() / 2;
    int y = anchor.y() - m_popup->height() - 8;
    if (y < bounds.top())
        y = anchor.y() + 40;
    m_popup->move(qBound(bounds.left(), x, qMax(bounds.left(), bounds.right() + 1 - m_popup->width())),
                  qBound(bounds.top(), y, qMax(bounds.top(), bounds.bottom() + 1 - m_popup->height())));
    m_popup->show();
    m_model.request(row);
}

void ThumbnailBrowser::updatePreview()
{
    const auto decoration = m_model.index(m_preview).data(Qt::DecorationRole);
    const auto image = decoration.value<QPixmap>();
    if (image.isNull())
        m_image->setText(decoration.isValid() ? QStringLiteral("×") : QStringLiteral("…"));
    else
        m_image->setPixmap(image.scaled(m_image->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
