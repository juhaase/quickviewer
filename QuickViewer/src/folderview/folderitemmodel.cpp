#include "folderitemmodel.h"


FolderItemModel::FolderItemModel(QObject *parent)
    : QAbstractItemModel(parent)
    , m_columns(1)
{

}

QVariant FolderItemModel::headerData(int section, Qt::Orientation , int role) const
{
    switch(role) {
    case Qt::DisplayRole:
        switch(section) {
        case 0: return tr("Name", "Title of the column in the folder list when displaying as an independent Window in Folder Window");
        case 1: return tr("UpDate", "Title of the column in the folder list when displaying as an independent Window in Folder Window");
        }
        break;
//    case Qt::SizeHintRole:
//        switch(section) {
//        case 0: return QSize(300, 20);
//        case 1: return QSize(300, 20);
//        }
//        break;
    }
    return QVariant();
}

QVariant FolderItemModel::data(const QModelIndex &index, int role) const
{
    int row = index.row();
    int column = index.column();
    if (index.model() != this || !hasIndex(row, column))
        return {};
    const auto &fi = m_volumes.at(row);
    switch(role) {
    case Qt::DisplayRole:
        switch(column) {
        case 0:
            if (fi.type == QvFolderItem::NoItems)
                return QCoreApplication::translate("FolderWindow", "No folders or archives found",
                                                   "Display when there is no display item in Folder Window");
            return fi.name;
        case 1: return fi.updated_at;
        }
    case Qt::DecorationRole:
        if(column == 0 && fi.type == QvFolderItem::Dir) {
            QIcon icon(":/icons/24/checkbox_off_icon_24");
            return icon;
        }
        return QVariant();
//    case Qt::SizeHintRole:
//        if(qApp->profile().catalog.iconLongText)
//            return m_catalogViewMode == qvEnums::List ? QSize(300, 100) :
//                   m_catalogViewMode == qvEnums::Icon ? QSize(150, 170) : QSize(100, 100);
//        else
//            return m_catalogViewMode == qvEnums::List ? QSize(200, 100) :
//                   m_catalogViewMode == qvEnums::Icon ? QSize(150, 120) : QSize(100, 100);
    }
    return QVariant();

}

int FolderItemModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_volumes.size();
}

int FolderItemModel::columnCount(const QModelIndex &) const
{
    return m_columns;
}

QModelIndex FolderItemModel::index(int row, int column, const QModelIndex &parent) const
{
    return hasIndex(row, column, parent) ? createIndex(row, column) : QModelIndex();
}

QModelIndex FolderItemModel::parent(const QModelIndex &) const {return QModelIndex();}

void FolderItemModel::setVolumes(QList<QvFolderItem> volumes)
{
    beginResetModel();
    m_volumes = std::move(volumes);
    m_rows.clear();
    endResetModel();
}

QModelIndex FolderItemModel::indexForName(const QString &name)
{
    // Build the lookup once per listing, only if a visible pane follows a file.
    if (m_rows.isEmpty()) {
        m_rows.reserve(m_volumes.size());
        for (int row = 0; row < m_volumes.size(); ++row)
            m_rows.insert(m_volumes.at(row).name, row);
    }
    return index(m_rows.value(name, -1), 0);
}

