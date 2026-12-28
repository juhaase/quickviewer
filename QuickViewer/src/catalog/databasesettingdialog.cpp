#include "databasesettingdialog.h"
#include "ui_createdb.h"
#include <QButtonGroup>
#include <QFileDialog>

DatabaseSettingDialog::DatabaseSettingDialog(QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::DatabaseSettingDialog)

{
    ui->setupUi(this);
    setAcceptDrops(true);

}

DatabaseSettingDialog::~DatabaseSettingDialog()
{
    delete ui;
}

int DatabaseSettingDialog::exec()
{
    if(!m_name.isEmpty())
        ui->nameEdit->setText(m_name);
    if(!m_path.isEmpty())
        ui->pathEdit->setText(m_path);
    if(m_editing) {
        ui->pathEdit->setEnabled(false);
        ui->selectFolderButton->setEnabled(false);
        setAcceptDrops(false);
    }
    checkAcceptable();
    return QDialog::exec();
}

void DatabaseSettingDialog::dragEnterEvent(QDragEnterEvent *e)
{
    if(e->mimeData()->hasFormat("text/uri-list"))
    {
        e->acceptProposedAction();
    }
}
void DatabaseSettingDialog::dropEvent(QDropEvent *e)
{
    if (m_editing || !e->mimeData()->hasUrls())
        return;
    const auto urls = e->mimeData()->urls();
    for (const auto &url : urls) {
        if (!url.isLocalFile())
            continue;
        const QFileInfo info(url.toLocalFile());
        if (!info.isDir() && !info.isFile())
            continue;
        ui->pathEdit->setText(QDir::toNativeSeparators(info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
        if (ui->nameEdit->text().isEmpty())
            ui->nameEdit->setText(info.isDir() ? info.fileName() : info.baseName());
        e->acceptProposedAction();
        return;
    }
}

void DatabaseSettingDialog::checkAcceptable()
{
    bool enabled = false;
    do {
        if(m_name.isEmpty())
            break;
        if(m_path.isEmpty() || !QFileInfo(m_path).isDir())
            break;
        enabled = true;
    } while(false);

    ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(enabled);
}

void DatabaseSettingDialog::onNameEdit_textChanged(QString name)
{
     setName(name);
     checkAcceptable();
}

void DatabaseSettingDialog::onSelectFolderButton_clicked()
{
    QString folder = QFileDialog::getExistingDirectory(this, tr("Please select a folder containing Images or Archives", "Caption of FolderSelectDialog urging selection of folders containing Images and Archives"));
    if(!folder.isEmpty()) {
        ui->pathEdit->setText(folder);
    }
}
