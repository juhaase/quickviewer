#include "imageformats.h"
#include "fileassocdialog.h"
#include "ui_fileassocdialog.h"
#include <windows.h>
#include <shobjidl.h>

#define APPLICATION_ID                    "QuickViewer"
#define REGKEYFORMAT_ASSOCFILE          APPLICATION_ID ".AssocFile.%1"

#ifdef EXECUTE_ON_UAC
#  define REGKEY_SOFTWARE               "HKEY_LOCAL_MACHINE\\SOFTWARE"
#else
#  define REGKEY_SOFTWARE               "HKEY_CURRENT_USER\\Software"
#endif
#define REGKEY_CLASSES                  REGKEY_SOFTWARE "\\Classes"
#define REGKEY_REGISTEREDAPPLICATIONS   REGKEY_SOFTWARE "\\RegisteredApplications"
#define REGKEY_APPLICATION              REGKEY_SOFTWARE "\\" APPLICATION_ID

#if QT_VERSION_MAJOR >= 5
#  ifdef WIN64
QSettings::Format FileAssocDialog::RegFormat = QSettings::Registry64Format;
#  else
QSettings::Format FileAssocDialog::RegFormat = QSettings::Registry32Format;
#  endif
#else
QSettings::Format FileAssocDialog::RegFormat = QSettings::NativeFormat;
#endif

FileAssocDialog::FileAssocDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::FileAssocDialog)
{
    ui->setupUi(this);

    m_assocOfActions["Jpeg"] = ui->checkBoxJpeg;
    m_assocs["Jpeg"] = AssocInfo{"Jpeg", tr("JPEG Image", "description of File format on Explorer(.jpeg)"), "qv_jpeg.ico", {".jpg",".jpeg"}};

    const auto &formats = ImageFormats::extensions();
    auto addOptionalImage = [&](const QString &name, const QString &description, QCheckBox *box) {
        const auto extension = name.toLower();
        m_assocOfActions[name] = box;
        m_assocs[name] = AssocInfo{name, description, "qv_jpeg.ico", {"." + extension}};
    };
    addOptionalImage("Jxl", tr("JPEG XL Image"), ui->checkBoxJxl);
    addOptionalImage("Avif", tr("AVIF Image"), ui->checkBoxAvif);
    addOptionalImage("Heic", tr("HEIC Image"), ui->checkBoxHeic);
    addOptionalImage("Heif", tr("HEIF Image"), ui->checkBoxHeif);

    m_assocOfActions["Png"] = ui->checkBoxPng;
    m_assocs["Png"] = AssocInfo{"Png", tr("PNG File", "description of File format on Explorer(.png)"), "qv_png.ico", {".png"}};

    m_assocOfActions["Tga"] = ui->checkBoxTga;
    m_assocs["Tga"] = AssocInfo{"Tga", tr("Truevision Graphics Adapter Format Image", "description of File format on Explorer(.tga)"), "qv_tga.ico", {".tga"}};

    m_assocOfActions["Apng"] = ui->checkBoxApng;
    m_assocs["Apng"] = AssocInfo{"Apng", tr("Animated PNG File", "description of File format on Explorer(.apng)"), "qv_apng.ico", {".apng"}};

    m_assocOfActions["Bitmap"] = ui->checkBoxBmp;
    m_assocs["Bitmap"] = AssocInfo{"Bitmap", tr("Bitmap File", "description of File format on Explorer(.bmp)"), "qv_bmp.ico", {".bmp"}};

    m_assocOfActions["Dds"] = ui->checkBoxDds;
    m_assocs["Dds"] = AssocInfo{"Dds", tr("DirectDraw Surface Image", "description of File format on Explorer(.dds)"), "qv_dds.ico", {".dds"}};

    m_assocOfActions["Gif"] = ui->checkBoxGif;
    m_assocs["Gif"] = AssocInfo{"Gif", tr("GIF Image", "description of File format on Explorer(.gif)"), "qv_gif.ico", {".gif"}};

    m_assocOfActions["Icon"] = ui->checkBoxIcon;
    m_assocs["Icon"] = AssocInfo{"Icon", tr("Windows Icon File", "description of File format on Explorer(.ico)"), "", {".ico"}};

    m_assocOfActions["Tiff"] = ui->checkBoxTiff;
    m_assocs["Tiff"] = AssocInfo{"Tiff", tr("Tiff Image", "description of File format on Explorer(.tiff)"), "qv_tiff.ico", {".tif", ".tiff"}};

    m_assocOfActions["WebP"] = ui->checkBoxWebp;
    m_assocs["WebP"] = AssocInfo{"WebP", tr("WebP Image", "description of File format on Explorer(.webp)"), "qv_webp.ico", {".webp"}};

    m_assocOfActions["RawCanon"] = ui->checkBoxRawCanon;
    m_assocs["RawCanon"] = AssocInfo{"RawCanon", tr("Canon Raw Format", "description of File format on Explorer(.cr2)"), "qv_raw.ico", {".crw", ".cr2"}};

    m_assocOfActions["RawDng"] = ui->checkBoxRawDng;
    m_assocs["RawDng"] = AssocInfo{"RawDng", tr("Adobe Digital Negative Format", "description of File format on Explorer(.dng)"), "qv_raw.ico", {".dng"}};

    m_assocOfActions["RawNicon"] = ui->checkBoxRawNicon;
    m_assocs["RawNicon"] = AssocInfo{"RawNicon", tr("Nicon Raw Format", "description of File format on Explorer(.nef)"), "qv_raw.ico", {".nef"}};

    m_assocOfActions["RawSony"] = ui->checkBoxRawSony;
    m_assocs["RawSony"] = AssocInfo{"RawSony", tr("Sony Raw Format", "description of File format on Explorer(.arw)"), "qv_raw.ico", {".arw"}};


    QSettings classes(REGKEY_CLASSES, RegFormat);
    for (auto &info : m_assocs) {
        // Keep the names of old handlers so a saved selection can also
        // clear entries left behind by a previously installed plugin.
        auto &extensions = info.Extensions;
        extensions.removeIf([&](const QString &ext) { return !formats.contains(ext.mid(1)); });
        if (extensions.isEmpty()) {
            m_assocOfActions.take(info.Name)->hide();
            continue;
        }
        classes.beginGroup(QString(REGKEYFORMAT_ASSOCFILE).arg(info.Name));
        m_assocOfActions[info.Name]->setChecked(!classes.allKeys().isEmpty());
        classes.endGroup();
    }
}

FileAssocDialog::~FileAssocDialog()
{
    delete ui;
}

QStringList FileAssocDialog::enumrateFormats()
{
    QStringList result;
    foreach(const QString& fmt, m_assocOfActions.keys()) {
        QCheckBox* c = m_assocOfActions[fmt];
        if(c && c->isChecked())
            result << fmt;
    }

    return result;
}

void FileAssocDialog::selectAllFormats()
{
    foreach(QCheckBox* c, m_assocOfActions.values()) {
        if(c)
            c->setChecked(true);
    }
}

void FileAssocDialog::clearFormatSelection()
{
    foreach(QCheckBox* c, m_assocOfActions.values()) {
        if(c)
            c->setChecked(false);
    }
}

static void showDefaultApps();

void FileAssocDialog::applyAssociations()
{
    const auto formats = enumrateFormats();
    if (!registEntries(formats)) {
        QMessageBox::warning(this, windowTitle(), tr("Could not save file associations."));
        return;
    }
    if (!formats.isEmpty())
        showDefaultApps();
    accept();
}

bool FileAssocDialog::registEntries(const QStringList &formats)
{
    QSettings classes(REGKEY_CLASSES, RegFormat);
    QSettings settings(REGKEY_APPLICATION, RegFormat);
    QSettings registered(REGKEY_REGISTEREDAPPLICATIONS, RegFormat);
    const QString app = "Applications/" APPLICATION_ID ".exe";
    const auto storeCommand = [&](const QString &key) {
        classes.setValue(key + "/shell/open/.",
                         tr("&View with QuickViewer", "Menu displayed when right clicking on file in Explorer"));
        classes.setValue(key + "/shell/open/command/.", getExecuteApplication());
    };

    // Save exactly the selected set. Changing one checkbox must remove
    // the old mapping as well as the corresponding QuickViewer handler.
    settings.remove("Capabilities/FileAssociations");
    bool any = false;
    for (const auto &info : std::as_const(m_assocs)) {
        const auto key = QString(REGKEYFORMAT_ASSOCFILE).arg(info.Name);
        if (!formats.contains(info.Name) || info.Extensions.isEmpty()) {
            classes.remove(key);
            continue;
        }
        any = true;
        classes.setValue(key + "/.", info.Description);
        if (!info.IconName.isEmpty())
            classes.setValue(key + "/DefaultIcon/.", getIconPath(info.IconName));
        storeCommand(key);
        for (const auto &ext : info.Extensions)
            settings.setValue("Capabilities/FileAssociations/" + ext, key);
    }
    if (any) {
        settings.setValue("Capabilities/ApplicationDescription", "QuickViewer for folders/archives");
        settings.setValue("Capabilities/ApplicationName", APPLICATION_ID);
        registered.setValue(APPLICATION_ID, "Software\\" APPLICATION_ID "\\Capabilities");
        storeCommand(app);
    } else {
        classes.remove(app);
        settings.remove("Capabilities");
        registered.remove(APPLICATION_ID);
    }
    classes.sync();
    settings.sync();
    registered.sync();
    return classes.status() == QSettings::NoError && settings.status() == QSettings::NoError
        && registered.status() == QSettings::NoError;
}

static void showDefaultApps()
{
    IApplicationAssociationRegistrationUI* pAARUI = NULL;
    HRESULT hr = ::CoCreateInstance( CLSID_ApplicationAssociationRegistrationUI, NULL, CLSCTX_INPROC, __uuidof( IApplicationAssociationRegistrationUI ), reinterpret_cast< void** >( &pAARUI ) );

    if ( SUCCEEDED( hr ) && pAARUI != NULL )
    {
        hr = pAARUI->LaunchAdvancedAssociationUI(L"QuickViewer");
        pAARUI->Release();
    }
}

QString FileAssocDialog::getExecuteApplication()
{
    return QString("\"%1\\" APPLICATION_ID ".exe\" \"%2\"")
            .arg(QDir::toNativeSeparators(qApp->applicationDirPath()))
            .arg("%1");
}

QString FileAssocDialog::getIconPath(QString iconName)
{
    return QString("\"%1\\iconengines\\%2\"")
            .arg(QDir::toNativeSeparators(qApp->applicationDirPath()))
            .arg(iconName);
}

