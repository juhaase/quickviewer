#pragma once

#include "foldercomparison.h"
#include <QDialog>

class ComparisonDialog final : public QDialog
{
    Q_OBJECT
public:
    ComparisonDialog(const ViewerProfile::Comparison &options, const QString &currentFolder, QWidget *parent);
    FolderComparison::Listing listing() const { return *m_scan.result(); }

private:
    QFutureWatcher<std::optional<FolderComparison::Listing>> m_scan;
};
