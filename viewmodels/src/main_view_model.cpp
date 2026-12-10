#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

jupiteredit::MainViewModel::MainViewModel(QObject* parent)
    : QObject(parent)
    , status_(QStringLiteral("Ready"))
{
    workspace_.setRecentFiles(&recent_);
    for (int i = 0; i < workspace_.count(); ++i) {
        watch(workspace_.document(i));
    }
    connect(&workspace_, &jupiter::WorkspaceViewModel::documentAdded, this,
        [this](int index) { watch(workspace_.document(index)); });
    connect(&workspace_, &jupiter::WorkspaceViewModel::currentChanged, this, &MainViewModel::windowTitleChanged);
}

void jupiteredit::MainViewModel::watch(jupiter::DocumentViewModel* document)
{
    using jupiter::DocumentViewModel;
    const auto titleIfCurrent = [this, document] {
        if (workspace_.current() == document) {
            emit windowTitleChanged();
        }
    };
    connect(document, &DocumentViewModel::pathChanged, this, titleIfCurrent);
    connect(document, &DocumentViewModel::dirtyChanged, this, titleIfCurrent);
    connect(document, &DocumentViewModel::busyChanged, this, [this, document](bool busy) {
        if (!busy) {
            return;
        }
        const QString name = document->displayName();
        if (document->isSaving()) {
            setStatus(tr("Saving %1…").arg(name));
        } else if (document->isOpening()) {
            setStatus(tr("Opening…"));
        } else if (document->isReloading()) {
            setStatus(tr("Reading %1…").arg(name));
        } else if (document->isReplacing()) {
            setStatus(tr("Replacing in %1…").arg(name));
        }
    });
    connect(document, &DocumentViewModel::opened, this,
        [this, document] { setStatus(tr("Opened %1").arg(document->displayName())); });
    connect(document, &DocumentViewModel::saved, this,
        [this, document] { setStatus(tr("Saved %1").arg(document->displayName())); });
    connect(document, &DocumentViewModel::reloaded, this,
        [this, document] { setStatus(tr("Reloaded %1").arg(document->displayName())); });
    connect(document, &DocumentViewModel::failed, this,
        [this](const QString& title, const QString&) { setStatus(title); });
}

QString jupiteredit::MainViewModel::applicationVersion()
{
    const auto value = jupiteredit::version();
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString jupiteredit::MainViewModel::version() const
{
    return applicationVersion();
}

QString jupiteredit::MainViewModel::status() const
{
    return status_;
}

QString jupiteredit::MainViewModel::windowTitle() const
{
    const jupiter::DocumentViewModel& current = document();
    return QStringLiteral("%1%2 - JupiterEdit")
        .arg(current.isDirty() ? QStringLiteral("*") : QString(), current.displayName());
}

QString jupiteredit::MainViewModel::caretText(int line, int column)
{
    return tr("Ln %1, Col %2").arg(line).arg(column);
}

void jupiteredit::MainViewModel::setStatus(const QString& status)
{
    if (status_ != status) {
        status_ = status;
        emit statusChanged();
    }
}
