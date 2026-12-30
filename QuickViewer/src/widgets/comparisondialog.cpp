#include "comparisondialog.h"
#include <QtConcurrent>
#include <QtWidgets>
#include <array>

ComparisonDialog::ComparisonDialog(const ViewerProfile::Comparison &options, const QString &currentFolder,
                                   QWidget *parent)
    : QDialog(parent)
{
    setObjectName("comparisonDialog");
    setWindowTitle(tr("Compare folders"));
    auto *root = new QVBoxLayout(this);
    auto *inputs = new QWidget(this);
    root->addWidget(inputs);
    auto *layout = new QGridLayout(inputs);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setColumnStretch(1, 1);
    layout->addWidget(new QLabel(tr("Images are paired in filename order (2 before 10). Names may differ."), this),
                      0, 0, 1, 3);

    const auto folder = [&](int row, const QString &title, const QString &path, const char *name) {
        auto *field = new QLineEdit(QDir::toNativeSeparators(path), this);
        field->setObjectName(name);
        field->setClearButtonEnabled(true);
        field->setMinimumWidth(qMax(320, 52 * fontMetrics().averageCharWidth()));
        field->setToolTip(Qt::convertFromPlainText(field->text()));
        connect(field, &QLineEdit::textChanged, field, [field](const QString &text) {
            field->setToolTip(Qt::convertFromPlainText(text));
        });
        auto *label = new QLabel(title, this);
        label->setBuddy(field);
        auto *browse = new QPushButton(tr("Browse…"), this);
        browse->setAutoDefault(false);
        browse->setAccessibleName(title);
        connect(browse, &QPushButton::clicked, this, [this, field, title, currentFolder] {
            auto path = QDir::fromNativeSeparators(field->text().trimmed());
            path = QFileDialog::getExistingDirectory(this, title, path.isEmpty() ? currentFolder : path);
            if (!path.isEmpty())
                field->setText(QDir::toNativeSeparators(path));
        });
        layout->addWidget(label, row, 0);
        layout->addWidget(field, row, 1);
        layout->addWidget(browse, row, 2);
        return field;
    };
    auto *left = folder(1, tr("Left folder"), options.left.isEmpty() ? currentFolder : options.left, "comparisonLeft");
    auto *right = folder(2, tr("Right folder"), options.right, "comparisonRight");
    auto *difference = new QCheckBox(tr("Show a difference panel when pixel dimensions match"), this);
    difference->setObjectName("comparisonDifference");
    difference->setChecked(options.difference);
    layout->addWidget(difference, 3, 0, 1, 3);

    using Scale = qvEnums::DifferenceScale;
    auto *scale = new QComboBox(this);
    scale->setObjectName("comparisonScale");
    scale->addItem(tr("Direct (1×, clips extremes)"), int(Scale::Direct));
    scale->addItem(tr("Half strength (½×)"), int(Scale::Half));
    scale->addItem(tr("Normalized to the strongest change"), int(Scale::Normalized));
    scale->addItem(tr("Logarithmic (emphasize small changes)"), int(Scale::Logarithmic));
    scale->setCurrentIndex(scale->findData(int(options.scale)));
    auto *label = new QLabel(tr("Difference scale"), this);
    label->setBuddy(scale);
    layout->addWidget(label, 4, 0);
    layout->addWidget(scale, 4, 1, 1, 2);
    auto *hint = new QLabel(tr("Right minus left. Unchanged pixels are 50% gray."), this);
    layout->addWidget(hint, 5, 0, 1, 3);
    for (auto *widget : std::array<QWidget *, 3>{scale, label, hint}) {
        widget->setEnabled(options.difference);
        connect(difference, &QCheckBox::toggled, widget, &QWidget::setEnabled);
    }

    auto *status = new QLabel(this);
    status->setObjectName("comparisonStatus");
    status->setWordWrap(true);
    status->hide();
    root->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(buttons);
    auto *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setDefault(true);
    const auto ready = [=] {
        ok->setEnabled(!left->text().trimmed().isEmpty() && !right->text().trimmed().isEmpty());
        status->hide();
    };
    connect(left, &QLineEdit::textChanged, this, ready);
    connect(right, &QLineEdit::textChanged, this, ready);
    ready();

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        const auto path = [](QLineEdit *field) {
            return QDir::cleanPath(QDir::fromNativeSeparators(field->text().trimmed()));
        };
        ViewerProfile::Comparison selection{path(left), path(right), difference->isChecked(),
                                            Scale(scale->currentData().toInt())};
        inputs->setEnabled(false);
        ok->setEnabled(false);
        status->setText(tr("Reading folders…"));
        status->show();
        m_scan.setFuture(QtConcurrent::run(FolderComparison::scan, std::move(selection)));
    });
    connect(&m_scan, &QFutureWatcherBase::finished, this, [=, this] {
        const auto result = m_scan.result();
        if (result && result->size()) {
            accept();
            return;
        }
        inputs->setEnabled(true);
        ok->setEnabled(true);
        ok->setDefault(true);
        status->setText(result ? tr("Neither folder contains supported images.")
                               : tr("Choose two existing, readable folders with absolute paths."));
    });
}
